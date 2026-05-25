#pragma once
#include <jni.h>

class Java {
public:
    static bool Init();
    static void Shutdown();

    // Returns a JNIEnv valid for the calling thread, attaching as a daemon
    // if necessary. Daemon attachment means the JVM does not wait on these
    // threads at shutdown, so we do not need to detach them ourselves.
    // Returns nullptr if the JVM is unavailable or attach fails.
    static JNIEnv* GetEnv();
    static JavaVM* GetJVM();

    static int GetMinecraftVersion();

private:
    static JavaVM* s_jvm;
    static int s_mcVersion;
};
