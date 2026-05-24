#pragma once

#include <Windows.h>
#include <gl/GL.h>
#include <jni.h>

struct RenderFrameContext {
    JNIEnv* env = nullptr;
    jobject world = nullptr;
    jobject localPlayer = nullptr;

    double model[16] = {};
    double projection[16] = {};
    GLint viewport[4] = {};

    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;

    double localX = 0.0;
    double localY = 0.0;
    double localZ = 0.0;
    double localEyeY = 0.0;
    float localYaw = 0.0f;
    float localPitch = 0.0f;
    float partialTicks = 1.0f;

    DWORD tick = 0;
    int frameId = 0;
    bool valid = false;
};
