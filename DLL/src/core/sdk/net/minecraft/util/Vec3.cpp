#include "Vec3.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"

double Vec3::GetX(jobject vec) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !vec) return 0.0;
    
    jfieldID field = env->GetFieldID(StrayCache::vec3Class, "a", "D"); // xCoord
    if (field) {
        return env->GetDoubleField(vec, field);
    }
    return 0.0;
}

double Vec3::GetY(jobject vec) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !vec) return 0.0;
    
    jfieldID field = env->GetFieldID(StrayCache::vec3Class, "b", "D"); // yCoord
    if (field) {
        return env->GetDoubleField(vec, field);
    }
    return 0.0;
}

double Vec3::GetZ(jobject vec) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !vec) return 0.0;
    
    jfieldID field = env->GetFieldID(StrayCache::vec3Class, "c", "D"); // zCoord
    if (field) {
        return env->GetDoubleField(vec, field);
    }
    return 0.0;
}
