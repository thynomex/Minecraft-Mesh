#pragma once
#include <string>
#include <vector>

struct DllFileInfo {
    std::string name;
    std::string path;
    unsigned long long sizeBytes;
};

class FolderUtils {
public:
    static std::string GetInjectorDir();
    static std::string GetDLLPath();
    static std::vector<DllFileInfo> ListDllFiles();
};
