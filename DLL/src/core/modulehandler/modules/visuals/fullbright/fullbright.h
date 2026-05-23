#pragma once
#include "../../../modulebase.h"
#include <string>

class FullBright : public ModuleBase {
public:
    FullBright() : ModuleBase("FullBright", "Removes darkness", ModuleCategory::RENDER, 0) {}
    
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // Settings
    float m_gammaValue = 1000.0f;
    
private:
    float m_originalGamma = 1.0f;
};
