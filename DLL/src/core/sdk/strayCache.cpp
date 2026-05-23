#include "strayCache.h"
#include "../java/java.h"
#include "../utilities/logger.h"
#include <string>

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

static jobject GetLaunchClassLoader(JNIEnv* env) {
    if (g_launchClassLoader) return g_launchClassLoader;

    jclass launchClass = env->FindClass("net/minecraft/launchwrapper/Launch");
    if (!launchClass || env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }

    jfieldID loaderField = env->GetStaticFieldID(
        launchClass,
        "classLoader",
        "Lnet/minecraft/launchwrapper/LaunchClassLoader;"
    );
    if (!loaderField || env->ExceptionCheck()) {
        env->ExceptionClear();
        env->DeleteLocalRef(launchClass);
        return nullptr;
    }

    jobject loader = env->GetStaticObjectField(launchClass, loaderField);
    env->DeleteLocalRef(launchClass);

    if (!loader || env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }

    g_launchClassLoader = env->NewGlobalRef(loader);
    env->DeleteLocalRef(loader);
    Logger::Success("StrayCache: using LaunchWrapper class loader");
    return g_launchClassLoader;
}

static std::string ToBinaryName(const char* name) {
    std::string result = name ? name : "";
    for (char& c : result) {
        if (c == '/') c = '.';
    }
    return result;
}

jclass StrayCache::FindClass(JNIEnv* env, const char* name) {
    if (!env || !name || !name[0]) return nullptr;

    jobject loader = GetLaunchClassLoader(env);
    if (loader) {
        jclass loaderClass = env->GetObjectClass(loader);
        jmethodID loadClass = env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
        if (loadClass && !env->ExceptionCheck()) {
            std::string binaryName = ToBinaryName(name);
            jstring className = env->NewStringUTF(binaryName.c_str());
            jclass loaded = (jclass)env->CallObjectMethod(loader, loadClass, className);
            env->DeleteLocalRef(className);
            env->DeleteLocalRef(loaderClass);

            if (loaded && !env->ExceptionCheck()) {
                return loaded;
            }
        } else {
            env->DeleteLocalRef(loaderClass);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    jclass local = env->FindClass(name);
    if (!local && env->ExceptionCheck()) env->ExceptionClear();
    return local;
}

static jclass CacheClass(JNIEnv* env, const char* name, const char* label) {
    jclass local = StrayCache::FindClass(env, name);
    if (!local || env->ExceptionCheck()) {
        env->ExceptionClear();
        Logger::Error((std::string("StrayCache: failed to find ") + label + " (" + name + ")").c_str());
        return nullptr;
    }

    jclass global = (jclass)env->NewGlobalRef(local);
    env->DeleteLocalRef(local);
    return global;
}

void StrayCache::Init(JNIEnv* env) {
    // 1.8.9 obfuscated class names (notch mappings)
    minecraftClass = CacheClass(env, "ave", "Minecraft"); // net.minecraft.client.Minecraft
    // Verified against official MCP 1.8.9 SRG mappings (joined.srg)
    entityPlayerSPClass = CacheClass(env, "bew", "EntityPlayerSP"); // net.minecraft.client.entity.EntityPlayerSP
    entityClass = CacheClass(env, "pk", "Entity"); // net.minecraft.entity.Entity
    entityLivingBaseClass = CacheClass(env, "pr", "EntityLivingBase"); // net.minecraft.entity.EntityLivingBase
    entityPlayerClass = CacheClass(env, "wn", "EntityPlayer"); // net.minecraft.entity.player.EntityPlayer
    worldClass = CacheClass(env, "adm", "World"); // net.minecraft.world.World
    gameSettingsClass = CacheClass(env, "avh", "GameSettings"); // net.minecraft.client.settings.GameSettings
    vec3Class = CacheClass(env, "aui", "Vec3"); // net.minecraft.util.Vec3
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

    g_launchClassLoader = nullptr;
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
