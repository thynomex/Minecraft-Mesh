#include "logger.h"
#include <ShlObj.h>

std::string InjectorLog::s_logPath = "";
std::mutex InjectorLog::s_mutex;
bool InjectorLog::s_initialized = false;

void InjectorLog::Init() {
    if (s_initialized) return;
    s_initialized = true;
    
    char appdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) {
        std::string meshDir = std::string(appdata) + "\\MeshClient";
        CreateDirectoryA(meshDir.c_str(), nullptr);
        s_logPath = meshDir + "\\Injector.log";
    } else {
        s_logPath = "Injector.log";
    }
    
    std::ofstream logFile(s_logPath, std::ios::trunc);
    if (logFile.is_open()) {
        logFile << "=== MeshClient Injector Log ===" << std::endl;
        logFile << "Started: " << GetTimestamp() << std::endl;
        logFile << "===============================" << std::endl << std::endl;
        logFile.close();
    }
}

std::string InjectorLog::GetTimestamp() {
    time_t now = time(nullptr);
    struct tm tstruct;
    char buf[80];
    localtime_s(&tstruct, &now);
    strftime(buf, sizeof(buf), "%Y-%m-%d %X", &tstruct);
    return std::string(buf);
}

void InjectorLog::Write(const std::string& level, const std::string& msg) {
    std::lock_guard<std::mutex> lock(s_mutex);
    std::ofstream logFile(s_logPath, std::ios::app);
    if (logFile.is_open()) {
        logFile << "[" << GetTimestamp() << "] [" << level << "] " << msg << std::endl;
        logFile.close();
    }
}

void InjectorLog::Info(const std::string& msg) { Write("INFO", msg); }
void InjectorLog::Error(const std::string& msg) { Write("ERROR", msg); }
void InjectorLog::Success(const std::string& msg) { Write("OK", msg); }
