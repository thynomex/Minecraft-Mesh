#include "Vec3.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include "../../../mapping_resolver.h"

static void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

static jclass ResolveVec3Class(JNIEnv* env) {
    if (!env)
        return nullptr;
    if (StrayCache::vec3Class)
        return StrayCache::vec3Class;

    jclass resolved = MappingResolver::ResolveClass(env, McClassId::Vec3);
    if (resolved) {
        StrayCache::vec3Class = (jclass)env->NewGlobalRef(resolved);
        return StrayCache::vec3Class;
    }
    return nullptr;
}

static jfieldID FindDoubleField(JNIEnv* env, jobject vec, const char* srgName, const char* mcpName, const char* obfName) {
    if (!env || !vec) return nullptr;

    jclass cls = StrayCache::vec3Class;
    bool deleteClass = false;
    if (!cls) {
        cls = env->GetObjectClass(vec);
        deleteClass = cls != nullptr;
    }
    if (!cls) return nullptr;

    const char* names[] = { srgName, mcpName, obfName };
    jfieldID field = nullptr;
    for (const char* name : names) {
        field = MappingResolver::Field(env, cls, { name }, "D");
        if (field) break;
    }

    if (deleteClass) env->DeleteLocalRef(cls);
    return field;
}

jobject Vec3::New(double x, double y, double z) {
    JNIEnv* env = Java::GetEnv();
    if (!env)
        return nullptr;

    jclass cls = ResolveVec3Class(env);
    if (!cls)
        return nullptr;

    static jmethodID ctor = nullptr;
    if (!ctor) {
        ctor = env->GetMethodID(cls, "<init>", "(DDD)V");
        ClearJni(env);
    }
    if (!ctor)
        return nullptr;

    jobject vec = env->NewObject(cls, ctor, x, y, z);
    ClearJni(env);
    return vec;
}

double Vec3::GetX(jobject vec) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !vec) return 0.0;
    
    jfieldID field = FindDoubleField(env, vec, "field_72450_a", "xCoord", "a");
    if (field) {
        return env->GetDoubleField(vec, field);
    }
    return 0.0;
}

double Vec3::GetY(jobject vec) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !vec) return 0.0;
    
    jfieldID field = FindDoubleField(env, vec, "field_72448_b", "yCoord", "b");
    if (field) {
        return env->GetDoubleField(vec, field);
    }
    return 0.0;
}

double Vec3::GetZ(jobject vec) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !vec) return 0.0;
    
    jfieldID field = FindDoubleField(env, vec, "field_72449_c", "zCoord", "c");
    if (field) {
        return env->GetDoubleField(vec, field);
    }
    return 0.0;
}
