#include "Vec3.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"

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
        field = env->GetFieldID(cls, name, "D");
        if (field) break;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    if (deleteClass) env->DeleteLocalRef(cls);
    return field;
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
