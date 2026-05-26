#include "modulehandler.h"
#include "../utilities/keys.h"
#include "../utilities/config.h"
#include "../rendering/menu/menu.h"
#include "../rendering/render_context.h"
#include "../rendering/render_performance.h"
#include "../rendering/world_render_batch.h"
#include "../managers/render_entity_snapshot_manager.h"
#include "../managers/player_render_cache_manager.h"
#include "../managers/silent_attack_manager.h"
#include "../managers/silent_rotation_manager.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../utilities/crash_diagnostics.h"
#include "../utilities/logger.h"
#include <exception>
#include <string>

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
    CrashDiagnostics::ScopedPhase phase("modules:update");
    bool menuVisible = GetMeshMenu().IsVisible();
    bool minecraftScreenOpen = Minecraft::HasCurrentScreen();
    if (menuVisible || minecraftScreenOpen) {
        SilentRotationManager::Disable();
        SilentAttackManager::ClearTarget();
    }
    for (auto& module : s_modules) {
        // Check keybind
        if (module->IsToggleable() && !menuVisible && !minecraftScreenOpen && module->GetKeybind() != 0 && Keys::IsKeyJustPressed(module->GetKeybind())) {
            module->Toggle();
        }
        
        // Update enabled modules
        if (!menuVisible && !minecraftScreenOpen && module->IsEnabled()) {
            CrashDiagnostics::ScopedModule moduleScope(module->GetName().c_str());
            try {
                module->OnUpdate();
            } catch (const std::exception& ex) {
                Logger::Error((std::string("Module update exception in ") + module->GetName() + ": " + ex.what()).c_str());
                module->SetEnabled(false);
            } catch (...) {
                Logger::Error((std::string("Unknown module update exception in ") + module->GetName()).c_str());
                module->SetEnabled(false);
            }
        }
    }
    if (!menuVisible && !minecraftScreenOpen) {
        SilentRotationManager::ApplyVisualHead();
        SilentAttackManager::Pump();
    }
}

void ModuleManager::RenderWorld() {
    CrashDiagnostics::ScopedPhase phase("modules:world-render-legacy");
    for (auto& module : s_modules) {
        if (module->IsEnabled()) {
            CrashDiagnostics::ScopedModule moduleScope(module->GetName().c_str());
            try {
                module->OnWorldRender();
            } catch (const std::exception& ex) {
                Logger::Error((std::string("Module legacy world render exception in ") + module->GetName() + ": " + ex.what()).c_str());
                module->SetEnabled(false);
            } catch (...) {
                Logger::Error((std::string("Unknown module legacy world render exception in ") + module->GetName()).c_str());
                module->SetEnabled(false);
            }
        }
    }
}

void ModuleManager::RenderWorld(const RenderFrameContext& context) {
    CrashDiagnostics::ScopedPhase phase("modules:world-render");
    RenderEntitySnapshotManager::Build(context);

    PlayerRenderCacheOptions playerOptions{};
    for (auto& module : s_modules) {
        if (module->IsEnabled())
            module->ContributePlayerRenderCacheOptions(playerOptions);
    }
    if (playerOptions.needProjectedBox || playerOptions.needNametagAnchor ||
        playerOptions.needPointerAngles || playerOptions.needRadarCoords || playerOptions.needHealth) {
        PlayerRenderCacheManager::Build(context, playerOptions);
    }

    WorldRenderBatch batch;
    if (context.valid)
        batch.Begin(context.model, context.projection);

    for (auto& module : s_modules) {
        if (module->IsEnabled()) {
            CrashDiagnostics::ScopedModule moduleScope(module->GetName().c_str());
            bool perfDebug = Config::PerformanceDebug();
            double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;
            try {
                module->OnWorldRender(context, batch);
            } catch (const std::exception& ex) {
                Logger::Error((std::string("Module world render exception in ") + module->GetName() + ": " + ex.what()).c_str());
                module->SetEnabled(false);
            } catch (...) {
                Logger::Error((std::string("Unknown module world render exception in ") + module->GetName()).c_str());
                module->SetEnabled(false);
            }
            if (perfDebug)
                RenderPerformance::AddModuleRender(module->GetName().c_str(), RenderPerformance::NowMs() - startMs, true);
        }
    }
    if (context.valid)
        batch.Flush();
}

void ModuleManager::RegisterModule(std::shared_ptr<ModuleBase> module) {
    s_modules.push_back(module);
}

std::vector<std::shared_ptr<ModuleBase>>& ModuleManager::GetModules() {
    return s_modules;
}
