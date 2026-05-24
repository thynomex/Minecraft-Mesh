#include "strayCache.h"
#include "../java/java.h"
#include "../utilities/logger.h"
#include <initializer_list>
#include <string>
#include <vector>

// Initialize static members
jclass StrayCache::minecraftClass = nullptr;
jclass StrayCache::entityPlayerSPClass = nullptr;
jclass StrayCache::entityClass = nullptr;
jclass StrayCache::entityLivingBaseClass = nullptr;
jclass StrayCache::entityPlayerClass = nullptr;
jclass StrayCache::worldClass = nullptr;
jclass StrayCache::gameSettingsClass = nullptr;
jclass StrayCache::vec3Class = nullptr;
jclass StrayCache::stringClass = nullptr;
jclass StrayCache::listClass = nullptr;
jobject StrayCache::mcInstance = nullptr;

static jobject g_launchClassLoader = nullptr;
static std::vector<jobject> g_classLoaders;

static void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

static bool SameObject(JNIEnv* env, jobject a, jobject b) {
    return a && b && env->IsSameObject(a, b);
}

static void AddClassLoader(JNIEnv* env, jobject loader, const char* label) {
    if (!env || !loader)
        return;

    for (jobject existing : g_classLoaders) {
        if (SameObject(env, existing, loader))
            return;
    }

    g_classLoaders.push_back(env->NewGlobalRef(loader));
    if (label && label[0])
        Logger::Info((std::string("StrayCache: found class loader: ") + label).c_str());
}

static jobject GetLaunchClassLoader(JNIEnv* env) {
    if (g_launchClassLoader) return g_launchClassLoader;

    jclass launchClass = env->FindClass("net/minecraft/launchwrapper/Launch");
    if (!launchClass || env->ExceptionCheck()) {
        ClearJni(env);
        return nullptr;
    }

    jfieldID loaderField = env->GetStaticFieldID(
        launchClass,
        "classLoader",
        "Lnet/minecraft/launchwrapper/LaunchClassLoader;"
    );
    if (!loaderField || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(launchClass);
        return nullptr;
    }

    jobject loader = env->GetStaticObjectField(launchClass, loaderField);
    env->DeleteLocalRef(launchClass);

    if (!loader || env->ExceptionCheck()) {
        ClearJni(env);
        return nullptr;
    }

    g_launchClassLoader = env->NewGlobalRef(loader);
    AddClassLoader(env, loader, "LaunchWrapper");
    env->DeleteLocalRef(loader);
    Logger::Success("StrayCache: using LaunchWrapper class loader");
    return g_launchClassLoader;
}

static void DiscoverClassLoaders(JNIEnv* env) {
    if (!env)
        return;

    GetLaunchClassLoader(env);

    jclass threadClass = env->FindClass("java/lang/Thread");
    if (threadClass && !env->ExceptionCheck()) {
        jmethodID currentThread = env->GetStaticMethodID(threadClass, "currentThread", "()Ljava/lang/Thread;");
        jmethodID getContextCL = env->GetMethodID(threadClass, "getContextClassLoader", "()Ljava/lang/ClassLoader;");

        jobject current = currentThread ? env->CallStaticObjectMethod(threadClass, currentThread) : nullptr;
        jobject currentLoader = (current && getContextCL) ? env->CallObjectMethod(current, getContextCL) : nullptr;
        if (!env->ExceptionCheck())
            AddClassLoader(env, currentLoader, "current thread context");
        ClearJni(env);
        if (currentLoader) env->DeleteLocalRef(currentLoader);
        if (current) env->DeleteLocalRef(current);

        jmethodID getAllStackTraces = env->GetStaticMethodID(threadClass, "getAllStackTraces", "()Ljava/util/Map;");
        jobject threadMap = getAllStackTraces ? env->CallStaticObjectMethod(threadClass, getAllStackTraces) : nullptr;
        ClearJni(env);
        if (threadMap) {
            jclass mapClass = env->FindClass("java/util/Map");
            jclass setClass = env->FindClass("java/util/Set");
            jmethodID keySet = mapClass ? env->GetMethodID(mapClass, "keySet", "()Ljava/util/Set;") : nullptr;
            jmethodID toArray = setClass ? env->GetMethodID(setClass, "toArray", "()[Ljava/lang/Object;") : nullptr;

            jobject keySetObj = keySet ? env->CallObjectMethod(threadMap, keySet) : nullptr;
            jobjectArray threads = (keySetObj && toArray) ? (jobjectArray)env->CallObjectMethod(keySetObj, toArray) : nullptr;
            ClearJni(env);
            if (threads && getContextCL) {
                jsize count = env->GetArrayLength(threads);
                for (jsize i = 0; i < count; ++i) {
                    jobject thread = env->GetObjectArrayElement(threads, i);
                    if (!thread)
                        continue;

                    jobject loader = env->CallObjectMethod(thread, getContextCL);
                    if (!env->ExceptionCheck())
                        AddClassLoader(env, loader, "java thread context");
                    ClearJni(env);
                    if (loader) env->DeleteLocalRef(loader);
                    env->DeleteLocalRef(thread);
                }
            }

            if (threads) env->DeleteLocalRef(threads);
            if (keySetObj) env->DeleteLocalRef(keySetObj);
            if (setClass) env->DeleteLocalRef(setClass);
            if (mapClass) env->DeleteLocalRef(mapClass);
            env->DeleteLocalRef(threadMap);
        }

        env->DeleteLocalRef(threadClass);
    } else {
        ClearJni(env);
    }

    jclass classLoaderClass = env->FindClass("java/lang/ClassLoader");
    if (classLoaderClass && !env->ExceptionCheck()) {
        jmethodID getSystem = env->GetStaticMethodID(classLoaderClass, "getSystemClassLoader", "()Ljava/lang/ClassLoader;");
        jobject systemLoader = getSystem ? env->CallStaticObjectMethod(classLoaderClass, getSystem) : nullptr;
        if (!env->ExceptionCheck())
            AddClassLoader(env, systemLoader, "system");
        ClearJni(env);
        if (systemLoader) env->DeleteLocalRef(systemLoader);
        env->DeleteLocalRef(classLoaderClass);
    } else {
        ClearJni(env);
    }
}

