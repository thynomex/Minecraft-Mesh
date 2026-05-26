#pragma once

#include "../../../modulebase.h"
#include <Windows.h>
#include <jni.h>
#include <random>

class BridgeAssist : public ModuleBase {
public:
    BridgeAssist() : ModuleBase("BridgeAssist", "Eagle sneak assist at real block edges", ModuleCategory::MOVEMENT, 0) {}

    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    float m_pitchThreshold = 45.0f;
    float m_edgeDistance = 0.035f;
    int m_postPlaceSneakTicks = 0;
    bool m_randomize = false;
    bool m_onlyOnGround = true;
    bool m_conditionHoldingBlocks = true;
    bool m_conditionLookingDown = true;
    bool m_releaseAfterPlace = true;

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
    bool m_wasHoldingBlocks = false;
    int m_lastBlockSlot = -1;
    int m_lastStackSize = 0;
    int m_postPlaceCounter = 0;
    std::mt19937 m_rng;

    void SendKeyDown(int vk);
    void SendKeyUp(int vk);
    void PressSneak();
    void ReleaseSneak();
    bool IsMinecraftFocused();
    bool ReadPlayerState(PlayerState& state);
    bool IsCloseToEdge(const PlayerState& state);
    bool HasFootprintSupport(JNIEnv* env, jobject world, const PlayerState& state, double x, double z);
    bool IsAirBlockAt(JNIEnv* env, jobject world, int x, int y, int z);
    bool IsManualSneakDown();
    bool IsHoldingBlocks(int* slot = nullptr, int* stackSize = nullptr);
    bool GetMoveDirection(const PlayerState& state, double& x, double& z) const;
    float GetEffectiveEdgeDistance();
};
