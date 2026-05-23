#pragma once
#include "../../../modulebase.h"
#include <string>

class Velocity : public ModuleBase {
public:
    Velocity() : ModuleBase("Velocity", "Reduce knockback", ModuleCategory::COMBAT, 0) {}
    
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // Settings (percentage of knockback to keep, 0 = no knockback)
    float m_horizontalPercent = 0.0f;
    float m_verticalPercent = 0.0f;
};
