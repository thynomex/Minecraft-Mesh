#include "entry.h"
#include "core/core.h"
#include <Windows.h>

static HMODULE g_hModule = nullptr;

void Main::Init(HMODULE hModule) {
    g_hModule = hModule;
    Core::Init(hModule); // Spawns its own background thread
}

void Main::Shutdown() {
    Core::Shutdown();
    if (g_hModule) {
        FreeLibraryAndExitThread(g_hModule, 0);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            CreateThread(nullptr, 0, (LPTHREAD_START_ROUTINE)Main::Init, hModule, 0, nullptr);
            break;
            
        case DLL_PROCESS_DETACH:
            Main::Shutdown();
            break;
    }
    return TRUE;
}
