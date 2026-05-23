#include "EntityLivingBase.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include <cmath>

// MCP 1.8.9 SRG mappings:
// Entity class = pk (NOT pr — pr is EntityLivingBase!)
// EntityLivingBase class = pr
// Motion fields are on Entity (pk):
//   pk/v -> field_70159_w (motionX) D
//   pk/w -> field_70181_x (motionY) D
//   pk/x -> field_70179_y (motionZ) D
//   pk/Z -> field_70172_ad (hurtTime) I
// Health is on EntityLivingBase (pr) via getHealth() method

static jfieldID FindLivingFloatField(JNIEnv* env, const char* const* names, int count) {
    if (!env || !StrayCache::entityLivingBaseClass) return nullptr;
    for (int i = 0; i < count; ++i) {
        jfieldID field = env->GetFieldID(StrayCache::entityLivingBaseClass, names[i], "F");
        if (field) return field;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    return nullptr;
}

static float GetLivingFloat(jobject entity, jfieldID& cache, const char* const* names, int count, float fallback = 0.0f) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return fallback;
    if (!cache) {
        cache = FindLivingFloatField(env, names, count);
        if (!cache) return fallback;
    }
    float value = env->GetFloatField(entity, cache);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return fallback;
    }
    return value;
}

float EntityLivingBase::GetHealth(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0f;
    jmethodID method = env->GetMethodID(StrayCache::entityLivingBaseClass, "getHealth", "()F");
    if (method) return env->CallFloatMethod(entity, method);
    env->ExceptionClear();
    method = env->GetMethodID(StrayCache::entityLivingBaseClass, "func_110143_aJ", "()F");
    if (method) return env->CallFloatMethod(entity, method);
    env->ExceptionClear();
    return 0.0f;
}

float EntityLivingBase::GetMaxHealth(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 20.0f;
    jmethodID method = env->GetMethodID(StrayCache::entityLivingBaseClass, "getMaxHealth", "()F");
    if (method) return env->CallFloatMethod(entity, method);
    env->ExceptionClear();
    return 20.0f;
}

void EntityLivingBase::SetMotionX(jobject entity, double motion) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "v", "D"); // pk/v -> motionX
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetDoubleField(entity, field, motion);
}

void EntityLivingBase::SetMotionY(jobject entity, double motion) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "w", "D"); // pk/w -> motionY
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetDoubleField(entity, field, motion);
}

void EntityLivingBase::SetMotionZ(jobject entity, double motion) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "x", "D"); // pk/x -> motionZ
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetDoubleField(entity, field, motion);
}

double EntityLivingBase::GetMotionX(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "v", "D"); // pk/v -> motionX
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double EntityLivingBase::GetMotionY(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "w", "D"); // pk/w -> motionY
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double EntityLivingBase::GetMotionZ(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "x", "D"); // pk/x -> motionZ
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

int EntityLivingBase::GetHurtTime(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0;
    // hurtTime is on Entity (pk), not EntityLivingBase (pr)
    static jfieldID field = nullptr;
    if (!field) {
        field = env->GetFieldID(StrayCache::entityClass, "Z", "I"); // pk/Z -> hurtTime (field_70172_ad)
        if (!field) { env->ExceptionClear(); return 0; }
    }
    return env->GetIntField(entity, field);
}

float EntityLivingBase::GetRenderYawOffset(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70761_aq", "renderYawOffset" };
    return GetLivingFloat(entity, field, names, 2, 0.0f);
}

float EntityLivingBase::GetPrevRenderYawOffset(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70760_ar", "prevRenderYawOffset" };
    return GetLivingFloat(entity, field, names, 2, GetRenderYawOffset(entity));
}

float EntityLivingBase::GetRotationYawHead(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70759_as", "rotationYawHead" };
    return GetLivingFloat(entity, field, names, 2, GetRenderYawOffset(entity));
}

float EntityLivingBase::GetPrevRotationYawHead(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70758_at", "prevRotationYawHead" };
    return GetLivingFloat(entity, field, names, 2, GetRotationYawHead(entity));
}

float EntityLivingBase::GetLimbSwing(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70754_ba", "limbSwing" };
    return GetLivingFloat(entity, field, names, 2, 0.0f);
}

float EntityLivingBase::GetLimbSwingAmount(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70721_aZ", "limbSwingAmount" };
    return GetLivingFloat(entity, field, names, 2, 0.0f);
}

float EntityLivingBase::GetPrevLimbSwingAmount(jobject entity) {
    static jfieldID field = nullptr;
    const char* names[] = { "field_70722_aY", "prevLimbSwingAmount" };
    return GetLivingFloat(entity, field, names, 2, GetLimbSwingAmount(entity));
}

float EntityLivingBase::GetSwingProgress(jobject entity, float partialTicks) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity || !StrayCache::entityLivingBaseClass) return 0.0f;

    static jmethodID method = nullptr;
    if (!method) {
        const char* names[] = { "func_70678_g", "getSwingProgress" };
        for (const char* name : names) {
            method = env->GetMethodID(StrayCache::entityLivingBaseClass, name, "(F)F");
            if (method) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    if (!method) return 0.0f;

    float value = env->CallFloatMethod(entity, method, partialTicks);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return 0.0f;
    }
    return std::isfinite(value) ? value : 0.0f;
}
