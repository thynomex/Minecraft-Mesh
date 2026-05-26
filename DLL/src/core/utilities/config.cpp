#include "config.h"
#include "../modulehandler/modulehandler.h"
#include "../managers/friends_manager.h"
#include "../managers/teams_manager.h"
#include "../rendering/menu/menu.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "logger.h"
#include "json.hpp"
#include <Windows.h>
#include <algorithm>
#include <fstream>
#include <string>

using json = nlohmann::json;

static bool g_performanceDebug = false;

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

bool& Config::PerformanceDebug() {
    return g_performanceDebug;
}

bool Config::SaveClient() {
    try {
        json root;
        root["version"] = 2;
        root["performanceDebug"] = g_performanceDebug;
        root["guiPlacement"] = GetMeshMenu().SavePlacement();
        root["keybinds"] = json::array();
        root["friends"] = FriendsManager::Friends();
        root["teams"]["matchScoreboard"] = TeamsManager::MatchScoreboard();
        root["teams"]["matchNameColor"] = TeamsManager::MatchNameColor();
        root["teams"]["treatFriendsAsTeam"] = TeamsManager::TreatFriendsAsTeam();
        root["teams"]["manualColors"] = json::array();
        for (char code : TeamsManager::ManualColors()) {
            std::string s(1, code);
            root["teams"]["manualColors"].push_back(s);
        }

        for (auto& module : ModuleManager::GetModules()) {
            root["keybinds"].push_back({
                {"name", module->GetName()},
                {"keybind", module->GetKeybind()}
            });
            if (module->GetName() == "GUI")
                root["guiSettings"] = module->SaveSettings();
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
        g_performanceDebug = root.value("performanceDebug", g_performanceDebug);
        if (root.contains("guiPlacement"))
            GetMeshMenu().LoadPlacement(root["guiPlacement"]);
        if (root.contains("friends") && root["friends"].is_array()) {
            std::vector<std::string> values;
            for (const auto& item : root["friends"])
                if (item.is_string()) values.push_back(item.get<std::string>());
            FriendsManager::SetFriends(values);
        }
        if (root.contains("teams") && root["teams"].is_object()) {
            auto& teams = root["teams"];
            TeamsManager::MatchScoreboard() = teams.value("matchScoreboard", TeamsManager::MatchScoreboard());
            TeamsManager::MatchNameColor() = teams.value("matchNameColor", TeamsManager::MatchNameColor());
            TeamsManager::TreatFriendsAsTeam() = teams.value("treatFriendsAsTeam", TeamsManager::TreatFriendsAsTeam());
            TeamsManager::ManualColors().clear();
            if (teams.contains("manualColors") && teams["manualColors"].is_array()) {
                for (const auto& item : teams["manualColors"]) {
                    if (!item.is_string()) continue;
                    std::string value = item.get<std::string>();
                    if (!value.empty()) TeamsManager::SetManualColor(value[0], true);
                }
            }
        }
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

        if (root.contains("guiSettings") && root["guiSettings"].is_object()) {
            for (auto& module : modules) {
                if (module->GetName() == "GUI") {
                    module->LoadSettings(root["guiSettings"]);
                    break;
                }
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

bool Config::DeleteModuleConfig(const std::string& name) {
    std::string path = PathForModuleConfig(name);
    DWORD attrs = GetFileAttributesA(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY))
        return false;
    if (!DeleteFileA(path.c_str())) {
        Logger::Error(("Config: delete failed: " + SanitizeName(name)).c_str());
        return false;
    }
    Logger::Info(("Config deleted: " + SanitizeName(name)).c_str());
    return true;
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
