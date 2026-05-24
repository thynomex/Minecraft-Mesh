#pragma once
#include "../../../modulebase.h"

class Pointers : public ModuleBase {
public:
    Pointers() : ModuleBase("Pointers", "Draws arrows to players outside view", ModuleCategory::RENDER, 0) {}

    void OnRender() override;
    void OnRender(const RenderFrameContext& context) override;
    void ContributeSnapshotOptions(RenderSnapshotOptions& options) const override;
    void ContributePlayerRenderCacheOptions(PlayerRenderCacheOptions& options) const override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    float m_range = 96.0f;
    float m_fov = 90.0f;
    float m_radius = 72.0f;
    float m_size = 12.0f;
    bool m_onlyOutOfFov = true;
    bool m_showDistance = true;
    bool m_ignoreFriends = false;
    bool m_ignoreTeams = false;
    int m_color[4] = {155, 231, 183, 230};
    int m_friendColor[4] = {95, 170, 255, 230};
};
