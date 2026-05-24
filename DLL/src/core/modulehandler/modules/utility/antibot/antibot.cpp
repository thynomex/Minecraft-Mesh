#include "antibot.h"
#include "../../../../managers/antibot_manager.h"
#include "imgui.h"
#include <algorithm>

void AntiBot::OnEnable() {
    AntiBotManager::Enabled() = true;
}

void AntiBot::OnDisable() {
    AntiBotManager::Enabled() = false;
}

void AntiBot::DrawSettings() {
    ImGui::TextWrapped("Shared filter used by combat and visual modules.");
    ImGui::Checkbox("Invalid UUID", &AntiBotManager::CheckInvalidUuid());
    ImGui::Checkbox("Recently Spawned", &AntiBotManager::CheckSpawnAge());
    ImGui::SliderInt("Spawn Ticks", &AntiBotManager::SpawnTicks(), 5, 80);
    ImGui::Checkbox("Suspicious Name", &AntiBotManager::CheckName());
    ImGui::Checkbox("Always Invisible", &AntiBotManager::CheckInvisible());
    ImGui::Checkbox("Stationary", &AntiBotManager::CheckStationary());
}

nlohmann::json AntiBot::SaveSettings() const {
    return {
        {"invalidUuid", AntiBotManager::CheckInvalidUuid()},
        {"spawnAge", AntiBotManager::CheckSpawnAge()},
        {"spawnTicks", AntiBotManager::SpawnTicks()},
        {"name", AntiBotManager::CheckName()},
        {"invisible", AntiBotManager::CheckInvisible()},
        {"stationary", AntiBotManager::CheckStationary()}
    };
}

void AntiBot::LoadSettings(const nlohmann::json& settings) {
    AntiBotManager::CheckInvalidUuid() = settings.value("invalidUuid", AntiBotManager::CheckInvalidUuid());
    AntiBotManager::CheckSpawnAge() = settings.value("spawnAge", AntiBotManager::CheckSpawnAge());
    AntiBotManager::SpawnTicks() = std::clamp(settings.value("spawnTicks", AntiBotManager::SpawnTicks()), 5, 80);
    AntiBotManager::CheckName() = settings.value("name", AntiBotManager::CheckName());
    AntiBotManager::CheckInvisible() = settings.value("invisible", AntiBotManager::CheckInvisible());
    AntiBotManager::CheckStationary() = settings.value("stationary", AntiBotManager::CheckStationary());
}
