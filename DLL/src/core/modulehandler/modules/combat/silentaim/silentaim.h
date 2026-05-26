#pragma once

#include "../../../modulebase.h"
#include <chrono>
#include <jni.h>
#include <random>
#include <string>

struct RenderFrameContext;

class SilentAim : public ModuleBase {
public:
    SilentAim() : ModuleBase("SilentAim", "Aims server-side without moving your camera", ModuleCategory::COMBAT, 0) {}

    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void OnRender(const RenderFrameContext& context) override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    struct AimPoint {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        bool visible = false;
        float yaw = 0.0f;
        float pitch = 0.0f;
        float yawDelta = 0.0f;
        float pitchDelta = 0.0f;
        float angle = 9999.0f;
    };

    int m_targetMode = 0;
    int m_aimPointMode = 0;
    float m_range = 4.5f;
    float m_fov = 90.0f;
    float m_smoothness = 0.0f;
    float m_randomization = 0.0f;
    bool m_mousePressed = true;
    bool m_weaponOnly = true;
    bool m_ignoreTeams = true;
    bool m_ignoreFriends = true;
    bool m_ignoreInvisible = true;
    bool m_visibleOnly = true;
    bool m_allowObstructed = false;
    bool m_moveFix = true;
    bool m_visualHead = false;
    bool m_indicator = true;
    bool m_indicatorMarker = true;
    int m_lineR = 155;
    int m_lineG = 231;
    int m_lineB = 183;
    int m_lineA = 210;

    std::mt19937 m_rng;
    bool m_hasAimPoint = false;
    bool m_hasStableAimPoint = false;
    double m_aimX = 0.0;
    double m_aimY = 0.0;
    double m_aimZ = 0.0;
    double m_stableAimX = 0.0;
    double m_stableAimY = 0.0;
    double m_stableAimZ = 0.0;
    int m_targetEntityId = 0;
    std::string m_targetName;
    int m_randomPointIndex = 0;
    std::chrono::steady_clock::time_point m_lastRandomPointSwap;
    std::chrono::steady_clock::time_point m_lastAimPointUpdate;

    bool SelectAimPoint(jobject world, jobject localPlayer, AimPoint& out);
    bool IsPointVisible(jobject world, double sx, double sy, double sz, AimPoint& point);
    void FillAngles(double sx, double sy, double sz, float localYaw, float localPitch, AimPoint& point) const;
};
