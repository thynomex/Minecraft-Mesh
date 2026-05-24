#include "World.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include "../../../sdk.h"
#include "../../../mapping_resolver.h"
#include "../../../../utilities/logger.h"
#include <string>

static jmethodID g_loadedEntityListMethod = nullptr;
static jfieldID g_loadedEntityListField = nullptr;
static jfieldID g_loadedTileEntityListField = nullptr;
static jmethodID g_rayTraceBlocks = nullptr;

static jfieldID ResolveListField(JNIEnv* env, jobject world, const char* const* fieldNames, int count) {
    if (!env || !world)
        return nullptr;
    jclass runtimeClass = env->GetObjectClass(world);
    for (int i = 0; i < count; ++i) {
        const char* fieldName = fieldNames[i];
        if (!fieldName || !fieldName[0])
            continue;
        jfieldID field = MappingResolver::Field(env, runtimeClass, { fieldName }, "Ljava/util/List;");
        if (!field)
            field = MappingResolver::Field(env, MappingResolver::ResolveClass(env, McClassId::World), { fieldName }, "Ljava/util/List;");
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
        g_loadedEntityListMethod = MappingResolver::Method(env, runtimeClass,
            { "getLoadedEntityList", "func_72910_y" }, "()Ljava/util/List;");
        if (!g_loadedEntityListMethod)
            g_loadedEntityListMethod = MappingResolver::Method(env, MappingResolver::ResolveClass(env, McClassId::World),
                { "getLoadedEntityList", "func_72910_y" }, "()Ljava/util/List;");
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
        "field_72996_f",
        "loadedEntityList"
    };

    if (!g_loadedEntityListField)
        g_loadedEntityListField = ResolveListField(env, world, knownFields, 5);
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

jobject World::RayTraceBlocks(jobject world, jobject start, jobject end,
                              bool stopOnLiquid,
                              bool ignoreBlockWithoutBoundingBox,
                              bool returnLastUncollidableBlock) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !world || !start || !end)
        return nullptr;

    if (!g_rayTraceBlocks) {
        jclass runtimeClass = env->GetObjectClass(world);
        const char* names[] = {
            "func_147447_a",
            "rayTraceBlocks",
            "a"
        };
        const char* sigs[] = {
            "(Laui;Laui;ZZZ)Lauh;",
            "(Lnet/minecraft/util/Vec3;Lnet/minecraft/util/Vec3;ZZZ)Lnet/minecraft/util/MovingObjectPosition;"
        };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                g_rayTraceBlocks = MappingResolver::Method(env, runtimeClass, { name }, sig);
                if (!g_rayTraceBlocks)
                    g_rayTraceBlocks = MappingResolver::Method(env, MappingResolver::ResolveClass(env, McClassId::World), { name }, sig);
                if (g_rayTraceBlocks)
                    break;
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
            if (g_rayTraceBlocks)
                break;
        }
        if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    }

    if (!g_rayTraceBlocks)
        return nullptr;

    jobject hit = env->CallObjectMethod(world, g_rayTraceBlocks, start, end,
        stopOnLiquid ? JNI_TRUE : JNI_FALSE,
        ignoreBlockWithoutBoundingBox ? JNI_TRUE : JNI_FALSE,
        returnLastUncollidableBlock ? JNI_TRUE : JNI_FALSE);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    return hit;
}
