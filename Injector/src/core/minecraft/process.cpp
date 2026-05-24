#include "process.h"
#include "../logger.h"
#include <Windows.h>
#include <TlHelp32.h>
#include <Psapi.h>
#include <algorithm>
#include <set>

#pragma comment(lib, "Psapi.lib")

// Helper: get window title for a given PID by enumerating top-level windows
static std::string GetWindowTitleForPID(DWORD targetPid) {
    struct EnumData {
        DWORD pid;
        std::wstring title;
    } data{targetPid, L""};
    
    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* d = reinterpret_cast<EnumData*>(lParam);
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid != d->pid) return TRUE;
        if (!IsWindowVisible(hwnd)) return TRUE;
        
        wchar_t buf[512];
        int len = GetWindowTextW(hwnd, buf, 512);
        if (len > 0) {
            d->title = buf;
            return FALSE; // Found it, stop
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&data));
    
    // Convert wstring to string
    std::string result;
    result.reserve(data.title.size());
    for (auto wc : data.title)
        result.push_back(static_cast<char>(wc));
    return result;
}

static bool ProcessHasModule(DWORD pid, const char* moduleNeedle) {
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!process) return false;

    HMODULE modules[1024] = {};
    DWORD needed = 0;
    bool found = false;
    if (EnumProcessModules(process, modules, sizeof(modules), &needed)) {
        int count = (int)(needed / sizeof(HMODULE));
        for (int i = 0; i < count; ++i) {
            char moduleName[MAX_PATH] = {};
            if (!GetModuleBaseNameA(process, modules[i], moduleName, sizeof(moduleName)))
                continue;
            std::string lower = moduleName;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            if (lower.find(moduleNeedle) != std::string::npos) {
                found = true;
                break;
            }
        }
    }

    CloseHandle(process);
    return found;
}

static std::string DetectClientType(const std::string& processName, const std::string& title) {
    std::string combined = processName + " " + title;
    std::transform(combined.begin(), combined.end(), combined.begin(), ::tolower);
    if (combined.find("lunar") != std::string::npos) return "Lunar";
    if (combined.find("badlion") != std::string::npos) return "Badlion";
    if (combined.find("forge") != std::string::npos) return "Forge";
    if (combined.find("minecraft") != std::string::npos) return "Minecraft";
    return "Java";
}

std::vector<ProcessInfo> ProcessScanner::FindMinecraftProcesses() {
    InjectorLog::Info("Scanning for Minecraft processes...");
    std::vector<ProcessInfo> results;
    
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        InjectorLog::Error("CreateToolhelp32Snapshot failed (error " + std::to_string(GetLastError()) + ")");
        return results;
    }
    
    PROCESSENTRY32W pe32;
    pe32.dwSize = sizeof(PROCESSENTRY32W);
    std::set<DWORD> seen;
    
    if (Process32FirstW(snapshot, &pe32)) {
        do {
            std::wstring wname(pe32.szExeFile);
            std::string name;
            name.reserve(wname.size());
            for (auto wc : wname)
                name.push_back(static_cast<char>(wc));
            
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            
            std::string winTitle = GetWindowTitleForPID(pe32.th32ProcessID);
            std::string lowerTitle = winTitle;
            std::transform(lowerTitle.begin(), lowerTitle.end(), lowerTitle.begin(), ::tolower);

            bool javaProcess = lower == "javaw.exe" || lower == "java.exe";
            bool knownClientProcess =
                lower.find("lunar") != std::string::npos ||
                lower.find("badlion") != std::string::npos ||
                lower.find("minecraft") != std::string::npos;
            bool knownTitle =
                lowerTitle.find("lunar") != std::string::npos ||
                lowerTitle.find("badlion") != std::string::npos ||
                lowerTitle.find("minecraft") != std::string::npos;
            bool hasJvm = knownClientProcess || javaProcess || knownTitle
                ? ProcessHasModule(pe32.th32ProcessID, "jvm.dll")
                : false;

            if ((javaProcess || knownClientProcess || knownTitle || hasJvm) && !seen.count(pe32.th32ProcessID)) {
                seen.insert(pe32.th32ProcessID);
                
                ProcessInfo info;
                info.pid = pe32.th32ProcessID;
                info.name = name;
                info.windowTitle = winTitle.empty() ? "(no window)" : winTitle;
                info.clientType = DetectClientType(name, info.windowTitle);
                results.push_back(info);
                
                InjectorLog::Info("Found " + info.clientType + ": [" + info.windowTitle + "] PID: " + std::to_string(info.pid));
            }
        } while (Process32NextW(snapshot, &pe32));
    }
    
    CloseHandle(snapshot);
    InjectorLog::Info("Scan complete: " + std::to_string(results.size()) + " process(es) found");
    return results;
}

