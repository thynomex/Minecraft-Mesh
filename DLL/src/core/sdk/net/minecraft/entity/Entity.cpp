#include "Entity.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include <cmath>

// MCP 1.8.9 SRG mappings for net.minecraft.entity.Entity (obfuscated class: pk)
// FD: pk/s -> field_70165_t (posX) D
// FD: pk/t -> field_70163_u (posY) D
// FD: pk/u -> field_70161_v (posZ) D
// FD: pk/P -> field_70142_S (prevPosX) D
// FD: pk/Q -> field_70137_T (prevPosY) D
// FD: pk/R -> field_70136_U (prevPosZ) D
// FD: pk/y -> field_70177_z (rotationYaw) F
// FD: pk/z -> field_70125_A (rotationPitch) F
// FD: pk/C -> field_70122_E (onGround) Z
// FD: pk/I -> field_70128_L (isDead) Z
// FD: pk/J -> field_70130_N (width) F
// FD: pk/K -> field_70131_O (height) F

static jclass GetEntityClass(JNIEnv* env) {
    // Use the cached Entity class from StrayCache
    return StrayCache::entityClass;
}

static jfieldID FindField(JNIEnv* env, const char* const* names, int count, const char* sig) {
    for (int i = 0; i < count; i++) {
        jfieldID field = env->GetFieldID(StrayCache::entityClass, names[i], sig);
        if (field) return field;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    return nullptr;
}

double Entity::GetPosX(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "s", "field_70165_t" };
        field = FindField(env, names, 2, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetPosY(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "t", "field_70163_u" };
        field = FindField(env, names, 2, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetPosZ(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "u", "field_70161_v" };
        field = FindField(env, names, 2, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetLastTickPosX(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "P", "field_70142_S", "prevPosX" };
        field = FindField(env, names, 3, "D"); // pk/P -> prevPosX
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetLastTickPosY(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "Q", "field_70137_T", "prevPosY" };
        field = FindField(env, names, 3, "D"); // pk/Q -> prevPosY
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetLastTickPosZ(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "R", "field_70136_U", "prevPosZ" };
        field = FindField(env, names, 3, "D"); // pk/R -> prevPosZ
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

float Entity::GetRotationYaw(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "y", "field_70177_z" };
        field = FindField(env, names, 2, "F");
        if (!field) { env->ExceptionClear(); return 0.0f; }
    }
    return env->GetFloatField(entity, field);
}

float Entity::GetRotationPitch(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "z", "field_70125_A" };
        field = FindField(env, names, 2, "F");
        if (!field) { env->ExceptionClear(); return 0.0f; }
    }
    return env->GetFloatField(entity, field);
}

void Entity::SetRotationYaw(jobject entity, float yaw) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "y", "F");
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetFloatField(entity, field, yaw);
}

void Entity::SetRotationPitch(jobject entity, float pitch) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "z", "F");
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetFloatField(entity, field, pitch);
}

bool Entity::IsOnGround(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return false;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "C", "Z"); // pk/C -> onGround
        if (!field) { env->ExceptionClear(); return false; }
    }
    return env->GetBooleanField(entity, field);
}

bool Entity::IsDead(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return true;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "I", "Z"); // pk/I -> isDead
        if (!field) { env->ExceptionClear(); return true; }
    }
    return env->GetBooleanField(entity, field);
}

bool Entity::IsInvisible(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return false;
    jmethodID method = env->GetMethodID(StrayCache::entityClass, "isInvisible", "()Z");
    if (method) return env->CallBooleanMethod(entity, method);
    env->ExceptionClear();
    return false;
}

bool Entity::IsSneaking(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return false;
    jmethodID method = env->GetMethodID(StrayCache::entityClass, "isSneaking", "()Z");
    if (method) return env->CallBooleanMethod(entity, method);
    env->ExceptionClear();
    return false;
}

float Entity::GetHeight(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 1.8f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "K", "field_70131_O" };
        field = FindField(env, names, 2, "F");
        if (!field) { env->ExceptionClear(); return 1.8f; }
    }
    return env->GetFloatField(entity, field);
}

float Entity::GetWidth(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.6f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "J", "field_70130_N" };
        field = FindField(env, names, 2, "F");
        if (!field) { env->ExceptionClear(); return 0.6f; }
    }
    return env->GetFloatField(entity, field);
}

float Entity::GetEyeHeight(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 1.62f;
    jmethodID method = env->GetMethodID(StrayCache::entityClass, "getEyeHeight", "()F");
    if (method) return env->CallFloatMethod(entity, method);
    env->ExceptionClear();
    method = env->GetMethodID(StrayCache::entityClass, "func_70047_e", "()F");
    if (method) return env->CallFloatMethod(entity, method);
    env->ExceptionClear();
    return 1.62f;
}

bool Entity::IsInstanceOf(jobject entity, jclass clazz) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity || !clazz) return false;
    return env->IsInstanceOf(entity, clazz);
}

double Entity::GetDistanceTo(jobject entity, double x, double y, double z) {
    double dx = GetPosX(entity) - x;
    double dy = GetPosY(entity) - y;
    double dz = GetPosZ(entity) - z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
