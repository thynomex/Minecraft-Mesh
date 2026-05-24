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
    float m_edgeOffset = 0.24f;
    int m_unsneakDelayTicks = 2;
    int m_selectBlocksMode = 0;       // 0 no, 1 on depletion, 2 always
    bool m_randomize = false;
    bool m_sneakOnJump = true;
    bool m_avoidDoubleSneak = true;
    bool m_conditionSneakKey = false;
    bool m_conditionHoldingBlocks = true;
    bool m_conditionLookingDown = true;
    bool m_conditionNotMovingForward = false;
    
private:
    struct PlayerState {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        double motionX = 0.0;
        double motionY = 0.0;
        double motionZ = 0.0;
        float yaw = 0.0f;
        float pitch = 0.0f;
        float width = 0.6f;
        float moveForward = 0.0f;
        float moveStrafing = 0.0f;
        bool onGround = false;
    };

    HWND m_mcHwnd = nullptr;
    bool m_holdingShift = false;
    int m_releaseCounter = 0;
    int m_activationCounter = 0;
    int m_placeDelayCounter = 0;
    bool m_lastRightClick = false;
    bool m_wasHoldingBlocks = false;
    int m_lastBlockSlot = -1;
    int m_lastStackSize = 0;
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
    bool IsHoldingJump();
    bool IsHoldingBlocks(int* slot = nullptr, int* stackSize = nullptr);
    bool IsMovingForward();
    bool IsDiagonalMovement();
    bool SelectBlockSlot(bool force);
    float GetEffectiveEdgeOffset();
    int GetEffectiveUnsneakDelay();
};
