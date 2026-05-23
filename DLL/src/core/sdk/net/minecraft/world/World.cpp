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

jobject World::GetLoadedEntityList(jobject world) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !world) return nullptr;

    jclass runtimeClass = env->GetObjectClass(world);

    jmethodID method = env->GetMethodID(runtimeClass, "getLoadedEntityList", "()Ljava/util/List;");
    if (!method && env->ExceptionCheck()) env->ExceptionClear();
    if (!method && StrayCache::worldClass) {
        method = env->GetMethodID(StrayCache::worldClass, "getLoadedEntityList", "()Ljava/util/List;");
        if (!method && env->ExceptionCheck()) env->ExceptionClear();
    }
    if (method) {
        jobject list = env->CallObjectMethod(world, method);
        env->DeleteLocalRef(runtimeClass);
        if (env->ExceptionCheck()) {
            Logger::Error("World: getLoadedEntityList() threw exception");
            env->ExceptionDescribe();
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

    for (const char* fieldName : knownFields) {
        jobject list = GetListField(env, world, fieldName);
        if (list) {
            static bool logged = false;
            if (!logged) {
                Logger::Success((std::string("World: loaded entity list via field '") + fieldName + "'").c_str());
                logged = true;
            }
            env->DeleteLocalRef(runtimeClass);
            return list;
        }
    }

    static int failCount = 0;
    if (failCount++ % 120 == 0) {
        Logger::Error("World: could not resolve loaded entity list method or field");
    }

    env->DeleteLocalRef(runtimeClass);
    return nullptr;
}
