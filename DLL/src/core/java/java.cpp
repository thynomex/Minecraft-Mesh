#include "java.h"
#include "../utilities/logger.h"
#include <Windows.h>
#include <TlHelp32.h>

JavaVM* Java::s_jvm = nullptr;
JNIEnv* Java::s_env = nullptr;
int Java::s_mcVersion = 0;

// Find JVM by enumerating loaded modules
static JavaVM* FindJVM() {
    typedef jint(JNICALL *GetCreatedJavaVMs)(JavaVM**, jsize, jsize*);
    
    HMODULE hJvm = GetModuleHandleA("jvm.dll");
    if (!hJvm) return nullptr;
    
    GetCreatedJavaVMs pGetCreatedJavaVMs = (GetCreatedJavaVMs)GetProcAddress(hJvm, "JNI_GetCreatedJavaVMs");
    if (!pGetCreatedJavaVMs) return nullptr;
    
    JavaVM* jvm = nullptr;
    jsize vmCount = 0;
    
    jint result = pGetCreatedJavaVMs(&jvm, 1, &vmCount);
    if (result != JNI_OK || vmCount == 0) return nullptr;
    
    return jvm;
}

bool Java::Init() {
    s_jvm = FindJVM();
    if (!s_jvm) return false;
    
    // Attach current thread to JVM
    jint result = s_jvm->GetEnv((void**)&s_env, JNI_VERSION_1_8);
    if (result == JNI_EDETACHED) {
        result = s_jvm->AttachCurrentThread((void**)&s_env, nullptr);
    }
    
    if (result != JNI_OK) {
        Logger::Error("Failed to attach to JVM thread");
        return false;
    }
    
    // Detect Minecraft version (1.8.9)
    s_mcVersion = 10809; // 1.8.9
    
    return true;
}

void Java::Shutdown() {
    if (s_jvm && s_env) {
        s_jvm->DetachCurrentThread();
    }
    s_jvm = nullptr;
    s_env = nullptr;
}

JNIEnv* Java::GetEnv() {
    if (!s_jvm) return nullptr;
    
    JNIEnv* env = nullptr;
    jint result = s_jvm->GetEnv((void**)&env, JNI_VERSION_1_8);
    
    if (result == JNI_EDETACHED) {
        s_jvm->AttachCurrentThread((void**)&env, nullptr);
    }
    
    return env;
}

JavaVM* Java::GetJVM() {
    return s_jvm;
}

int Java::GetMinecraftVersion() {
    return s_mcVersion;
}
