#pragma once
#include "../../../modulebase.h"
#include <string>

class Velocity : public ModuleBase {
public:
    Velocity() : ModuleBase("Velocity", "Reduce knockback", ModuleCategory::COMBAT, 0) {}
    
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    enum class Mode {
        DELAYED = 0,
        JUMP_RESET = 1
    };
    
    // Settings
    Mode m_mode = Mode::DELAYED;
    int m_transactionDelayMs = 120;
    
    // Jump Reset specific settings
    float m_chance = 100.0f;           // % chance to trigger jump reset
    bool m_onlyWhileMoving = false;     // Only jump reset while moving
    bool m_onlyWhileClicking = false;   // Only jump reset while holding LMB
    
private:
    bool m_stopFlag = false;  // Prevents multiple triggers per hit
    int m_beginHurtTime = 0;  // Tracks when hit started
};
