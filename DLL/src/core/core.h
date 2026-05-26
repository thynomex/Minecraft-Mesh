#pragma once

#include <Windows.h>

class Core {
public:
    static void Init(HMODULE module);
    static void Shutdown();
    static bool IsRunning();
    
    static bool s_running;
};
