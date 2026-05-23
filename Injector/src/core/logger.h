#pragma once
#include <string>
#include <fstream>
#include <ctime>
#include <mutex>

class InjectorLog {
public:
    static void Init();
    static void Info(const std::string& msg);
    static void Error(const std::string& msg);
    static void Success(const std::string& msg);
    
private:
    static std::string s_logPath;
    static std::mutex s_mutex;
    static bool s_initialized;
    
    static std::string GetTimestamp();
    static void Write(const std::string& level, const std::string& msg);
};
