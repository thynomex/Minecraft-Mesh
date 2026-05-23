#pragma once

class Core {
public:
    static void Init();
    static void Shutdown();
    static bool IsRunning();
    
    static bool s_running;
};