bool ProcessScanner::InjectDLL(DWORD pid, const std::string& dllPath) {
    InjectorLog::Info("Starting injection into PID " + std::to_string(pid));
    InjectorLog::Info("DLL path: " + dllPath);
    
    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hProcess) {
        InjectorLog::Error("OpenProcess failed (error " + std::to_string(GetLastError()) + ")");
        return false;
    }
    InjectorLog::Info("Process opened successfully");
    
    // Allocate memory in target process for DLL path
    size_t pathLen = dllPath.length() + 1;
    LPVOID remoteMem = VirtualAllocEx(hProcess, nullptr, pathLen, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteMem) {
        InjectorLog::Error("VirtualAllocEx failed (error " + std::to_string(GetLastError()) + ")");
        CloseHandle(hProcess);
        return false;
    }
    InjectorLog::Info("Memory allocated in target process at 0x" + 
        std::to_string(reinterpret_cast<uintptr_t>(remoteMem)));
    
    // Write DLL path to target process
    SIZE_T bytesWritten = 0;
    if (!WriteProcessMemory(hProcess, remoteMem, dllPath.c_str(), pathLen, &bytesWritten)) {
        InjectorLog::Error("WriteProcessMemory failed (error " + std::to_string(GetLastError()) + ")");
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }
    InjectorLog::Info("Wrote " + std::to_string(bytesWritten) + " bytes to target process");
    
    // Get address of LoadLibraryA
    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPTHREAD_START_ROUTINE loadLibAddr = (LPTHREAD_START_ROUTINE)GetProcAddress(hKernel32, "LoadLibraryA");
    
    if (!loadLibAddr) {
        InjectorLog::Error("GetProcAddress(LoadLibraryA) failed");
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }
    InjectorLog::Info("LoadLibraryA resolved");
    
    // Create remote thread to call LoadLibraryA with our DLL path
    HANDLE hThread = CreateRemoteThread(hProcess, nullptr, 0, loadLibAddr, remoteMem, 0, nullptr);
    if (!hThread) {
        InjectorLog::Error("CreateRemoteThread failed (error " + std::to_string(GetLastError()) + ")");
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }
    InjectorLog::Info("Remote thread created, waiting for completion...");
    
    DWORD waitResult = WaitForSingleObject(hThread, 5000);
    if (waitResult == WAIT_TIMEOUT) {
        InjectorLog::Error("Remote thread timed out after 5 seconds");
    } else if (waitResult == WAIT_OBJECT_0) {
        DWORD exitCode = 0;
        GetExitCodeThread(hThread, &exitCode);
        if (exitCode == 0) {
            InjectorLog::Error("LoadLibraryA returned NULL — DLL may not exist at path or failed to load");
            VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
            CloseHandle(hThread);
            CloseHandle(hProcess);
            return false;
        }
        InjectorLog::Success("LoadLibraryA returned 0x" + std::to_string(exitCode) + " — injection successful!");
    }
    
    VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
    CloseHandle(hThread);
    CloseHandle(hProcess);
    
    return true;
}
