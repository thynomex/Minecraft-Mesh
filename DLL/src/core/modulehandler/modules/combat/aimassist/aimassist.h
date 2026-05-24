#pragma once
#include "../../../modulebase.h"

class AimAssist : public ModuleBase {
public:
    AimAssist() : ModuleBase("AimAssist", "Assists visible aim toward targets", ModuleCategory::COMBAT, 0) {}
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    int m_mode = 0;
    float m_hSpeed = 3.5f;
    float m_vSpeed = 1.2f;
    float m_range = 4.5f;
    float m_fov = 90.0f;
    bool m_mousePressed = true;
    bool m_weaponOnly = true;
    bool m_ignoreTeams = true;
    bool m_ignoreFriends = true;
};
