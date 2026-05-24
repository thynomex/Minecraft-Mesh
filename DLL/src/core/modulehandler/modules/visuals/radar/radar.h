#pragma once
#include "../../../modulebase.h"

class Radar : public ModuleBase {
public:
    Radar() : ModuleBase("Radar", "Shows nearby players", ModuleCategory::RENDER, 0) {}

    void OnRender() override;
    void OnRender(const RenderFrameContext& context) override;
    void ContributeSnapshotOptions(RenderSnapshotOptions& options) const override;
    void ContributePlayerRenderCacheOptions(PlayerRenderCacheOptions& options) const override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    float m_x = 18.0f;
    float m_y = 58.0f;
    float m_size = 132.0f;
    float m_range = 48.0f;
    bool m_rotate = true;
    bool m_showNames = false;
    bool m_dragging = false;
    bool m_resizing = false;
    float m_dragOffsetX = 0.0f;
    float m_dragOffsetY = 0.0f;
    float m_resizeStartMouseX = 0.0f;
    float m_resizeStartMouseY = 0.0f;
    float m_resizeStartSize = 132.0f;
};
