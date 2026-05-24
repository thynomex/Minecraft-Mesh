#pragma once
#include "../../../modulebase.h"
#include <string>

class Sprint : public ModuleBase {
public:
    Sprint() : ModuleBase("Sprint", "Auto-sprint", ModuleCategory::MOVEMENT, 0) {}
    
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // Settings
    bool m_omniSprint = false;
    bool m_allowSideways = true;
    bool m_allowBackwards = false;
    bool m_allowWhileUsingItem = false;
    bool m_allowInInventory = false;
};
