#pragma once
#include "../../../modulebase.h"

class HitSelect : public ModuleBase {
public:
    HitSelect() : ModuleBase("HitSelect", "Trade timing helper", ModuleCategory::COMBAT, 0) {}
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    int m_mode = 0;
    int m_pauseMs = 120;
    bool m_waitFirstHit = true;
    bool m_fakeSwing = false;
    int m_cancelRate = 35;

    static bool ShouldCancelClick();
};
