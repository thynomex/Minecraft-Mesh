#include "EntityPlayer.h"
#include "../../../../../java/java.h"
#include "../../../../strayCache.h"

bool EntityPlayer::IsUsingItem(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return false;
    
    jmethodID method = env->GetMethodID(StrayCache::entityPlayerClass, "isUsingItem", "()Z");
    if (method) {
        return env->CallBooleanMethod(player, method);
    }
    return false;
}

int EntityPlayer::GetFoodLevel(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return 20;
    
    jfieldID foodStatsField = env->GetFieldID(StrayCache::entityPlayerClass, "bE", "Labt;"); // foodStats
    if (!foodStatsField) return 20;
    
    jobject foodStats = env->GetObjectField(player, foodStatsField);
    if (!foodStats) return 20;
    
    jclass foodStatsClass = env->GetObjectClass(foodStats);
    jmethodID getFoodLevel = env->GetMethodID(foodStatsClass, "getFoodLevel", "()I");
    
    int level = 20;
    if (getFoodLevel) {
        level = env->CallIntMethod(foodStats, getFoodLevel);
    }
    
    env->DeleteLocalRef(foodStatsClass);
    env->DeleteLocalRef(foodStats);
    
    return level;
}
