#pragma once
#include <jni.h>

class EntityPlayer {
public:
    static bool IsUsingItem(jobject player);
    static int GetFoodLevel(jobject player);
};
