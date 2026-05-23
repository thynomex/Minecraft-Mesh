#pragma once
#include <jni.h>

class GameSettings {
public:
    static bool IsKeyDown(jobject settings, int keyCode);
    static void SetKeyBindState(jobject settings, int keyCode, bool pressed);
};
