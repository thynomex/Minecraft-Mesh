#include "World.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include "../../../sdk.h"
#include "../../../../utilities/logger.h"
#include <string>

static jfieldID FindListField(JNIEnv* env, jclass clazz, const char* name) {
    if (!clazz || !name || !name[0]) return nullptr;

    jfieldID field = env->GetFieldID(clazz, name, "Ljava/util/List;");
    if (field) return field;

    if (env->ExceptionCheck()) env->ExceptionClear();
    return nullptr;
}

static jobject GetListField(JNIEnv* env, jobject world, const char* fieldName) {
    jclass runtimeClass = env->GetObjectClass(world);
    jfieldID field = FindListField(env, runtimeClass, fieldName);
    if (!field && StrayCache::worldClass) {
        field = FindListField(env, StrayCache::worldClass, fieldName);
    }
    env->DeleteLocalRef(runtimeClass);

    if (!field) return nullptr;
    return env->GetObjectField(world, field);
}

static jmethodID g_loadedEntityListMethod = nullptr;
static jfieldID g_loadedEntityListField = nullptr;
static jfieldID g_loadedTileEntityListField = nullptr;

static jfieldID ResolveListField(JNIEnv* env, jobject world, const char* const* fieldNames, int count) {
    if (!env || !world)
        return nullptr;
    jclass runtimeClass = env->GetObjectClass(world);
    for (int i = 0; i < count; ++i) {
        const char* fieldName = fieldNames[i];
        if (!fieldName || !fieldName[0])
            continue;
        jfieldID field = FindListField(env, runtimeClass, fieldName);
        if (!field && StrayCache::worldClass)
            field = FindListField(env, StrayCache::worldClass, fieldName);
        if (field) {
            env->DeleteLocalRef(runtimeClass);
            return field;
        }
    }
    env->DeleteLocalRef(runtimeClass);
    return nullptr;
}

jobject World::GetLoadedEntityList(jobject world) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !world) return nullptr;

    if (!g_loadedEntityListMethod && !g_loadedEntityListField) {
        jclass runtimeClass = env->GetObjectClass(world);
        g_loadedEntityListMethod = runtimeClass ? env->GetMethodID(runtimeClass, "getLoadedEntityList", "()Ljava/util/List;") : nullptr;
        if (!g_loadedEntityListMethod && env->ExceptionCheck()) env->ExceptionClear();
        if (!g_loadedEntityListMethod && StrayCache::worldClass) {
            g_loadedEntityListMethod = env->GetMethodID(StrayCache::worldClass, "getLoadedEntityList", "()Ljava/util/List;");
            if (!g_loadedEntityListMethod && env->ExceptionCheck()) env->ExceptionClear();
        }
        if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    }

    if (g_loadedEntityListMethod) {
        jobject list = env->CallObjectMethod(world, g_loadedEntityListMethod);
        if (env->ExceptionCheck()) {
            Logger::Error("World: getLoadedEntityList() threw exception");
            env->ExceptionClear();
            return nullptr;
        }
        if (list) return list;
    }

    const char* knownFields[] = {
        SDK::s_loadedEntityListField.c_str(),
        "f",
        "loadedEntityList",
        "field_72996_f"
    };

    if (!g_loadedEntityListField)
        g_loadedEntityListField = ResolveListField(env, world, knownFields, 4);
    if (g_loadedEntityListField) {
        jobject list = env->GetObjectField(world, g_loadedEntityListField);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return nullptr;
        }
        if (list) {
            static bool logged = false;
            if (!logged) {
                Logger::Success("World: loaded entity list via cached field");
                logged = true;
            }
            return list;
        }
    }

    static int failCount = 0;
    if (failCount++ % 120 == 0) {
        Logger::Error("World: could not resolve loaded entity list method or field");
    }

    return nullptr;
}

jobject World::GetLoadedTileEntityList(jobject world) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !world) return nullptr;

    const char* knownFields[] = {
        "field_147482_g",
        "loadedTileEntityList",
        "h",
        "g"
    };

    if (!g_loadedTileEntityListField)
        g_loadedTileEntityListField = ResolveListField(env, world, knownFields, 4);
    if (g_loadedTileEntityListField) {
        jobject list = env->GetObjectField(world, g_loadedTileEntityListField);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return nullptr;
        }
        if (list) {
            static bool logged = false;
            if (!logged) {
                Logger::Success("World: loaded tile entity list via cached field");
                logged = true;
            }
            return list;
        }
    }

    static int failCount = 0;
    if (failCount++ % 120 == 0)
        Logger::Error("World: could not resolve loaded tile entity list field");
    return nullptr;
}
