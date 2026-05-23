#pragma once
#include <jni.h>

class EntityLivingBase {
public:
    static float GetHealth(jobject entity);
    static float GetMaxHealth(jobject entity);
    
    static void SetMotionX(jobject entity, double motion);
    static void SetMotionY(jobject entity, double motion);
    static void SetMotionZ(jobject entity, double motion);
    
    static double GetMotionX(jobject entity);
    static double GetMotionY(jobject entity);
    static double GetMotionZ(jobject entity);
    
    // Hurt time for hit detection visuals
    static int GetHurtTime(jobject entity);

    static float GetRenderYawOffset(jobject entity);
    static float GetPrevRenderYawOffset(jobject entity);
    static float GetRotationYawHead(jobject entity);
    static float GetPrevRotationYawHead(jobject entity);
    static float GetLimbSwing(jobject entity);
    static float GetLimbSwingAmount(jobject entity);
    static float GetPrevLimbSwingAmount(jobject entity);
    static float GetSwingProgress(jobject entity, float partialTicks);
};
