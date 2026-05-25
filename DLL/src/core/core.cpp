#include "core.h"
#include "java/java.h"
#include "sdk/sdk.h"
#include "rendering/uirendering.h"
#include "modulehandler/modulehandler.h"
#include "utilities/logger.h"
#include "utilities/keys.h"
#include "utilities/crash_diagnostics.h"
#include <Windows.h>
#include <chrono>
#include <thread>

bool Core::s_running = false;
static HMODULE g_module = nullptr;

static DWORD WINAPI MainThread(LPVOID param) {
    HMODULE selfModule = (HMODULE)param;

    Logger::Init("MeshClient");
    CrashDiagnostics::Init(g_module);
    CrashDiagnostics::ScopedPhase phase("core:init");
    Logger::Info("Initializing MeshClient v1.0...");
    
    // Wait for JVM
    Logger::Info("Waiting for JVM...");
    int attempts = 0;
    while (!Java::Init()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (++attempts > 60) {
            Logger::Error("JVM attach timed out after 60s");
            return 1;
        }
    }
    Logger::Success("JVM attached successfully");
    
    // Initialize SDK
    Logger::Info("Initializing SDK...");
    if (!SDK::Init()) {
        Logger::Error("SDK initialization failed!");
        return 1;
    }
    Logger::Success("SDK initialized");
    
    // Load modules
    Logger::Info("Loading modules...");
    ModuleManager::Init();
    Logger::Success("Modules loaded");
    
    // Setup rendering hooks (non-blocking — hook fires on first frame)
    Logger::Info("Setting up rendering...");
    UIRendering::Init();
    Logger::Success("Rendering initialized");
    
    Core::s_running = true;
    Logger::Success("MeshClient v1.0 ready! Press INSERT to open menu.");

    // Keep the DLL alive. Module updates run from the render/client frame so
    // JNI-heavy modules do not touch Minecraft from this background thread.
    CrashDiagnostics::SetPhase("core:idle");
    while (Core::s_running) {
        CrashDiagnostics::Heartbeat();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    // Drive shutdown from this worker thread (which is attached to the JVM)
    // rather than from DllMain — JNI calls under the loader lock would
    // deadlock with the JVM's own classloader.
    Logger::Info("MainThread: shutting down subsystems...");
    UIRendering::Shutdown();
    ModuleManager::Shutdown();
    SDK::Shutdown();
    Java::Shutdown();
    CrashDiagnostics::Shutdown();
    Logger::Info("MainThread: goodbye!");
    Logger::Shutdown();

    if (selfModule) {
        // Unload self cleanly on the worker thread; the loader will run
        // DLL_PROCESS_DETACH afterwards with the JVM no longer in play.
        FreeLibraryAndExitThread(selfModule, 0);
    }
    return 0;
}

void Core::Init(HMODULE hModule) {
    g_module = hModule;
    // Spawn a background thread so DllMain returns immediately. The thread
    // owns the full lifecycle (init + run + teardown + self-unload).
    HANDLE hThread = CreateThread(nullptr, 0, MainThread, (LPVOID)hModule, 0, nullptr);
    if (hThread) CloseHandle(hThread);
}

void Core::Shutdown() {
    // Signal the worker thread to exit its loop. The worker thread performs
    // the actual JNI-bearing teardown (see MainThread). Callers from DllMain
    // MUST NOT do JNI work themselves — that path runs under the loader lock.
    s_running = false;
}

bool Core::IsRunning() {
    return s_running;
}
