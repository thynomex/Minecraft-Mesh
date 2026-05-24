#include "friends.h"
#include "../../../../managers/friends_manager.h"
#include "../../../../managers/target_manager.h"
#include "../../../../rendering/notification_manager.h"
#include "../../../../utilities/config.h"
#include "imgui.h"
#include <algorithm>
#include <Windows.h>

void FriendsModule::OnUpdate() {
    bool down = (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
    if (!down || m_lastMiddle) {
        m_lastMiddle = down;
        return;
    }
    m_lastMiddle = true;

    TargetQuery query;
    query.range = m_range;
    query.fov = m_requireCrosshair ? 12.0f : 80.0f;
    query.ignoreFriends = false;
    query.ignoreTeams = false;
    query.ignoreInvisible = false;
    jobject target = TargetManager::FindTarget(query);
    if (!target) return;

    std::string name = Entity::GetName(target);
    JNIEnv* env = Java::GetEnv();
    if (env) env->DeleteLocalRef(target);
    if (!name.empty()) {
        bool wasFriend = FriendsManager::IsFriend(name);
        if (FriendsManager::Toggle(name)) {
            Config::SaveClient();
            if (m_showNotifications) {
                if (wasFriend)
                    NotificationManager::Info("Friend removed", name + " was removed from friends.");
                else
                    NotificationManager::Success("Friend added", name + " was added to friends.");
            }
        }
    }
}

void FriendsModule::DrawSettings() {
    ImGui::Text("Middle-click a nearby player to add/remove.");
    ImGui::SliderFloat("Max Range", &m_range, 2.0f, 12.0f, "%.1f blocks");
    ImGui::Checkbox("Require Crosshair", &m_requireCrosshair);
    ImGui::Checkbox("Show Notifications", &m_showNotifications);
    ImGui::Separator();
    ImGui::Text("Friends: %d", (int)FriendsManager::Friends().size());

    auto friends = FriendsManager::Friends();
    if (friends.empty()) {
        ImGui::TextDisabled("No friends added");
        return;
    }

    ImGui::BeginChild("##friends_list", ImVec2(0, 150), true);
    for (const std::string& friendName : friends) {
        ImGui::PushID(friendName.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", friendName.c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 86.0f);
        if (ImGui::Button("Unfriend", ImVec2(86, 26))) {
            if (FriendsManager::Remove(friendName)) {
                Config::SaveClient();
                if (m_showNotifications)
                    NotificationManager::Info("Friend removed", friendName + " was removed from friends.");
            }
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

nlohmann::json FriendsModule::SaveSettings() const {
    return {
        {"range", m_range},
        {"requireCrosshair", m_requireCrosshair},
        {"showNotifications", m_showNotifications}
    };
}

void FriendsModule::LoadSettings(const nlohmann::json& settings) {
    m_range = std::clamp(settings.value("range", m_range), 2.0f, 12.0f);
    m_requireCrosshair = settings.value("requireCrosshair", m_requireCrosshair);
    m_showNotifications = settings.value("showNotifications", m_showNotifications);
}
