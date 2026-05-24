#pragma once
#include "target_snapshot_manager.h"
#include "teams_manager.h"
#include "antibot_manager.h"
#include "../java/java.h"
#include "../sdk/strayCache.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include "../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../sdk/net/minecraft/world/World.h"
#include <cmath>
#include <string>

class TargetManager {
public:
    static std::string& MarkedTarget() {
        static std::string name;
        return name;
    }

    static void SetMarkedTarget(const std::string& name) {
        MarkedTarget() = FriendsManager::Normalize(name);
    }

    static void ClearMarkedTarget() {
        MarkedTarget().clear();
    }

    static bool IsMarkedTarget(const std::string& name) {
        std::string marked = MarkedTarget();
        return !marked.empty() && marked == FriendsManager::Normalize(name);
    }

    static float WrapAngle(float angle) {
        while (angle <= -180.0f) angle += 360.0f;
        while (angle > 180.0f) angle -= 360.0f;
        return angle;
    }

    static float AimAngle(jobject localPlayer, jobject entity) {
        double lx = Entity::GetPosX(localPlayer);
        double ly = Entity::GetPosY(localPlayer) + Entity::GetEyeHeight(localPlayer);
        double lz = Entity::GetPosZ(localPlayer);
        double ex = Entity::GetPosX(entity);
        double ey = Entity::GetPosY(entity) + Entity::GetEyeHeight(entity) * 0.75;
        double ez = Entity::GetPosZ(entity);
        double dx = ex - lx;
        double dy = ey - ly;
        double dz = ez - lz;
        double dist = std::sqrt(dx * dx + dz * dz);
        float yaw = (float)(std::atan2(dz, dx) * 180.0 / 3.14159265358979323846) - 90.0f;
        float pitch = (float)(-(std::atan2(dy, dist) * 180.0 / 3.14159265358979323846));
        float yawDelta = WrapAngle(yaw - Entity::GetRotationYaw(localPlayer));
        float pitchDelta = WrapAngle(pitch - Entity::GetRotationPitch(localPlayer));
        return std::sqrt(yawDelta * yawDelta + pitchDelta * pitchDelta);
    }

    static jobject FindTarget(const TargetQuery& query) {
        TargetCandidate candidate{};
        if (!TargetSnapshotManager::FindBest(query, candidate))
            return nullptr;
        return TargetSnapshotManager::ResolveEntity(candidate);
    }
};
