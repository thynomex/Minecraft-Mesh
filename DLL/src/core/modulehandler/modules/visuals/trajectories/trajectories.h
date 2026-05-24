#pragma once
#include "../../../modulebase.h"

class Trajectories : public ModuleBase {
public:
    Trajectories() : ModuleBase("Trajectories", "Predicts bow and pearl paths", ModuleCategory::RENDER, 0) {}

    void OnWorldRender() override;
    void OnWorldRender(const RenderFrameContext& context) override;
    void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) override;
    void ContributeSnapshotOptions(RenderSnapshotOptions& options) const override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    bool m_bow = true;
    bool m_pearl = true;
    bool m_fireballHistory = true;
    bool m_throwables = true;
    bool m_fishingRods = true;
    bool m_projectileHistory = true;
    bool m_landingMarker = true;
    bool m_collision = true;
    int m_ticks = 80;
    int m_historyMs = 1800;
    float m_bowPower = 1.0f;
    float m_previewDistance = 9.0f;
    float m_thickness = 1.8f;
    int m_color[4] = {155, 231, 183, 230};
};
