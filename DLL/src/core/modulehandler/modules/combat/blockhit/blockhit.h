#pragma once

#include "../../../modulebase.h"
#include <chrono>
#include <random>

class BlockHit : public ModuleBase {
public:
    BlockHit() : ModuleBase("BlockHit", "Briefly blocks after attacks", ModuleCategory::COMBAT, 0) {}

    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    static void NotifyAttack(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

private:
    int m_mode = 1; // 0 Manual, 1 Auto, 2 Predict
    int m_chance = 100;
    bool m_requireMouseDown = false;
    bool m_weaponsOnly = true;
    bool m_ignoreFriends = true;
    bool m_ignoreTeams = true;
    bool m_ignoreInvisible = true;
    int m_delayMs = 0;
    int m_holdMs = 55;
    int m_cooldownMs = 120;
    float m_predictRange = 4.2f;
    float m_predictFov = 90.0f;

    std::mt19937 m_rng;
    bool m_leftWasDown = false;
    bool m_blockActive = false;
    bool m_releaseWhenDone = false;
    bool m_pendingStart = false;
    std::chrono::steady_clock::time_point m_pendingStartTime;
    std::chrono::steady_clock::time_point m_releaseTime;
    std::chrono::steady_clock::time_point m_lastBlockTime;
    std::chrono::steady_clock::time_point m_lastPredictCheck;

    void TryTrigger(std::chrono::steady_clock::time_point now, bool fromAutoClicker);
    void BeginBlock(std::chrono::steady_clock::time_point now);
    void EndBlock();
    void ProcessTimers(std::chrono::steady_clock::time_point now);
    bool ShouldPredict(std::chrono::steady_clock::time_point now);
    bool ChancePassed();
    bool IsHoldingWeapon();
    bool IsRightMouseDown() const;
    void SendRightMouseDown();
    void SendRightMouseUp();
};
