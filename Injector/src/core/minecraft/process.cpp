#include "process.h"
#include "../logger.h"
#include <Windows.h>
#include <TlHelp32.h>
#include <algorithm>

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
    
    if (Process32FirstW(snapshot, &pe32)) {
        do {
            std::wstring wname(pe32.szExeFile);
            std::string name;
            name.reserve(wname.size());
            for (auto wc : wname)
                name.push_back(static_cast<char>(wc));
            
            // Look for javaw.exe or java.exe (Minecraft runs on Java)
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            
            if (lower == "javaw.exe" || lower == "java.exe") {
                ProcessInfo info;
                info.pid = pe32.th32ProcessID;
                info.name = "Minecraft (" + name + ")";
                results.push_back(info);
                InjectorLog::Info("Found: " + info.name + " [PID: " + std::to_string(info.pid) + "]");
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