static std::string ToBinaryName(const char* name) {
    std::string result = name ? name : "";
    for (char& c : result) {
        if (c == '/') c = '.';
    }
    return result;
}

static std::string GetJavaClassName(JNIEnv* env, jclass clazz) {
    if (!env || !clazz)
        return "";

    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getName = classClass ? env->GetMethodID(classClass, "getName", "()Ljava/lang/String;") : nullptr;
    jstring raw = getName ? (jstring)env->CallObjectMethod(clazz, getName) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        if (raw) env->DeleteLocalRef(raw);
        if (classClass) env->DeleteLocalRef(classClass);
        return "";
    }

    std::string name;
    if (raw) {
        const char* chars = env->GetStringUTFChars(raw, nullptr);
        if (chars) {
            name = chars;
            env->ReleaseStringUTFChars(raw, chars);
        }
        env->DeleteLocalRef(raw);
    }
    if (classClass) env->DeleteLocalRef(classClass);
    return name;
}

static jclass FindWithLoader(JNIEnv* env, jobject loader, const char* name) {
    if (!env || !loader || !name)
        return nullptr;

    std::string binaryName = ToBinaryName(name);
    jstring className = env->NewStringUTF(binaryName.c_str());
    if (!className)
        return nullptr;

    jclass classClass = env->FindClass("java/lang/Class");
    if (classClass && !env->ExceptionCheck()) {
        jmethodID forName = env->GetStaticMethodID(
            classClass,
            "forName",
            "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;");
        jclass loaded = forName
            ? (jclass)env->CallStaticObjectMethod(classClass, forName, className, JNI_FALSE, loader)
            : nullptr;
        ClearJni(env);
        env->DeleteLocalRef(classClass);
        if (loaded) {
            env->DeleteLocalRef(className);
            return loaded;
        }
    } else {
        ClearJni(env);
    }

    jclass loaderClass = env->GetObjectClass(loader);
    jmethodID loadClass = loaderClass
        ? env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;")
        : nullptr;
    jclass loaded = loadClass ? (jclass)env->CallObjectMethod(loader, loadClass, className) : nullptr;
    ClearJni(env);
    if (loaderClass) env->DeleteLocalRef(loaderClass);
    env->DeleteLocalRef(className);
    return loaded;
}

jclass StrayCache::FindClass(JNIEnv* env, const char* name) {
    if (!env || !name || !name[0]) return nullptr;

    if (g_classLoaders.empty())
        DiscoverClassLoaders(env);

    for (jobject loader : g_classLoaders) {
        jclass loaded = FindWithLoader(env, loader, name);
        if (loaded)
            return loaded;
    }

    jclass local = env->FindClass(name);
    if (!local && env->ExceptionCheck()) ClearJni(env);
    return local;
}

