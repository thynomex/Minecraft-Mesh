#pragma once
#include "../../../modulebase.h"
#include <chrono>
#include <jni.h>
#include <random>

class SprintReset : public ModuleBase {
public:
    SprintReset() : ModuleBase("SprintReset", "WTap and sneak reset assist", ModuleCategory::COMBAT, 0) {}
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    static void NotifyAttack(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now(), bool confirmedEntityHit = false);
    static void ApplyMovementInput(JNIEnv* env, jobject input);

    int m_mode = 0;
    int m_delayMinTicks = 0;
    int m_delayMaxTicks = 1;
    int m_durationMinTicks = 1;
    int m_durationMaxTicks = 1;
    int m_cooldownTicks = 3;
    int m_chance = 100;
    bool m_mousePressed = true;
    bool m_weaponOnly = true;
    bool m_requireTarget = true;
    bool m_onlyOnGround = false;
    bool m_requireSprinting = true;
    bool m_onlyOnMove = true;
    bool m_onlyForward = true;
private:
    enum class Stage {
        Idle,
        Waiting,
        Blocking
    };

    bool m_lastClick = false;
    bool m_lastAttackConfirmed = false;
    unsigned long long m_seenAttackSerial = 0;
    unsigned long long m_seenConfirmedSerial = 0;
    Stage m_stage = Stage::Idle;
    int m_stageTicks = 0;
    int m_cooldownLeft = 0;
    std::mt19937 m_rng;

    void StartSequence();
    bool ShouldStart() const;
    bool ConsumeAttackRequest();
    int RandInt(int minValue, int maxValue);
};
