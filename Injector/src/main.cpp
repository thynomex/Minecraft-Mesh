#include <Windows.h>
#include "core/core.h"
#include "core/folder/folder.h"
#include "core/logger.h"
#include <fstream>

// Copy DLL to AppData before injection
static void PrepareDLL() {
    FolderUtils::EnsureAppDataFolder();
    std::string destPath = FolderUtils::GetDLLPath();
    
    // Try to copy from same directory as injector
    char exePath[MAX_PATH];
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string exeDir(exePath);
    exeDir = exeDir.substr(0, exeDir.find_last_of("\\/"));
    std::string srcPath = exeDir + "\\Mesh.dll";
    
    InjectorLog::Info("Source DLL: " + srcPath);
    InjectorLog::Info("Dest DLL: " + destPath);
    
    if (CopyFileA(srcPath.c_str(), destPath.c_str(), FALSE)) {
        InjectorLog::Success("DLL copied to AppData");
    } else {
        DWORD err = GetLastError();
        InjectorLog::Error("Failed to copy DLL (error " + std::to_string(err) + ")");
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    InjectorLog::Init();
    InjectorLog::Info("Injector started");
    
    PrepareDLL();
    
    Core core;
    core.Run();
    
    InjectorLog::Info("Injector exiting");
    return 0;
}
