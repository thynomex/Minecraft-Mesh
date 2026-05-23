#pragma once
#include <string>

class FolderUtils {
public:
    static void EnsureAppDataFolder();
    static std::string GetDLLPath();
};
