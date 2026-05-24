#pragma once
#include "../../../modulebase.h"

class ChestESP : public ModuleBase {
public:
    ChestESP() : ModuleBase("ChestESP", "Chest and storage highlights", ModuleCategory::RENDER, 0) {}
    void OnWorldRender() override;
    void OnRender() override;
    void OnWorldRender(const RenderFrameContext& context) override;
    void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) override;
    void OnRender(const RenderFrameContext& context) override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    float m_range = 64.0f;
    bool m_show2DBox = true;
    bool m_show3DBox = true;
    bool m_cornerMode = true;
    bool m_showLabel = true;
    bool m_filled = true;
    bool m_chests = true;
    bool m_enderChests = true;
    float m_thickness = 1.5f;
    int m_color[4] = { 255, 230, 30, 75 };
};
