#pragma once
#include "../java/java.h"
#include "friends_manager.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <Windows.h>

class AntiBotManager {
public:
    static bool& Enabled() {
        static bool value = false;
        return value;
    }

    static bool& CheckInvalidUuid() {
        static bool value = true;
        return value;
    }

    static bool& CheckInvisible() {
        static bool value = false;
        return value;
    }

    static bool& CheckStationary() {
        static bool value = false;
        return value;
    }

    static bool& CheckSpawnAge() {
        static bool value = true;
        return value;
    }

    static bool& CheckName() {
        static bool value = true;
        return value;
    }

    static int& SpawnTicks() {
        static int value = 20;
        return value;
    }

    static bool IsBot(jobject entity) {
        if (!Enabled() || !entity)
            return false;

        std::string cacheName;
        if (CheckName() || CheckInvalidUuid()) {
            cacheName = Entity::GetName(entity);
            std::string normalized = FriendsManager::Normalize(cacheName);
            static std::unordered_map<std::string, std::pair<bool, DWORD>> cache;
            DWORD now = GetTickCount();
            auto it = cache.find(normalized);
            if (it != cache.end() && now - it->second.second <= 250)
                return it->second.first;

            auto store = [&](bool value) {
                if (!normalized.empty()) {
                    if (cache.size() > 256) cache.clear();
                    cache[normalized] = { value, now };
                }
                return value;
            };

            if (CheckSpawnAge() && Entity::GetTicksExisted(entity) > 0 && Entity::GetTicksExisted(entity) < SpawnTicks())
                return store(true);

            if (CheckInvisible() && Entity::IsInvisible(entity))
                return store(true);

            if (CheckInvalidUuid()) {
                std::string uuid = Entity::GetUniqueId(entity);
                if (uuid.empty() || uuid == "00000000-0000-0000-0000-000000000000")
                    return store(true);
            }

            if (CheckName()) {
                if (cacheName.empty() || cacheName.size() > 16)
                    return store(true);
                if (cacheName.find('[') != std::string::npos || cacheName.find(']') != std::string::npos)
                    return store(true);
                if (cacheName.find("NPC") != std::string::npos || cacheName.find("Bot") != std::string::npos)
                    return store(true);
            }

            if (CheckStationary()) {
                double moved = std::fabs(Entity::GetPosX(entity) - Entity::GetLastTickPosX(entity)) +
                    std::fabs(Entity::GetPosY(entity) - Entity::GetLastTickPosY(entity)) +
                    std::fabs(Entity::GetPosZ(entity) - Entity::GetLastTickPosZ(entity));
                double motion = std::fabs(Entity::GetMotionX(entity)) +
                    std::fabs(Entity::GetMotionY(entity)) +
                    std::fabs(Entity::GetMotionZ(entity));
                if (Entity::GetTicksExisted(entity) > 40 && moved < 0.0001 && motion < 0.0001)
                    return store(true);
            }

            return store(false);
        }

        if (CheckSpawnAge() && Entity::GetTicksExisted(entity) > 0 && Entity::GetTicksExisted(entity) < SpawnTicks())
            return true;
        if (CheckInvisible() && Entity::IsInvisible(entity))
            return true;
        if (CheckStationary()) {
            double moved = std::fabs(Entity::GetPosX(entity) - Entity::GetLastTickPosX(entity)) +
                std::fabs(Entity::GetPosY(entity) - Entity::GetLastTickPosY(entity)) +
                std::fabs(Entity::GetPosZ(entity) - Entity::GetLastTickPosZ(entity));
            double motion = std::fabs(Entity::GetMotionX(entity)) +
                std::fabs(Entity::GetMotionY(entity)) +
                std::fabs(Entity::GetMotionZ(entity));
            if (Entity::GetTicksExisted(entity) > 40 && moved < 0.0001 && motion < 0.0001)
                return true;
        }
        return false;
    }
};
