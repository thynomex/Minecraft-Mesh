#include "sprint.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/client/entity/EntityPlayerSP.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"

static bool s_loggedOnce = false;

void Sprint::OnUpdate() {
    if (!m_data.enabled) return;
    if (!m_allowInInventory && Minecraft::HasCurrentScreen()) return;
    if (!m_allowWhileUsingItem && Minecraft::IsPlayerUsingItem()) return;
    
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
    
    bool forward = moveForward > 0.0f;
    bool backward = moveForward < 0.0f;
    bool sideways = moveStrafing != 0.0f;
    bool shouldSprint = false;

    if (m_omniSprint) {
        shouldSprint = forward ||
            (sideways && m_allowSideways && (!backward || m_allowBackwards)) ||
            (backward && m_allowBackwards);
    } else {
        shouldSprint = forward && (!sideways || m_allowSideways);
    }

    if (shouldSprint)
        EntityPlayerSP::SetSprinting(player, true);
}

void Sprint::DrawSettings() {
    ImGui::Checkbox("Omni-Sprint", &m_omniSprint);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Sprint in all directions (except backwards)");
    }
    
    ImGui::Checkbox("Allow Sideways", &m_allowSideways);
    ImGui::Checkbox("Allow Backwards", &m_allowBackwards);
    ImGui::Checkbox("Allow While Using Item", &m_allowWhileUsingItem);
    ImGui::Checkbox("Allow In Inventory", &m_allowInInventory);
}

nlohmann::json Sprint::SaveSettings() const {
    return {
        {"omniSprint", m_omniSprint},
        {"allowSideways", m_allowSideways},
        {"allowBackwards", m_allowBackwards},
        {"allowWhileUsingItem", m_allowWhileUsingItem},
        {"allowInInventory", m_allowInInventory}
    };
}

void Sprint::LoadSettings(const nlohmann::json& settings) {
    m_omniSprint = settings.value("omniSprint", m_omniSprint);
    m_allowSideways = settings.value("allowSideways", m_allowSideways);
    m_allowBackwards = settings.value("allowBackwards", m_allowBackwards);
    m_allowWhileUsingItem = settings.value("allowWhileUsingItem", m_allowWhileUsingItem);
    m_allowInInventory = settings.value("allowInInventory", m_allowInInventory);
}
