#pragma once
#include "../../../modulebase.h"

class AutoTool : public ModuleBase {
public:
    AutoTool() : ModuleBase("AutoTool", "Switches to a useful hotbar tool", ModuleCategory::UTILITY, 0) {}
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    int m_delayMs = 80;
    bool m_switchBack = true;
    bool m_allowSword = true;
    bool m_allowTool = true;
    bool m_onlySneaking = false;
private:
    int m_previousSlot = -1;
    unsigned long m_holdStart = 0;
    bool m_wasHolding = false;
};
