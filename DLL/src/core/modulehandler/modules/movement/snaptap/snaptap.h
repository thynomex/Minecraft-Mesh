#pragma once
#include "../../../modulebase.h"
#include <Windows.h>

class SnapTap : public ModuleBase {
public:
    SnapTap() : ModuleBase("SnapTap", "WASD priority movement", ModuleCategory::MOVEMENT, 0) {}
    
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    bool m_horizontal = true;
    bool m_vertical = false;
    
private:
    // Track which keys are physically held
    bool m_aHeld = false;
    bool m_dHeld = false;
    bool m_wHeld = false;
    bool m_sHeld = false;
    
    // Track which keys we've sent keydown for
    bool m_aActive = false;
    bool m_dActive = false;
    bool m_wActive = false;
    bool m_sActive = false;
    
    // Timestamps for last press (for priority)
    std::chrono::steady_clock::time_point m_aPressTime;
    std::chrono::steady_clock::time_point m_dPressTime;
    std::chrono::steady_clock::time_point m_wPressTime;
    std::chrono::steady_clock::time_point m_sPressTime;
    
    HWND m_mcHwnd = nullptr;
    
    void SendKeyDown(int vk);
    void SendKeyUp(int vk);
    bool IsMinecraftFocused();
};
