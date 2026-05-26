#include "folder.h"
#include <Windows.h>
#include <algorithm>

std::string FolderUtils::GetInjectorDir() {
    char exePath[MAX_PATH];
    if (GetModuleFileNameA(nullptr, exePath, MAX_PATH) > 0) {
        std::string exeDir(exePath);
        size_t slash = exeDir.find_last_of("\\/");
        if (slash != std::string::npos)
            return exeDir.substr(0, slash);
    }
    return "";
}

std::string FolderUtils::GetDLLPath() {
    std::string dir = GetInjectorDir();
    if (!dir.empty())
        return dir + "\\Mesh.dll";

    return "Mesh.dll";
}

std::vector<DllFileInfo> FolderUtils::ListDllFiles() {
    std::vector<DllFileInfo> dlls;
    std::string dir = GetInjectorDir();
    if (dir.empty())
        return dlls;

    WIN32_FIND_DATAA data = {};
    std::string query = dir + "\\*.dll";
    HANDLE finder = FindFirstFileA(query.c_str(), &data);
    if (finder == INVALID_HANDLE_VALUE)
        return dlls;

    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;

        DllFileInfo info;
        info.name = data.cFileName;
        info.path = dir + "\\" + info.name;
        info.sizeBytes =
            ((unsigned long long)data.nFileSizeHigh << 32) |
            (unsigned long long)data.nFileSizeLow;
        dlls.push_back(info);
    } while (FindNextFileA(finder, &data));

    FindClose(finder);

    std::sort(dlls.begin(), dlls.end(), [](const DllFileInfo& a, const DllFileInfo& b) {
        return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    return dlls;
}
