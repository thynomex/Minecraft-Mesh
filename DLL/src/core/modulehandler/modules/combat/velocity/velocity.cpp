#include "velocity.h"
#include "../../../../network/netty_packet_hook.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <random>
#include <cmath>
#include <string>

static bool s_wasEnabled = false;
static std::mt19937 s_rng((unsigned int)std::chrono::steady_clock::now().time_since_epoch().count());

// Helper: send a key press via SendInput
static void SendKeyPress(WORD vkKey, int holdMs = 0) {
    INPUT ip = {};
    ip.type = INPUT_KEYBOARD;
    ip.ki.wVk = vkKey;
    ip.ki.dwFlags = 0; // key down
    SendInput(1, &ip, sizeof(INPUT));
    
    if (holdMs > 0) Sleep(holdMs);
    
    ip.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &ip, sizeof(INPUT));
}

void Velocity::OnUpdate() {
    if (!m_data.enabled) {
        NettyPacketHook::Disable();
        s_wasEnabled = false;
        m_stopFlag = false;
        m_beginHurtTime = 0;
        return;
    }
    
    jobject player = Minecraft::GetThePlayer();
    if (!player) return;
    
    int hurtTime = EntityLivingBase::GetHurtTime(player);
    
    // ─── Jump Reset Mode ─────────────────────────────────────────────────────
    if (m_mode == Mode::JUMP_RESET) {
        // Don't jump reset if falling too fast (already in air from previous jump)
        double motionY = EntityLivingBase::GetMotionY(player);
        if (motionY < -0.1) {
            m_stopFlag = false;
            return;
        }
        
        // Check movement condition
        if (m_onlyWhileMoving) {
            double mx = EntityLivingBase::GetMotionX(player);
            double mz = EntityLivingBase::GetMotionZ(player);
            if (std::fabs(mx) + std::fabs(mz) < 0.01) {
                m_stopFlag = false;
                return;
            }
        }
        
        // Check clicking condition
        if (m_onlyWhileClicking && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            m_stopFlag = false;
            return;
        }
        
        if (hurtTime > 0 && !m_stopFlag) {
            // Chance check
            std::uniform_real_distribution<float> dist(0.0f, 100.0f);
            if (dist(s_rng) <= m_chance) {
                // Send space key with random hold time (40-70ms like a real human)
                std::uniform_int_distribution<int> holdDist(40, 70);
                SendKeyPress(VK_SPACE, holdDist(s_rng));
            }
            m_stopFlag = true;
        }
        else if (hurtTime == 0) {
            m_stopFlag = false;
        }
        
        if (!s_wasEnabled) {
            Logger::Info("Velocity module active - Jump Reset mode");
            s_wasEnabled = true;
        }
        return;
    }
    
    // ─── Delayed Mode ────────────────────────────────────────────────────────
    if (m_mode == Mode::DELAYED) {
        if (NettyPacketHook::SetTransactionDelay(m_transactionDelayMs)) {
            if (!s_wasEnabled) {
                Logger::Info("Velocity module active - Netty delayed transaction mode");
                s_wasEnabled = true;
            }
        } else {
            NettyPacketHook::Disable();
        }
    }
}

void Velocity::DrawSettings() {
    ImGui::TextWrapped("Choose how to handle incoming knockback.");
    ImGui::Spacing();
    
    // Mode selector
    const char* modes[] = { "Delayed", "Jump Reset" };
    int currentMode = (int)m_mode;
    ImGui::Text("Mode:");
    ImGui::SetNextItemWidth(150);
    if (ImGui::Combo("##vel_mode", &currentMode, modes, IM_ARRAYSIZE(modes))) {
        m_mode = (Mode)currentMode;
        m_stopFlag = false;
    }
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    if (m_mode == Mode::DELAYED) {
        // ─── Delayed Mode Settings ───────────────────────────────────────────
        ImGui::TextWrapped("Delays outgoing C0F/ConfirmTransaction packets by a custom amount.");
        ImGui::TextWrapped("Uses an injected Netty ChannelDuplexHandler.");
        ImGui::Spacing();
        
        char delayBuf[32];
        snprintf(delayBuf, sizeof(delayBuf), "Delay: %d ms", m_transactionDelayMs);
        ImGui::SliderInt("##vel_delay_ms", &m_transactionDelayMs, 0, 500, delayBuf);
        ImGui::SameLine();
        if (ImGui::Button("80", ImVec2(44, 0))) m_transactionDelayMs = 80;
        ImGui::SameLine();
        if (ImGui::Button("120", ImVec2(50, 0))) m_transactionDelayMs = 120;
        ImGui::SameLine();
        if (ImGui::Button("180", ImVec2(50, 0))) m_transactionDelayMs = 180;
    }
    else if (m_mode == Mode::JUMP_RESET) {
        // ─── Jump Reset Mode Settings ────────────────────────────────────────
        ImGui::TextWrapped("Automatically jumps when hit to cancel knockback.");
        ImGui::TextWrapped("More legit than zero velocity on most servers.");
        ImGui::Spacing();
        
        char chanceBuf[32];
        snprintf(chanceBuf, sizeof(chanceBuf), "Chance: %.0f%%", m_chance);
        ImGui::SliderFloat("##vel_chance", &m_chance, 0.0f, 100.0f, chanceBuf);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Probability of triggering jump reset per hit");
        }
        
        ImGui::Spacing();
        
        ImGui::Checkbox("Only While Moving", &m_onlyWhileMoving);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Don't jump reset when standing still");
        }
        
        ImGui::Checkbox("Only While Clicking", &m_onlyWhileClicking);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Don't jump reset unless holding left mouse button");
        }
    }
}

nlohmann::json Velocity::SaveSettings() const {
    return {
        {"mode", (int)m_mode},
        {"transactionDelayMs", m_transactionDelayMs},
        {"chance", m_chance},
        {"onlyWhileMoving", m_onlyWhileMoving},
        {"onlyWhileClicking", m_onlyWhileClicking}
    };
}

void Velocity::LoadSettings(const nlohmann::json& settings) {
    m_mode = (Mode)settings.value("mode", (int)m_mode);
    m_transactionDelayMs = settings.value("transactionDelayMs", m_transactionDelayMs);
    m_chance = settings.value("chance", m_chance);
    m_onlyWhileMoving = settings.value("onlyWhileMoving", m_onlyWhileMoving);
    m_onlyWhileClicking = settings.value("onlyWhileClicking", m_onlyWhileClicking);

    int mode = std::clamp((int)m_mode, 0, 1);
    m_mode = (Mode)mode;
    m_transactionDelayMs = std::clamp(m_transactionDelayMs, 0, 500);
}
