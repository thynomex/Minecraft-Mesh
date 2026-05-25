#include "java.h"
#include "../utilities/logger.h"
#include <Windows.h>
#include <TlHelp32.h>

JavaVM* Java::s_jvm = nullptr;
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

    // Probe attachment on the calling thread so we fail fast if the VM is unhappy.
    if (!GetEnv()) {
        Logger::Error("Failed to attach to JVM thread");
        return false;
    }

    // Detect Minecraft version (1.8.9)
    s_mcVersion = 10809; // 1.8.9

    return true;
}

void Java::Shutdown() {
    // Intentionally do not call DetachCurrentThread here. All attachments are
    // daemon attachments (see GetEnv), so the JVM will not block on them at
    // process exit, and we cannot iterate other threads to detach them anyway.
    s_jvm = nullptr;
}

JNIEnv* Java::GetEnv() {
    if (!s_jvm) return nullptr;

    JNIEnv* env = nullptr;
    jint result = s_jvm->GetEnv((void**)&env, JNI_VERSION_1_8);
    if (result == JNI_OK)
        return env;
    if (result != JNI_EDETACHED)
        return nullptr;

    JavaVMAttachArgs args{};
    args.version = JNI_VERSION_1_8;
    args.name = const_cast<char*>("MeshClient");
    args.group = nullptr;

    if (s_jvm->AttachCurrentThreadAsDaemon((void**)&env, &args) != JNI_OK)
        return nullptr;
    return env;
}

JavaVM* Java::GetJVM() {
    return s_jvm;
}

int Java::GetMinecraftVersion() {
    return s_mcVersion;
}
