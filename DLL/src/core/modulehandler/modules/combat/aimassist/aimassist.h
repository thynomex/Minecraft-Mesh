#pragma once
#include "../../../modulebase.h"
#include <jni.h>
#include <chrono>
#include <random>
#include <string>

struct RenderFrameContext;
class WorldRenderBatch;

class AimAssist : public ModuleBase {
public:
    AimAssist() : ModuleBase("AimAssist", "Assists visible aim toward targets", ModuleCategory::COMBAT, 0) {}
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void OnRender(const RenderFrameContext& context) override;
    void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    int m_mode = 0; // legacy load only
    int m_targetMode = 0; // 0 crosshair, 1 nearest, 2 low health, 3 marked first
    int m_aimPointMode = 0; // 0 best visible, 1 head, 2 chest, 3 randomized multipoint
    float m_hSpeed = 3.5f;
    float m_vSpeed = 1.2f;
    float m_range = 4.5f;
    float m_fov = 90.0f;
    float m_smoothness = 0.65f;
    float m_randomization = 0.15f;
    bool m_mousePressed = true;
    bool m_weaponOnly = true;
    bool m_ignoreTeams = true;
    bool m_ignoreFriends = true;
    bool m_ignoreInvisible = true;
    bool m_visibleOnly = true;
    bool m_allowObstructed = false;
    bool m_aimline = true;
    bool m_aimlineMarker = true;
    int m_lineR = 80;
    int m_lineG = 220;
    int m_lineB = 150;
    int m_lineA = 190;

private:
    struct AimPoint {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        const char* label = "";
        bool visible = false;
        float yawDelta = 0.0f;
        float pitchDelta = 0.0f;
        float angle = 9999.0f;
    };

    std::mt19937 m_rng;
    bool m_hasAimPoint = false;
    double m_aimX = 0.0;
    double m_aimY = 0.0;
    double m_aimZ = 0.0;
    std::string m_targetName;
    int m_targetEntityId = 0;
    int m_randomPointIndex = 0;
    bool m_hasStableAimPoint = false;
    double m_stableAimX = 0.0;
    double m_stableAimY = 0.0;
    double m_stableAimZ = 0.0;
    std::chrono::steady_clock::time_point m_lastRandomPointSwap;
    std::chrono::steady_clock::time_point m_lastAimPointUpdate;

    bool SelectAimPoint(jobject world, jobject localPlayer, AimPoint& out);
    bool IsPointVisible(jobject world, double sx, double sy, double sz, AimPoint& point);
    void FillAngles(double sx, double sy, double sz, float localYaw, float localPitch, AimPoint& point) const;
    void ApplyAim(jobject localPlayer, const AimPoint& point);
};
