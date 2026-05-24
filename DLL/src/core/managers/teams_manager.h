#pragma once
#include "friends_manager.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

class TeamsManager {
public:
    static bool& MatchScoreboard() {
        static bool value = true;
        return value;
    }

    static bool& MatchNameColor() {
        static bool value = true;
        return value;
    }

    static bool& TreatFriendsAsTeam() {
        static bool value = true;
        return value;
    }

    static std::vector<char>& ManualColors() {
        static std::vector<char> colors;
        return colors;
    }

    static bool IsManualColor(char code) {
        code = (char)std::tolower((unsigned char)code);
        auto& colors = ManualColors();
        return std::find(colors.begin(), colors.end(), code) != colors.end();
    }

    static void SetManualColor(char code, bool enabled) {
        code = (char)std::tolower((unsigned char)code);
        auto& colors = ManualColors();
        auto it = std::find(colors.begin(), colors.end(), code);
        if (enabled && it == colors.end()) colors.push_back(code);
        if (!enabled && it != colors.end()) colors.erase(it);
    }

    static bool IsFriendly(jobject localPlayer, jobject target) {
        if (!localPlayer || !target) return false;

        std::string targetName = Entity::GetName(target);
        if (TreatFriendsAsTeam() && FriendsManager::IsFriend(targetName))
            return true;

        if (MatchScoreboard()) {
            std::string localTeam = Entity::GetTeamName(localPlayer);
            std::string targetTeam = Entity::GetTeamName(target);
            if (!localTeam.empty() && localTeam == targetTeam)
                return true;
        }

        char localColor = Entity::GetNameColorCode(localPlayer);
        char targetColor = Entity::GetNameColorCode(target);
        if (MatchNameColor() && localColor != 0 && localColor == targetColor)
            return true;
        if (targetColor != 0 && IsManualColor(targetColor))
            return true;

        return false;
    }
};
