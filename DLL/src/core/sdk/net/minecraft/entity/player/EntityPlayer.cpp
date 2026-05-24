#include "EntityPlayer.h"
#include "../../../../../java/java.h"
#include "../../../../strayCache.h"
#include "../../../../mapping_resolver.h"

bool EntityPlayer::IsUsingItem(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return false;
    
    jmethodID method = MappingResolver::Method(env,
        MappingResolver::ResolveClass(env, McClassId::EntityPlayer),
        { "isUsingItem", "func_71039_bw", "bS" }, "()Z");
    if (!method)
        method = MappingResolver::Method(env, StrayCache::entityPlayerClass,
            { "isUsingItem", "func_71039_bw", "bS" }, "()Z");
    if (method) {
        return env->CallBooleanMethod(player, method);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    return false;
}

int EntityPlayer::GetFoodLevel(jobject player) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !player) return 20;
    
    jfieldID foodStatsField = MappingResolver::Field(env,
        MappingResolver::ResolveClass(env, McClassId::EntityPlayer),
        { "field_71100_bB", "foodStats", "bE" }, "Labt;");
    if (!foodStatsField)
        foodStatsField = MappingResolver::Field(env, StrayCache::entityPlayerClass,
            { "field_71100_bB", "foodStats", "bE" }, "Lnet/minecraft/util/FoodStats;");
    if (!foodStatsField) return 20;
    
    jobject foodStats = env->GetObjectField(player, foodStatsField);
    if (!foodStats) return 20;
    
    jclass foodStatsClass = env->GetObjectClass(foodStats);
    jmethodID getFoodLevel = MappingResolver::Method(env, foodStatsClass,
        { "getFoodLevel", "func_75116_a", "a" }, "()I");
    
    int level = 20;
    if (getFoodLevel) {
        level = env->CallIntMethod(foodStats, getFoodLevel);
    }
    
    env->DeleteLocalRef(foodStatsClass);
    env->DeleteLocalRef(foodStats);
    
    return level;
}
