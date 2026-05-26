#pragma once

#include <jni.h>

class SilentRotationManager {
public:
    static void SetActive(float yaw, float pitch, bool moveFix, bool visualHead);
    static void Disable();
    static bool IsActive();
    static float ServerYaw();
    static float ServerPitch();
    static bool EnsureMovementInputHook();

    static bool OnPacketWrite(JNIEnv* env, jobject ctx, jobject packet);
    static void ApplyMoveFix();
    static void ApplyVisualHead();
};
