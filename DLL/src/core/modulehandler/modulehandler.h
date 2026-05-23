#pragma once
#include "modulebase.h"
#include <vector>
#include <memory>

class ModuleManager {
public:
    static void Init();
    static void Shutdown();
    static void Update();
    static void RenderWorld();
    
    static void RegisterModule(std::shared_ptr<ModuleBase> module);
    static std::vector<std::shared_ptr<ModuleBase>>& GetModules();
    
private:
    static std::vector<std::shared_ptr<ModuleBase>> s_modules;
};
