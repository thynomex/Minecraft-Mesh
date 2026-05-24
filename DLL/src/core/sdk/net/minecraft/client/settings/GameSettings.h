#pragma once
#include <jni.h>

class GameSettings {
public:
    static bool IsKeyDown(jobject settings, int keyCode);
    static bool SetKeyBindState(jobject settings, int keyCode, bool pressed);
    static bool SetSneakKeyState(jobject settings, bool pressed);
    static bool IsSneakKeyDown(jobject settings);
};
