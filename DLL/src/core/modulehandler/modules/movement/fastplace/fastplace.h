#pragma once
#include "../../../modulebase.h"

class FastPlace : public ModuleBase {
public:
    FastPlace() : ModuleBase("FastPlace", "Controls block placement speed", ModuleCategory::MOVEMENT, 0) {}
    
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // 1 = modest, 4 = instant
    int m_speed = 4;
    int m_maxCps = 20;
    int m_activateDelayMs = 0;
    bool m_onlyWhileHolding = true;

private:
    bool m_wasHolding = false;
    unsigned long m_holdStartTick = 0;
};
