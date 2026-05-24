#pragma once
#include <jni.h>

// Cached global references to Minecraft classes
struct StrayCache {
    // Minecraft classes (obfuscated names for 1.8.9)
    static jclass minecraftClass;
    static jclass entityPlayerSPClass;
    static jclass entityClass;
    static jclass entityLivingBaseClass;
    static jclass entityPlayerClass;
    static jclass worldClass;
    static jclass gameSettingsClass;
    static jclass vec3Class;
    static jclass stringClass;
    static jclass listClass;
    
    // Minecraft instance
    static jobject mcInstance;
    
    static jclass FindClass(JNIEnv* env, const char* name);
    static jobject GetClassLoader(JNIEnv* env);
    static void Init(JNIEnv* env);
    static void Cleanup(JNIEnv* env);
};
