#pragma once
#include "../../../modulebase.h"

class ItemESP : public ModuleBase {
public:
    ItemESP() : ModuleBase("ItemESP", "Highlights dropped items", ModuleCategory::RENDER, 0) {}
    void OnWorldRender() override;
    void OnRender() override;
    void OnWorldRender(const RenderFrameContext& context) override;
    void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) override;
    void OnRender(const RenderFrameContext& context) override;
    void ContributeSnapshotOptions(RenderSnapshotOptions& options) const override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    float m_range = 64.0f;
    bool m_plateMode = true;
    bool m_show2DBox = false;
    bool m_show3DBox = false;
    bool m_cornerMode = true;
    bool m_showLabel = true;
    bool m_showCount = true;
    bool m_highlightAll = true;
    float m_thickness = 1.4f;
    int m_color[4] = { 75, 230, 145, 115 };
};
