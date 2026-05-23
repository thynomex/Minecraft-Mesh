#include "modulehandler.h"
#include "../utilities/keys.h"
#include "../utilities/config.h"

std::vector<std::shared_ptr<ModuleBase>> ModuleManager::s_modules;

// Forward declaration - defined in register_modules.cpp
extern void RegisterModules();

void ModuleManager::Init() {
    // Register all modules
    RegisterModules();
    Config::LoadClient();
}

void ModuleManager::Shutdown() {
    for (auto& module : s_modules) {
        if (module->IsEnabled()) {
            module->SetEnabled(false);
        }
    }
    s_modules.clear();
}

void ModuleManager::Update() {
    for (auto& module : s_modules) {
        // Check keybind
        if (module->GetKeybind() != 0 && Keys::IsKeyJustPressed(module->GetKeybind())) {
            module->Toggle();
        }
        
        // Update enabled modules
        if (module->IsEnabled()) {
            module->OnUpdate();
        }
    }
}

void ModuleManager::RenderWorld() {
    for (auto& module : s_modules) {
        if (module->IsEnabled()) {
            module->OnWorldRender();
        }
    }
}

void ModuleManager::RegisterModule(std::shared_ptr<ModuleBase> module) {
    s_modules.push_back(module);
}

std::vector<std::shared_ptr<ModuleBase>>& ModuleManager::GetModules() {
    return s_modules;
}
