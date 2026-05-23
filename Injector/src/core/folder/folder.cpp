#include "folder.h"
#include <Windows.h>
#include <ShlObj.h>

void FolderUtils::EnsureAppDataFolder() {
    char appdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) {
        std::string meshDir = std::string(appdata) + "\\MeshClient";
        CreateDirectoryA(meshDir.c_str(), nullptr);
    }
}

std::string FolderUtils::GetDLLPath() {
    char appdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) {
        return std::string(appdata) + "\\MeshClient\\Mesh.dll";
    }
    return "Mesh.dll";
}
