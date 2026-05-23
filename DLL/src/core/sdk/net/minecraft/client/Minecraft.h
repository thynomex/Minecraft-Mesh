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
    static bool HasCurrentScreen();
    static std::string GetServerBaseAddress();
    
    static float GetTimer();
    static void SetRightClickDelay(int delay);
};
