#pragma once
#include "../../../modulebase.h"

class Indicators : public ModuleBase {
public:
    Indicators() : ModuleBase("Indicators", "Warns about incoming projectiles", ModuleCategory::RENDER, 0) {}

    void OnRender() override;
    void OnRender(const RenderFrameContext& context) override;
    void ContributeSnapshotOptions(RenderSnapshotOptions& options) const override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    float m_range = 80.0f;
    float m_radius = 112.0f;
    float m_size = 14.0f;
    bool m_onlyIncoming = true;
    bool m_fireballs = true;
    bool m_pearls = true;
    bool m_arrows = false;
    bool m_throwables = true;
    bool m_fishingRods = true;
    bool m_labels = true;
    int m_color[4] = {255, 92, 92, 235};
};
