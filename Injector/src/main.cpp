#include <Windows.h>
#include "core/core.h"
#include "core/logger.h"

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    InjectorLog::Init();
    InjectorLog::Info("Injector started");

    Core core;
    core.Run();
    
    InjectorLog::Info("Injector exiting");
    return 0;
}
