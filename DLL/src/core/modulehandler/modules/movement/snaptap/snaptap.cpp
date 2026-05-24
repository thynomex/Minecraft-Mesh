#include "snaptap.h"
#include "../../../../rendering/uirendering.h"
#include "imgui.h"

// ═══════════════════════════════════════════════════════════════════════════════
// SnapTap — Wooting-style SOCD (Simultaneous Opposite Cardinal Directions)
// ═══════════════════════════════════════════════════════════════════════════════
// When holding A and pressing D, the last-pressed key takes priority.
// This means you can strafe left with A held, tap D to instantly go right,
// then release D and immediately resume going left — without lifting A.
//
// How it works:
//   1. Detect physical key state via GetAsyncKeyState
//   2. For opposing pairs (A/D, W/S), only the most recently pressed key sends input
//   3. When the priority key is released, the older held key resumes automatically
//   4. Sends synthetic key events to Minecraft's window via PostMessage
// ═══════════════════════════════════════════════════════════════════════════════

void SnapTap::OnEnable() {
    m_aHeld = m_dHeld = m_wHeld = m_sHeld = false;
    m_aActive = m_dActive = m_wActive = m_sActive = false;
    m_mcHwnd = UIRendering::g_gameHwnd;
}

void SnapTap::OnDisable() {
    // Release any keys we're holding
    if (m_mcHwnd) {
        if (m_aActive) SendKeyUp('A');
        if (m_dActive) SendKeyUp('D');
        if (m_wActive) SendKeyUp('W');
        if (m_sActive) SendKeyUp('S');
    }
    m_aActive = m_dActive = m_wActive = m_sActive = false;
}

bool SnapTap::IsMinecraftFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    char className[256];
    GetClassNameA(fg, className, sizeof(className));
    std::string cls(className);
    return cls.find("LWJGL") != std::string::npos ||
           cls.find("GLFW") != std::string::npos ||
           cls.find("SunAwtFrame") != std::string::npos;
}

void SnapTap::SendKeyDown(int vk) {
    if (!m_mcHwnd) return;
    UINT scanCode = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    LPARAM lParam = (LPARAM)(scanCode << 16);
    PostMessage(m_mcHwnd, WM_KEYDOWN, (WPARAM)vk, lParam);
}

void SnapTap::SendKeyUp(int vk) {
    if (!m_mcHwnd) return;
    UINT scanCode = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    LPARAM lParam = (LPARAM)((scanCode << 16) | (1 << 30) | (1 << 31));
    PostMessage(m_mcHwnd, WM_KEYUP, (WPARAM)vk, lParam);
}

void SnapTap::OnUpdate() {
    if (!m_data.enabled) return;
    if (!IsMinecraftFocused()) return;
    
    m_mcHwnd = UIRendering::g_gameHwnd;
    if (!m_mcHwnd) return;
    
    auto now = std::chrono::steady_clock::now();
    
    // Read physical key states
    bool aNow = (GetAsyncKeyState('A') & 0x8000) != 0;
    bool dNow = (GetAsyncKeyState('D') & 0x8000) != 0;
    bool wNow = (GetAsyncKeyState('W') & 0x8000) != 0;
    bool sNow = (GetAsyncKeyState('S') & 0x8000) != 0;
    
    // Track press timestamps for newly pressed keys
    if (aNow && !m_aHeld) m_aPressTime = now;
    if (dNow && !m_dHeld) m_dPressTime = now;
    if (wNow && !m_wHeld) m_wPressTime = now;
    if (sNow && !m_sHeld) m_sPressTime = now;
    
    m_aHeld = aNow;
    m_dHeld = dNow;
    m_wHeld = wNow;
    m_sHeld = sNow;
    
    if (m_horizontal) {
        bool wantA = false;
        bool wantD = false;
        
        if (m_aHeld && m_dHeld) {
            // Both held — last pressed wins
            if (m_dPressTime > m_aPressTime) {
                wantD = true;
            } else {
                wantA = true;
            }
        } else if (m_aHeld) {
            wantA = true;
        } else if (m_dHeld) {
            wantD = true;
        }
        
        // Apply A
        if (wantA && !m_aActive) {
            SendKeyDown('A');
            m_aActive = true;
        } else if (!wantA && m_aActive) {
            SendKeyUp('A');
            m_aActive = false;
        }
        
        // Apply D
        if (wantD && !m_dActive) {
            SendKeyDown('D');
            m_dActive = true;
        } else if (!wantD && m_dActive) {
            SendKeyUp('D');
            m_dActive = false;
        }
    } else {
        if (m_aActive) { SendKeyUp('A'); m_aActive = false; }
        if (m_dActive) { SendKeyUp('D'); m_dActive = false; }
    }
    
    if (m_vertical) {
        bool wantW = false;
        bool wantS = false;
        
        if (m_wHeld && m_sHeld) {
            if (m_sPressTime > m_wPressTime) {
                wantS = true;
            } else {
                wantW = true;
            }
        } else if (m_wHeld) {
            wantW = true;
        } else if (m_sHeld) {
            wantS = true;
        }
        
        if (wantW && !m_wActive) {
            SendKeyDown('W');
            m_wActive = true;
        } else if (!wantW && m_wActive) {
            SendKeyUp('W');
            m_wActive = false;
        }
        
        if (wantS && !m_sActive) {
            SendKeyDown('S');
            m_sActive = true;
        } else if (!wantS && m_sActive) {
            SendKeyUp('S');
            m_sActive = false;
        }
    } else {
        if (m_wActive) { SendKeyUp('W'); m_wActive = false; }
        if (m_sActive) { SendKeyUp('S'); m_sActive = false; }
    }
}

void SnapTap::DrawSettings() {
    ImGui::TextWrapped("Wooting-style SOCD movement for WASD.");
    ImGui::Spacing();
    ImGui::Checkbox("A/D Axis", &m_horizontal);
    ImGui::Checkbox("W/S Axis", &m_vertical);
    ImGui::Spacing();
    ImGui::TextWrapped("Last pressed key wins on enabled opposing axes.");
}

nlohmann::json SnapTap::SaveSettings() const {
    return {
        {"horizontal", m_horizontal},
        {"vertical", m_vertical}
    };
}

void SnapTap::LoadSettings(const nlohmann::json& settings) {
    m_horizontal = settings.value("horizontal", m_horizontal);
    m_vertical = settings.value("vertical", m_vertical);
}
