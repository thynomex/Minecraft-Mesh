#pragma once
#include <jni.h>
#include <string>
#include "../../../strayCache.h"

class Minecraft {
public:
    static jobject GetInstance();
    static jobject GetThePlayer();
    static jobject GetTheWorld();
    static jobject GetGameSettings();
    static jobject GetObjectMouseOver();
    static bool HasCurrentScreen();
    static bool SetInGameFocus(bool focused);
    static std::string GetServerBaseAddress();
    static bool IsPlayerUsingItem();
    
    static float GetTimer();
    static bool SetRightClickDelay(int delay);
};
