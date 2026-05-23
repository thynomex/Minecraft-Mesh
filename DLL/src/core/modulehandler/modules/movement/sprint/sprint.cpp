#include "sprint.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/client/entity/EntityPlayerSP.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"

static bool s_loggedOnce = false;

void Sprint::OnUpdate() {
    if (!m_data.enabled) return;
    
    jobject player = Minecraft::GetThePlayer();
    if (!player) {
        if (!s_loggedOnce) {
            Logger::Warn("Sprint: player is null");
            s_loggedOnce = true;
        }
        return;
    }
    s_loggedOnce = false;
    
    float moveForward = EntityPlayerSP::GetMoveForward(player);
    float moveStrafing = EntityPlayerSP::GetMoveStrafing(player);
    
    // Only sprint when moving forward (not backwards or standing still)
    // Omni-sprint allows sprinting in all directions except backwards
    if (m_omniSprint) {
        // Sprint if moving in any direction except purely backwards
        bool movingForward = moveForward > 0.0f;
        bool strafing = (moveStrafing != 0.0f || moveForward > 0.0f);
        
        if (strafing && moveForward >= 0.0f) {
            EntityPlayerSP::SetSprinting(player, true);
        }
    } else {
        // Normal sprint: only when pressing W (forward)
        if (moveForward > 0.0f) {
            EntityPlayerSP::SetSprinting(player, true);
        }
    }
}

void Sprint::DrawSettings() {
    ImGui::Checkbox("Omni-Sprint", &m_omniSprint);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Sprint in all directions (except backwards)");
    }
    
    ImGui::Spacing();
    ImGui::TextWrapped("Normal: Only sprints when pressing W");
    ImGui::TextWrapped("Omni: Sprints when moving in any direction except backwards");
}

nlohmann::json Sprint::SaveSettings() const {
    return {{"omniSprint", m_omniSprint}};
}

void Sprint::LoadSettings(const nlohmann::json& settings) {
    m_omniSprint = settings.value("omniSprint", m_omniSprint);
}
