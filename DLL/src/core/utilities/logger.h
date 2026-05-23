#pragma once
#include <Windows.h>
#include <ShlObj.h>
#include <string>
#include <fstream>
#include <ctime>
#include <mutex>

class Logger {
public:
    static void Init(const char* title) {
        // Don't alloc console or redirect stdout — that captures Minecraft's output too.
        // Just open a log file.
        
        char appdata[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) {
            std::string meshDir = std::string(appdata) + "\\MeshClient";
            CreateDirectoryA(meshDir.c_str(), nullptr);
            s_logPath = meshDir + "\\Mesh.log";
        } else {
            s_logPath = "Mesh.log";
        }
        
        // Clear/create log file
        std::ofstream logFile(s_logPath, std::ios::trunc);
        if (logFile.is_open()) {
            logFile << "=== MeshClient Log ===" << std::endl;
            logFile << "Started: " << GetTimestamp() << std::endl;
            logFile << "=====================" << std::endl << std::endl;
            logFile.close();
        }
        
        Info("Logger initialized (file-only mode)");
    }
    
    static void Shutdown() {
        WriteToFile("=== Session Ended ===");
    }
    
    static void Info(const char* msg) {
        WriteToFile(std::string("[INFO] ") + msg);
    }
    
    static void Success(const char* msg) {
        WriteToFile(std::string("[OK] ") + msg);
    }
    
    static void Error(const char* msg) {
        WriteToFile(std::string("[ERROR] ") + msg);
    }
    
    static void Warn(const char* msg) {
        WriteToFile(std::string("[WARN] ") + msg);
    }
    
private:
    static std::string s_logPath;
    static std::mutex s_mutex;
    
    static std::string GetTimestamp() {
        time_t now = time(nullptr);
        struct tm tstruct;
        char buf[80];
        localtime_s(&tstruct, &now);
        strftime(buf, sizeof(buf), "%Y-%m-%d %X", &tstruct);
        return std::string(buf);
    }
    
    static void WriteToFile(const std::string& msg) {
        std::lock_guard<std::mutex> lock(s_mutex);
        std::ofstream logFile(s_logPath, std::ios::app);
        if (logFile.is_open()) {
            logFile << "[" << GetTimestamp() << "] " << msg << std::endl;
            logFile.close();
        }
    }
};
