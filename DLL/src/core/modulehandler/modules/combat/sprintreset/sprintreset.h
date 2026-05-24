#pragma once
#include "../../../modulebase.h"
#include <Windows.h>

class SprintReset : public ModuleBase {
public:
    SprintReset() : ModuleBase("SprintReset", "WTap and sneak reset assist", ModuleCategory::COMBAT, 0) {}
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    int m_mode = 0;
    int m_delayMs = 60;
    int m_durationMs = 55;
    bool m_mousePressed = true;
    bool m_weaponOnly = true;
private:
    bool m_lastClick = false;
    unsigned long m_actionUntil = 0;
    void Key(int vk, bool down);
};
