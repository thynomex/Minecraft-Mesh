#include "velocity.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"

static bool s_wasEnabled = false;

void Velocity::OnUpdate() {
    if (!m_data.enabled) {
        s_wasEnabled = false;
        return;
    }
    
    jobject player = Minecraft::GetThePlayer();
    if (!player) return;
    
    // Check if player is being hurt (hurtTime > 0 means we just took knockback)
    int hurtTime = EntityLivingBase::GetHurtTime(player);
    
    if (hurtTime > 0) {
        double motionX = EntityLivingBase::GetMotionX(player);
        double motionY = EntityLivingBase::GetMotionY(player);
        double motionZ = EntityLivingBase::GetMotionZ(player);
        
        // Apply percentage-based velocity reduction
        // 0% = no knockback, 100% = full vanilla knockback
        float hMult = m_horizontalPercent / 100.0f;
        float vMult = m_verticalPercent / 100.0f;
        
        EntityLivingBase::SetMotionX(player, motionX * hMult);
        EntityLivingBase::SetMotionZ(player, motionZ * hMult);
        
        // Only modify vertical if set below 100%
        if (m_verticalPercent < 100.0f) {
            EntityLivingBase::SetMotionY(player, motionY * vMult);
        }
    }
    
    if (!s_wasEnabled) {
        Logger::Info("Velocity module active - reducing knockback");
        s_wasEnabled = true;
    }
}

void Velocity::DrawSettings() {
    ImGui::TextWrapped("Horizontal & Vertical control how much knockback you take.");
    ImGui::TextWrapped("0%% = no knockback, 100%% = full vanilla");
    ImGui::Spacing();
    
    char hBuf[32];
    snprintf(hBuf, sizeof(hBuf), "Horizontal: %.0f%%", m_horizontalPercent);
    ImGui::SliderFloat("##vel_h", &m_horizontalPercent, 0.0f, 100.0f, hBuf);
    
    char vBuf[32];
    snprintf(vBuf, sizeof(vBuf), "Vertical: %.0f%%", m_verticalPercent);
    ImGui::SliderFloat("##vel_v", &m_verticalPercent, 0.0f, 100.0f, vBuf);
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Presets
    ImGui::TextWrapped("Presets:");
    if (ImGui::Button("Zero", ImVec2(80, 0))) {
        m_horizontalPercent = 0.0f;
        m_verticalPercent = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Low", ImVec2(80, 0))) {
        m_horizontalPercent = 10.0f;
        m_verticalPercent = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Medium", ImVec2(80, 0))) {
        m_horizontalPercent = 50.0f;
        m_verticalPercent = 50.0f;
    }
}

nlohmann::json Velocity::SaveSettings() const {
    return {
        {"horizontalPercent", m_horizontalPercent},
        {"verticalPercent", m_verticalPercent}
    };
}

void Velocity::LoadSettings(const nlohmann::json& settings) {
    m_horizontalPercent = settings.value("horizontalPercent", m_horizontalPercent);
    m_verticalPercent = settings.value("verticalPercent", m_verticalPercent);
}
