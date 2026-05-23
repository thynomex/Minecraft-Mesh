#pragma once
#include <string>

enum class ModuleCategory {
    COMBAT,
    MOVEMENT,
    RENDER,
    UTILITY,
    CONFIG
};

struct ModuleData {
    std::string name;
    std::string description;
    ModuleCategory category;
    int keybind;
    bool enabled;
};