jobject StrayCache::GetClassLoader(JNIEnv* env) {
    if (g_classLoaders.empty())
        DiscoverClassLoaders(env);

    for (jobject loader : g_classLoaders) {
        jclass netty = FindWithLoader(env, loader, "io/netty/channel/ChannelDuplexHandler");
        if (netty) {
            env->DeleteLocalRef(netty);
            return loader;
        }
    }
    for (jobject loader : g_classLoaders) {
        jclass minecraft = FindWithLoader(env, loader, "ave");
        if (!minecraft)
            minecraft = FindWithLoader(env, loader, "net/minecraft/client/Minecraft");
        if (minecraft) {
            env->DeleteLocalRef(minecraft);
            return loader;
        }
    }
    if (!g_classLoaders.empty())
        return g_classLoaders.front();
    return GetLaunchClassLoader(env);
}

static jclass CacheClass(JNIEnv* env, const char* label, const char* const* names, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        const char* name = names[i];
        jclass local = StrayCache::FindClass(env, name);
        if (!local || env->ExceptionCheck()) {
            ClearJni(env);
            continue;
        }

        jclass global = (jclass)env->NewGlobalRef(local);
        std::string realName = GetJavaClassName(env, local);
        env->DeleteLocalRef(local);
        Logger::Info((std::string("StrayCache: cached ") + label + " (" + name +
            (realName.empty() ? "" : (" -> " + realName)) + ")").c_str());
        return global;
    }

    Logger::Error((std::string("StrayCache: failed to find ") + label).c_str());
    return nullptr;
}

static jclass CacheClass(JNIEnv* env, const char* name, const char* label) {
    const char* names[] = { name };
    return CacheClass(env, label, names, 1);
}

static jclass CacheClassAny(JNIEnv* env, const char* label, std::initializer_list<const char*> names) {
    if (names.size() == 0)
        return nullptr;
    return CacheClass(env, label, names.begin(), names.size());
}

void StrayCache::Init(JNIEnv* env) {
    DiscoverClassLoaders(env);

    // 1.8.9 names used by vanilla, Forge, Badlion, and Lunar's MC runtime.
    minecraftClass = CacheClassAny(env, "Minecraft", { "ave", "net/minecraft/client/Minecraft" });
    entityPlayerSPClass = CacheClassAny(env, "EntityPlayerSP", { "bew", "net/minecraft/client/entity/EntityPlayerSP" });
    entityClass = CacheClassAny(env, "Entity", { "pk", "net/minecraft/entity/Entity" });
    entityLivingBaseClass = CacheClassAny(env, "EntityLivingBase", { "pr", "net/minecraft/entity/EntityLivingBase" });
    entityPlayerClass = CacheClassAny(env, "EntityPlayer", { "wn", "net/minecraft/entity/player/EntityPlayer" });
    worldClass = CacheClassAny(env, "World", { "adm", "net/minecraft/world/World" });
    gameSettingsClass = CacheClassAny(env, "GameSettings", { "avh", "net/minecraft/client/settings/GameSettings" });
    vec3Class = CacheClassAny(env, "Vec3", { "aui", "net/minecraft/util/Vec3" });
    stringClass = CacheClass(env, "java/lang/String", "String");
    listClass = CacheClass(env, "java/util/List", "List");
    
    Logger::Info("StrayCache initialized");
}

void StrayCache::Cleanup(JNIEnv* env) {
    if (minecraftClass) env->DeleteGlobalRef(minecraftClass);
    if (entityPlayerSPClass) env->DeleteGlobalRef(entityPlayerSPClass);
    if (entityClass) env->DeleteGlobalRef(entityClass);
    if (entityLivingBaseClass) env->DeleteGlobalRef(entityLivingBaseClass);
    if (entityPlayerClass) env->DeleteGlobalRef(entityPlayerClass);
    if (worldClass) env->DeleteGlobalRef(worldClass);
    if (gameSettingsClass) env->DeleteGlobalRef(gameSettingsClass);
    if (vec3Class) env->DeleteGlobalRef(vec3Class);
    if (stringClass) env->DeleteGlobalRef(stringClass);
    if (listClass) env->DeleteGlobalRef(listClass);
    if (mcInstance) env->DeleteGlobalRef(mcInstance);
    if (g_launchClassLoader) env->DeleteGlobalRef(g_launchClassLoader);
    for (jobject loader : g_classLoaders) {
        if (loader) env->DeleteGlobalRef(loader);
    }

    g_launchClassLoader = nullptr;
    g_classLoaders.clear();
    minecraftClass = nullptr;
    entityPlayerSPClass = nullptr;
    entityClass = nullptr;
    entityLivingBaseClass = nullptr;
    entityPlayerClass = nullptr;
    worldClass = nullptr;
    gameSettingsClass = nullptr;
    vec3Class = nullptr;
    stringClass = nullptr;
    listClass = nullptr;
    mcInstance = nullptr;
    
    Logger::Info("StrayCache cleaned up");
}
