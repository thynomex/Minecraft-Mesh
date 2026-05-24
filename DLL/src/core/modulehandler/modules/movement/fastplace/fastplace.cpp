#include "fastplace.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <string>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

static bool IsGameWindowFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;

    char className[256] = {};
    GetClassNameA(fg, className, sizeof(className));
    std::string cls(className);
    return cls.find("LWJGL") != std::string::npos ||
           cls.find("GLFW") != std::string::npos ||
           cls.find("SunAwtFrame") != std::string::npos;
}

void FastPlace::OnDisable() {
    Minecraft::SetRightClickDelay(4);
}

void FastPlace::OnUpdate() {
    if (!m_data.enabled) return;
    if (!IsGameWindowFocused()) return;
    if (Minecraft::HasCurrentScreen()) return;

    bool holding = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    if (holding && !m_wasHolding)
        m_holdStartTick = GetTickCount();
    m_wasHolding = holding;

    if (m_onlyWhileHolding && !holding)
        return;
    if (holding && m_activateDelayMs > 0 && GetTickCount() - m_holdStartTick < (DWORD)m_activateDelayMs)
        return;

    int delay = 4 - m_speed;
    if (delay < 0) delay = 0;
    if (delay > 3) delay = 3;
    if (m_maxCps > 0 && m_maxCps < 20) {
        int cpsDelay = (int)std::ceil(20.0f / (float)m_maxCps) - 1;
        delay = std::max(delay, std::clamp(cpsDelay, 0, 4));
    }
    if (!Minecraft::SetRightClickDelay(delay)) {
        static int failCount = 0;
        if (failCount++ % 120 == 0)
            Logger::Error("FastPlace: failed to set rightClickDelayTimer");
    }
}

void FastPlace::DrawSettings() {
    ImGui::TextWrapped("Controls block placement speed while holding right click.");
    ImGui::Spacing();
    
    ImGui::Text("Speed:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderInt("##fp_speed", &m_speed, 1, 4, "Speed %d");
    ImGui::SliderInt("Max CPS", &m_maxCps, 4, 20, "%d cps");
    ImGui::SliderInt("Activate Delay", &m_activateDelayMs, 0, 500, "%d ms");
    ImGui::Checkbox("Only While Holding RMB", &m_onlyWhileHolding);
    
    ImGui::Spacing();
    if (m_speed >= 4) {
        ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Instant placement — fastest possible");
    } else if (m_speed >= 2) {
        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "Fast placement");
    } else {
        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.7f, 1.0f), "Near-vanilla placement speed");
    }
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::BulletText("Speed 1 = light reduction");
    ImGui::BulletText("Speed 2-3 = fast placement");
    ImGui::BulletText("Speed 4 = instant placement");
}

nlohmann::json FastPlace::SaveSettings() const {
    return {
        {"speed", m_speed},
        {"maxCps", m_maxCps},
        {"activateDelayMs", m_activateDelayMs},
        {"onlyWhileHolding", m_onlyWhileHolding}
    };
}

void FastPlace::LoadSettings(const nlohmann::json& settings) {
    if (settings.contains("speed")) {
        m_speed = settings.value("speed", m_speed);
    } else if (settings.contains("delay")) {
        int legacyDelay = settings.value("delay", 0);
        m_speed = 4 - legacyDelay;
    }
    m_maxCps = settings.value("maxCps", m_maxCps);
    m_activateDelayMs = settings.value("activateDelayMs", m_activateDelayMs);
    m_onlyWhileHolding = settings.value("onlyWhileHolding", m_onlyWhileHolding);
    if (m_speed < 1) m_speed = 1;
    if (m_speed > 4) m_speed = 4;
    m_maxCps = std::clamp(m_maxCps, 4, 20);
    m_activateDelayMs = std::clamp(m_activateDelayMs, 0, 500);
}
