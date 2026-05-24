#pragma once
#include "../../../modulebase.h"
#include <Windows.h>
#include <jni.h>
#include <random>

class BridgeAssist : public ModuleBase {
public:
    BridgeAssist() : ModuleBase("BridgeAssist", "Auto-sneak at block edges for bridging", ModuleCategory::MOVEMENT, 0) {}
    
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // Settings
    float m_pitchThreshold = 45.0f;   // How far down to look (degrees)
    bool m_onlyWhileHoldingRMB = false; // Optional block-place gating
    int m_activationDelayTicks = 0;   // Ticks before pressing sneak
    int m_releaseDelayTicks = 0;      // Ticks to wait before releasing sneak
    float m_edgeOffset = 0.035f;
    bool m_randomizeOffset = false;
    int m_placeReleaseTicks = 3;
    
private:
    struct PlayerState {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        double motionY = 0.0;
        float yaw = 0.0f;
        float pitch = 0.0f;
        bool onGround = false;
    };

    HWND m_mcHwnd = nullptr;
    bool m_holdingShift = false;
    int m_releaseCounter = 0;
    int m_activationCounter = 0;
    int m_placeReleaseCounter = 0;
    bool m_lastRightClick = false;
    std::mt19937 m_rng;
    
    void SendKeyDown(int vk);
    void SendKeyUp(int vk);
    void PressSneak();
    void ReleaseSneak();
    bool IsMinecraftFocused();
    bool ReadPlayerState(PlayerState& state);
    bool IsAtEdge(const PlayerState& state);
    bool IsAirBlockAt(JNIEnv* env, jobject world, int x, int y, int z);
    bool IsHoldingRightClick();
    bool IsManualSneakDown();
    float GetEffectiveEdgeOffset();
};
