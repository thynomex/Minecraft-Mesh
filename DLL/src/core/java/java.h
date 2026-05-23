#pragma once
#include <jni.h>

class Java {
public:
    static bool Init();
    static void Shutdown();
    
    static JNIEnv* GetEnv();
    static JavaVM* GetJVM();
    
    static int GetMinecraftVersion();
    
private:
    static JavaVM* s_jvm;
    static JNIEnv* s_env;
    static int s_mcVersion;
};
