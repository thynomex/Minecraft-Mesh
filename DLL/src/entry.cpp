#include "entry.h"
#include "core/core.h"
#include <Windows.h>

static HMODULE g_hModule = nullptr;

void Main::Init(HMODULE hModule) {
    g_hModule = hModule;
    Core::Init(hModule); // Spawns its own background thread which will own teardown
}

void Main::Shutdown() {
    // Signal-only. The worker thread (MainThread in core.cpp) performs the
    // actual JNI-bearing teardown — running it here would either run under the
    // loader lock (deadlocks with the JVM) or race the worker thread.
    Core::Shutdown();
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            Main::Init(hModule);
            break;

        case DLL_PROCESS_DETACH:
            // DO NOT do JNI work here — we are under the loader lock. Just
            // signal the worker thread; if the process is exiting it will be
            // terminated anyway, and if we are being remotely unloaded the
            // worker thread should have already finished and called
            // FreeLibraryAndExitThread on itself before we get here.
            Main::Shutdown();
            break;
    }
    return TRUE;
}
