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
    
    return 0;
}

void Core::Init(HMODULE module) {
    g_module = module;
    // Spawn a background thread so DllMain returns immediately
    HANDLE hThread = CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
    if (hThread) CloseHandle(hThread);
}

void Core::Shutdown() {
    Logger::Info("Shutting down MeshClient...");
    s_running = false;
    
    UIRendering::Shutdown();
    ModuleManager::Shutdown();
    SDK::Shutdown();
    Java::Shutdown();
    
    Logger::Info("Goodbye!");
    CrashDiagnostics::Shutdown();
    Logger::Shutdown();
}

bool Core::IsRunning() {
    return s_running;
}
