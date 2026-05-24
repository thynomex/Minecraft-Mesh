#include "aimassist.h"
#include "../../../../java/java.h"
#include "../../../../managers/target_manager.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../utilities/item_utils.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>

static float Wrap(float angle) {
    while (angle <= -180.0f) angle += 360.0f;
    while (angle > 180.0f) angle -= 360.0f;
    return angle;
}

void AimAssist::OnUpdate() {
    if (m_mousePressed && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) return;
    if (m_weaponOnly) {
        std::string held = ItemUtils::GetHotbarItemName(ItemUtils::GetCurrentSlot());
        std::transform(held.begin(), held.end(), held.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (held.find("sword") == std::string::npos && held.find("axe") == std::string::npos) return;
    }

    TargetQuery q;
    q.range = m_range;
    q.fov = m_fov;
    q.ignoreFriends = m_ignoreFriends;
    q.ignoreTeams = m_ignoreTeams;
    jobject target = TargetManager::FindTarget(q);
    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    if (!env || !target || !player) {
        if (target && env) env->DeleteLocalRef(target);
        if (player && env) env->DeleteLocalRef(player);
        return;
    }

    double dx = Entity::GetPosX(target) - Entity::GetPosX(player);
    double dz = Entity::GetPosZ(target) - Entity::GetPosZ(player);
    double dy = Entity::GetPosY(target) + Entity::GetEyeHeight(target) * 0.75 - (Entity::GetPosY(player) + Entity::GetEyeHeight(player));
    double flat = std::sqrt(dx * dx + dz * dz);
    float targetYaw = (float)(std::atan2(dz, dx) * 180.0 / 3.14159265358979323846) - 90.0f;
    float targetPitch = (float)(-(std::atan2(dy, flat) * 180.0 / 3.14159265358979323846));
    float yawDelta = Wrap(targetYaw - Entity::GetRotationYaw(player));
    float pitchDelta = Wrap(targetPitch - Entity::GetRotationPitch(player));
    float yawStep = std::clamp(yawDelta, -m_hSpeed, m_hSpeed);
    float pitchStep = std::clamp(pitchDelta, -m_vSpeed, m_vSpeed);
    if (m_mode == 2) {
        yawStep = yawDelta;
        pitchStep = pitchDelta;
    }
    Entity::SetRotationYaw(player, Entity::GetRotationYaw(player) + yawStep);
    Entity::SetRotationPitch(player, std::clamp(Entity::GetRotationPitch(player) + pitchStep, -90.0f, 90.0f));
    env->DeleteLocalRef(target);
    env->DeleteLocalRef(player);
}

void AimAssist::DrawSettings() {
    const char* modes[] = { "Regular", "Linear", "Lock-on" };
    ImGui::Combo("Mode", &m_mode, modes, IM_ARRAYSIZE(modes));
    ImGui::SliderFloat("Horizontal Speed", &m_hSpeed, 0.2f, 12.0f, "%.1f");
    ImGui::SliderFloat("Vertical Speed", &m_vSpeed, 0.0f, 8.0f, "%.1f");
    ImGui::SliderFloat("Range", &m_range, 2.0f, 8.0f, "%.1f");
    ImGui::SliderFloat("FOV", &m_fov, 20.0f, 180.0f, "%.0f");
    ImGui::Checkbox("Mouse Pressed", &m_mousePressed);
    ImGui::Checkbox("Weapon Only", &m_weaponOnly);
    ImGui::Checkbox("Ignore Teams", &m_ignoreTeams);
    ImGui::Checkbox("Ignore Friends", &m_ignoreFriends);
}

nlohmann::json AimAssist::SaveSettings() const {
    return {{"mode", m_mode}, {"hSpeed", m_hSpeed}, {"vSpeed", m_vSpeed}, {"range", m_range}, {"fov", m_fov},
            {"mousePressed", m_mousePressed}, {"weaponOnly", m_weaponOnly}, {"ignoreTeams", m_ignoreTeams}, {"ignoreFriends", m_ignoreFriends}};
}

void AimAssist::LoadSettings(const nlohmann::json& settings) {
    m_mode = std::clamp(settings.value("mode", m_mode), 0, 2);
    m_hSpeed = std::clamp(settings.value("hSpeed", m_hSpeed), 0.2f, 12.0f);
    m_vSpeed = std::clamp(settings.value("vSpeed", m_vSpeed), 0.0f, 8.0f);
    m_range = std::clamp(settings.value("range", m_range), 2.0f, 8.0f);
    m_fov = std::clamp(settings.value("fov", m_fov), 20.0f, 180.0f);
    m_mousePressed = settings.value("mousePressed", m_mousePressed);
    m_weaponOnly = settings.value("weaponOnly", m_weaponOnly);
    m_ignoreTeams = settings.value("ignoreTeams", m_ignoreTeams);
    m_ignoreFriends = settings.value("ignoreFriends", m_ignoreFriends);
}
