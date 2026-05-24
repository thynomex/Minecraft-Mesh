#pragma once
#include "../../../modulebase.h"

class ESP : public ModuleBase {
public:
    ESP() : ModuleBase("ESP", "Highlights entities", ModuleCategory::RENDER, 0) {}
    
    void OnRender() override;
    void OnWorldRender() override;
    void OnRender(const RenderFrameContext& context) override;
    void OnWorldRender(const RenderFrameContext& context) override;
    void ContributeSnapshotOptions(RenderSnapshotOptions& options) const override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // Settings
    bool m_showBoxes = false;
    bool m_show3DBoxes = true;
    bool m_cornerMode = true;
    bool m_showHealth = true;
    bool m_dottedHealth = false;
    bool m_showSkeleton = true;
    float m_maxDistance = 96.0f;
    float m_boxThickness = 1.5f;
    float m_skeletonThickness = 1.7f;
    int m_colorR = 0, m_colorG = 200, m_colorB = 255;
    
private:
    void DrawBoxESP(double x, double y, double z, float width, float height);
    void Draw3DBoxESP(double x, double y, double z, float width, float height);
    void DrawHealthBar(double x, double y, double z, float width, float height, float health, float maxHealth);
    void DrawSkeletonESP(double x, double y, double z, float width, float height, float yaw);
};
