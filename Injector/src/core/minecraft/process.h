#pragma once
#include <Windows.h>
#include <string>
#include <vector>

struct ProcessInfo {
    DWORD pid;
    std::string name;
    std::string windowTitle;  // Actual window title from HWND
    std::string clientType;
};

class ProcessScanner {
public:
    static std::vector<ProcessInfo> FindMinecraftProcesses();
    static bool InjectDLL(DWORD pid, const std::string& dllPath);
};
