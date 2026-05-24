#include "EntityPlayerSP.h"
#include "../../../../../java/java.h"
#include "../../../../strayCache.h"
#include "../../../../mapping_resolver.h"

static jmethodID FindPlayerMethod(JNIEnv* env, const char* const* names, int count, const char* sig) {
    jclass classes[] = {
        MappingResolver::ResolveClass(env, McClassId::EntityPlayerSP),
        MappingResolver::ResolveClass(env, McClassId::EntityLivingBase),
        MappingResolver::ResolveClass(env, McClassId::Entity),
        StrayCache::entityPlayerSPClass,
        StrayCache::entityLivingBaseClass,
        StrayCache::entityClass
    };
    for (int i = 0; i < count; ++i) {
        for (jclass clazz : classes) {
            jmethodID method = MappingResolver::Method(env, clazz, { names[i] }, sig);
            if (method) return method;
        }
    }
    return nullptr;
}

static jfieldID FindMovementField(JNIEnv* env, const char* const* names, int count) {
    jclass classes[] = {
        MappingResolver::ResolveClass(env, McClassId::EntityPlayerSP),
        MappingResolver::ResolveClass(env, McClassId::EntityLivingBase),
        StrayCache::entityPlayerSPClass,
        StrayCache::entityLivingBaseClass
    };
    for (jclass clazz : classes) {
        if (!clazz) continue;
        for (int i = 0; i < count; ++i) {
            jfieldID field = MappingResolver::Field(env, clazz, { names[i] }, "F");
            if (field) return field;
        }
    }
    return nullptr;
}

void EntityPlayerSP::SetSprinting(jobject player, bool sprinting) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return;

    static jmethodID method = nullptr;
    if (!method) {
        const char* names[] = { "func_70031_b", "setSprinting", "d" };
        method = FindPlayerMethod(env, names, 3, "(Z)V");
    }
    if (method) {
        env->CallVoidMethod(player, method, sprinting);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
}

bool EntityPlayerSP::IsSprinting(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return false;

    static jmethodID method = nullptr;
    if (!method) {
        const char* names[] = { "func_70051_ag", "isSprinting", "av" };
        method = FindPlayerMethod(env, names, 3, "()Z");
    }
    if (method) {
        bool sprinting = env->CallBooleanMethod(player, method) == JNI_TRUE;
        if (env->ExceptionCheck()) env->ExceptionClear();
        return sprinting;
    }
    return false;
}

void EntityPlayerSP::SendChatMessage(jobject player, const char* message) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return;
    
    static jmethodID method = nullptr;
    if (!method) {
        const char* names[] = { "func_71165_d", "sendChatMessage" };
        method = FindPlayerMethod(env, names, 2, "(Ljava/lang/String;)V");
    }
    if (method) {
        jstring jmsg = env->NewStringUTF(message);
        env->CallVoidMethod(player, method, jmsg);
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(jmsg);
    }
}

float EntityPlayerSP::GetMoveForward(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return 0.0f;
    
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "field_70701_bs", "moveForward", "ba" };
        field = FindMovementField(env, names, 3);
    }
    if (field) {
        return env->GetFloatField(player, field);
    }
    return 0.0f;
}

float EntityPlayerSP::GetMoveStrafing(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return 0.0f;
    
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "field_70702_br", "moveStrafing", "az" };
        field = FindMovementField(env, names, 3);
    }
    if (field) {
        return env->GetFloatField(player, field);
    }
    return 0.0f;
}
