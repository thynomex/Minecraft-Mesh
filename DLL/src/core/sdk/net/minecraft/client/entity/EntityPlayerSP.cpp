#include "EntityPlayerSP.h"
#include "../../../../../java/java.h"
#include "../../../../strayCache.h"

static jmethodID FindPlayerMethod(JNIEnv* env, const char* const* names, int count, const char* sig) {
    for (int i = 0; i < count; ++i) {
        jmethodID method = env->GetMethodID(StrayCache::entityPlayerSPClass, names[i], sig);
        if (method) return method;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    for (int i = 0; i < count; ++i) {
        jmethodID method = env->GetMethodID(StrayCache::entityLivingBaseClass, names[i], sig);
        if (method) return method;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    return nullptr;
}

static jfieldID FindMovementField(JNIEnv* env, const char* const* names, int count) {
    jclass classes[] = { StrayCache::entityPlayerSPClass, StrayCache::entityLivingBaseClass };
    for (jclass clazz : classes) {
        if (!clazz) continue;
        for (int i = 0; i < count; ++i) {
            jfieldID field = env->GetFieldID(clazz, names[i], "F");
            if (field) return field;
            if (env->ExceptionCheck()) env->ExceptionClear();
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
