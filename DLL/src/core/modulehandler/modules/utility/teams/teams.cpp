#include "teams.h"
#include "../../../../managers/teams_manager.h"
#include "../../../../utilities/config.h"
#include "imgui.h"

void TeamsModule::DrawSettings() {
    bool changed = false;
    changed |= ImGui::Checkbox("Scoreboard Team", &TeamsManager::MatchScoreboard());
    changed |= ImGui::Checkbox("Own Nametag Color", &TeamsManager::MatchNameColor());
    changed |= ImGui::Checkbox("Friends Are Team", &TeamsManager::TreatFriendsAsTeam());
    ImGui::Spacing();
    ImGui::Text("Manual Friendly Colors");
    const char* codes = "0123456789abcdef";
    for (int i = 0; i < 16; ++i) {
        char code = codes[i];
        bool enabled = TeamsManager::IsManualColor(code);
        char label[8] = {};
        snprintf(label, sizeof(label), "&%c", code);
        if (ImGui::Checkbox(label, &enabled)) {
            TeamsManager::SetManualColor(code, enabled);
            changed = true;
        }
        if ((i % 4) != 3) ImGui::SameLine();
    }
    if (changed) Config::SaveClient();
}

nlohmann::json TeamsModule::SaveSettings() const {
    return nlohmann::json::object();
}

void TeamsModule::LoadSettings(const nlohmann::json&) {}
