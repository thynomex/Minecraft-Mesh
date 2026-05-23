#pragma once
#include "../../../modulebase.h"

class Nametags : public ModuleBase {
public:
    Nametags() : ModuleBase("Nametags", "Shows player name labels", ModuleCategory::RENDER, 0) {}

    void OnRender() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    bool m_showHealth = true;
    bool m_showDistance = false;
    bool m_background = true;
    float m_scale = 1.0f;
    float m_yOffset = 0.45f;
    float m_maxDistance = 96.0f;
};
