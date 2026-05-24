#include "modulehandler.h"
#include "../utilities/keys.h"
#include "../utilities/config.h"
#include "../rendering/menu/menu.h"
#include "../rendering/render_context.h"
#include "../rendering/render_performance.h"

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
    bool menuVisible = GetMeshMenu().IsVisible();
    for (auto& module : s_modules) {
        // Check keybind
        if (!menuVisible && module->GetKeybind() != 0 && Keys::IsKeyJustPressed(module->GetKeybind())) {
            module->Toggle();
        }
        
        // Update enabled modules
        if (!menuVisible && module->IsEnabled()) {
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

void ModuleManager::RenderWorld(const RenderFrameContext& context) {
    for (auto& module : s_modules) {
        if (module->IsEnabled()) {
            double startMs = RenderPerformance::NowMs();
            module->OnWorldRender(context);
            RenderPerformance::AddModuleRender(module->GetName().c_str(), RenderPerformance::NowMs() - startMs, true);
        }
    }
}

void ModuleManager::RegisterModule(std::shared_ptr<ModuleBase> module) {
    s_modules.push_back(module);
}

std::vector<std::shared_ptr<ModuleBase>>& ModuleManager::GetModules() {
    return s_modules;
}
