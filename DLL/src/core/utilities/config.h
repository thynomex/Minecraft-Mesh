#pragma once
#include <string>
#include <vector>

struct ConfigInfo {
    std::string name;
    std::string path;
    std::string serverBase;
};

class Config {
public:
    static bool SaveClient();
    static bool LoadClient();
    static bool SaveModuleConfig(const std::string& name);
    static bool LoadModuleConfig(const std::string& name);
    static bool DeleteModuleConfig(const std::string& name);
    static bool ModuleConfigExists(const std::string& name);
    static std::vector<ConfigInfo> ListModuleConfigs(bool serverFiltered);
    static const char* GetClientPath();
    static const char* GetConfigDirPath();
    static std::string GetCurrentServerBase();
    static bool& PerformanceDebug();

    static bool Save() { return SaveClient(); }
    static bool Load() { return LoadClient(); }
    static const char* GetPath() { return GetClientPath(); }
};
