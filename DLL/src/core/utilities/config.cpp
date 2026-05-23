#include "config.h"
#include "../modulehandler/modulehandler.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "logger.h"
#include "json.hpp"
#include <Windows.h>
#include <algorithm>
#include <fstream>
#include <string>

using json = nlohmann::json;

static std::string GetMeshDir() {
    char appData[MAX_PATH] = {};
    DWORD len = GetEnvironmentVariableA("APPDATA", appData, MAX_PATH);
    std::string dir = (len > 0 && len < MAX_PATH) ? appData : ".";
    dir += "\\MeshClient";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
}

static std::string GetModuleConfigDir() {
    std::string dir = GetMeshDir() + "\\configs";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
}

static std::string SanitizeName(std::string name) {
    for (char& c : name) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ';
        if (!ok) c = '_';
    }
    while (!name.empty() && (name.front() == ' ' || name.front() == '.'))
        name.erase(name.begin());
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
        name.pop_back();
    if (name.empty()) name = "default";
    if (name.size() > 48) name.resize(48);
    return name;
}

static std::string PathForModuleConfig(const std::string& name) {
    return GetModuleConfigDir() + "\\" + SanitizeName(name) + ".json";
}

static std::string FileNameNoExt(const std::string& path) {
    size_t slash = path.find_last_of("\\/");
    size_t start = slash == std::string::npos ? 0 : slash + 1;
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || dot < start) dot = path.size();
    return path.substr(start, dot - start);
}

const char* Config::GetClientPath() {
    static std::string path = GetMeshDir() + "\\client.json";
    return path.c_str();
}

const char* Config::GetConfigDirPath() {
    static std::string path = GetModuleConfigDir();
    return path.c_str();
}

std::string Config::GetCurrentServerBase() {
    return Minecraft::GetServerBaseAddress();
}

bool Config::SaveClient() {
    try {
        json root;
        root["version"] = 2;
        root["keybinds"] = json::array();

        for (auto& module : ModuleManager::GetModules()) {
            root["keybinds"].push_back({
                {"name", module->GetName()},
                {"keybind", module->GetKeybind()}
            });
        }

        std::ofstream file(GetClientPath(), std::ios::trunc);
        if (!file.is_open()) {
            Logger::Error("Config: failed to open client config for writing");
            return false;
        }
        file << root.dump(4);
        Logger::Success("Client config saved");
        return true;
    } catch (...) {
        Logger::Error("Config: client save failed");
        return false;
    }
}

bool Config::LoadClient() {
    try {
        std::ifstream file(GetClientPath());
        if (!file.is_open()) {
            Logger::Warn("Config: no client config found");
            return false;
        }

        json root;
        file >> root;
        json entries = root.contains("keybinds") ? root["keybinds"] : root.value("modules", json::array());
        if (!entries.is_array()) return false;

        auto& modules = ModuleManager::GetModules();
        for (const auto& entry : entries) {
            std::string name = entry.value("name", "");
            for (auto& module : modules) {
                if (module->GetName() != name) continue;
                module->SetKeybind(entry.value("keybind", 0));
                break;
            }
        }

        Logger::Success("Client config loaded");
        return true;
    } catch (...) {
        Logger::Error("Config: client load failed");
        return false;
    }
}

bool Config::SaveModuleConfig(const std::string& name) {
    try {
        json root;
        root["version"] = 2;
        root["name"] = SanitizeName(name);
        root["serverBase"] = GetCurrentServerBase();
        root["modules"] = json::array();

        for (auto& module : ModuleManager::GetModules()) {
            root["modules"].push_back({
                {"name", module->GetName()},
                {"enabled", module->IsEnabled()},
                {"settings", module->SaveSettings()}
            });
        }

        std::ofstream file(PathForModuleConfig(name), std::ios::trunc);
        if (!file.is_open()) {
            Logger::Error("Config: failed to open module config for writing");
            return false;
        }
        file << root.dump(4);
        Logger::Success(("Module config saved: " + SanitizeName(name)).c_str());
        return true;
    } catch (...) {
        Logger::Error("Config: module save failed");
        return false;
    }
}

bool Config::LoadModuleConfig(const std::string& name) {
    try {
        std::ifstream file(PathForModuleConfig(name));
        if (!file.is_open()) {
            Logger::Warn(("Config: module config not found: " + SanitizeName(name)).c_str());
            return false;
        }

        json root;
        file >> root;
        if (!root.contains("modules") || !root["modules"].is_array()) return false;

        auto& modules = ModuleManager::GetModules();
        for (const auto& entry : root["modules"]) {
            std::string nameValue = entry.value("name", "");
            for (auto& module : modules) {
                if (module->GetName() != nameValue) continue;
                if (entry.contains("settings") && entry["settings"].is_object())
                    module->LoadSettings(entry["settings"]);
                module->SetEnabled(entry.value("enabled", false));
                break;
            }
        }

        Logger::Success(("Module config loaded: " + SanitizeName(name)).c_str());
        return true;
    } catch (...) {
        Logger::Error("Config: module load failed");
        return false;
    }
}

bool Config::ModuleConfigExists(const std::string& name) {
    DWORD attrs = GetFileAttributesA(PathForModuleConfig(name).c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

std::vector<ConfigInfo> Config::ListModuleConfigs(bool serverFiltered) {
    std::vector<ConfigInfo> result;
    std::string dir = GetModuleConfigDir();
    std::string pattern = dir + "\\*.json";
    std::string currentServer = GetCurrentServerBase();

    WIN32_FIND_DATAA data = {};
    HANDLE find = FindFirstFileA(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return result;

    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

        std::string path = dir + "\\" + data.cFileName;
        ConfigInfo info;
        info.path = path;
        info.name = FileNameNoExt(data.cFileName);

        try {
            std::ifstream file(path);
            json root;
            file >> root;
            info.name = root.value("name", info.name);
            info.serverBase = root.value("serverBase", "");
        } catch (...) {
            info.serverBase = "";
        }

        if (!serverFiltered || (!currentServer.empty() && info.serverBase == currentServer))
            result.push_back(info);
    } while (FindNextFileA(find, &data));

    FindClose(find);
    std::sort(result.begin(), result.end(), [](const ConfigInfo& a, const ConfigInfo& b) {
        return a.name < b.name;
    });
    return result;
}
