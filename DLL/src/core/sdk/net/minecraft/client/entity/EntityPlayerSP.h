#pragma once
#include <jni.h>

class EntityPlayerSP {
public:
    static void SetSprinting(jobject player, bool sprinting);
    static bool IsSprinting(jobject player);
    
    static void SendChatMessage(jobject player, const char* message);
    
    static float GetMoveForward(jobject player);
    static float GetMoveStrafing(jobject player);
};
