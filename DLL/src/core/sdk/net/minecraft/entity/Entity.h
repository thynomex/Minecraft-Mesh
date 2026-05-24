#pragma once
#include <jni.h>
#include <string>

class Entity {
public:
    static double GetPosX(jobject entity);
    static double GetPosY(jobject entity);
    static double GetPosZ(jobject entity);
    
    // Interpolated render position
    static double GetLastTickPosX(jobject entity);
    static double GetLastTickPosY(jobject entity);
    static double GetLastTickPosZ(jobject entity);
    static double GetMotionX(jobject entity);
    static double GetMotionY(jobject entity);
    static double GetMotionZ(jobject entity);
    static int GetTicksExisted(jobject entity);
    static int GetEntityId(jobject entity);
    static std::string GetUniqueId(jobject entity);
    
    static float GetRotationYaw(jobject entity);
    static float GetRotationPitch(jobject entity);
    
    static void SetRotationYaw(jobject entity, float yaw);
    static void SetRotationPitch(jobject entity, float pitch);
    
    static bool IsOnGround(jobject entity);
    static bool IsDead(jobject entity);
    static bool IsInvisible(jobject entity);
    static bool IsSneaking(jobject entity);
    
    // Bounding box dimensions
    static float GetHeight(jobject entity);
    static float GetWidth(jobject entity);
    
    // Entity eye height (for tracer lines)
    static float GetEyeHeight(jobject entity);
    static std::string GetName(jobject entity);
    static std::string GetDisplayNameText(jobject entity);
    static std::string GetTeamName(jobject entity);
    static char GetNameColorCode(jobject entity);
    
    // Check if entity is instance of a class
    static bool IsInstanceOf(jobject entity, jclass clazz);
    
    // Distance calculation
    static double GetDistanceTo(jobject entity, double x, double y, double z);
};
