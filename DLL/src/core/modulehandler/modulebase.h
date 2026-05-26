#pragma once
#include "data.h"
#include "json.hpp"
#include <string>

struct RenderFrameContext;
struct RenderSnapshotOptions;
struct PlayerRenderCacheOptions;
class WorldRenderBatch;

class ModuleBase {
public:
    ModuleBase(const std::string& name, const std::string& desc, ModuleCategory cat, int key = 0)
        : m_data{name, desc, cat, key, false} {}
    
    virtual ~ModuleBase() = default;
    
    virtual void OnEnable() {}
    virtual void OnDisable() {}
    virtual void OnUpdate() {}
    virtual void OnRender() {}
    virtual void OnWorldRender() {}
    virtual void OnRender(const RenderFrameContext&) { OnRender(); }
    virtual void OnWorldRender(const RenderFrameContext&) { OnWorldRender(); }
    virtual void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch&) { OnWorldRender(context); }
    virtual void ContributeSnapshotOptions(RenderSnapshotOptions&) const {}
    virtual void ContributePlayerRenderCacheOptions(PlayerRenderCacheOptions&) const {}
    
    // Override this to draw module-specific settings in the right panel
    virtual void DrawSettings() {}
    virtual nlohmann::json SaveSettings() const { return nlohmann::json::object(); }
    virtual void LoadSettings(const nlohmann::json&) {}
    
    // Returns true if this module has configurable settings
    virtual bool HasSettings() const { return false; }
    virtual bool IsToggleable() const { return true; }
    
    void Toggle() {
        if (!IsToggleable()) return;
        m_data.enabled = !m_data.enabled;
        if (m_data.enabled) OnEnable();
        else OnDisable();
    }
    
    void SetEnabled(bool enabled) {
        if (!IsToggleable()) {
            m_data.enabled = false;
            return;
        }
        if (m_data.enabled != enabled) {
            m_data.enabled = enabled;
            if (enabled) OnEnable();
            else OnDisable();
        }
    }
    
    bool IsEnabled() const { return m_data.enabled; }
    const std::string& GetName() const { return m_data.name; }
    const std::string& GetDescription() const { return m_data.description; }
    ModuleCategory GetCategory() const { return m_data.category; }
    int GetKeybind() const { return m_data.keybind; }
    void SetKeybind(int key) { m_data.keybind = key; }
    
protected:
    ModuleData m_data;
};
