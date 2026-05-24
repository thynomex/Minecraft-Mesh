#pragma once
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

struct TargetQuery {
    float range = 4.5f;
    float fov = 90.0f;
    bool ignoreFriends = true;
    bool ignoreTeams = true;
    bool ignoreInvisible = true;
    int sortMode = 0; // 0 angle, 1 distance, 2 health
};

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
        JNIEnv* env = Java::GetEnv();
        if (!env || !StrayCache::entityPlayerClass) return nullptr;

        jobject world = Minecraft::GetTheWorld();
        jobject localPlayer = Minecraft::GetThePlayer();
        if (!world || !localPlayer) {
            if (world) env->DeleteLocalRef(world);
            if (localPlayer) env->DeleteLocalRef(localPlayer);
            return nullptr;
        }

        jobject list = World::GetLoadedEntityList(world);
        if (!list) {
            env->DeleteLocalRef(localPlayer);
            env->DeleteLocalRef(world);
            return nullptr;
        }

        jclass listClass = env->FindClass("java/util/List");
        jmethodID sizeMethod = listClass ? env->GetMethodID(listClass, "size", "()I") : nullptr;
        jmethodID getMethod = listClass ? env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;") : nullptr;
        if (!sizeMethod || !getMethod) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            if (listClass) env->DeleteLocalRef(listClass);
            env->DeleteLocalRef(list);
            env->DeleteLocalRef(localPlayer);
            env->DeleteLocalRef(world);
            return nullptr;
        }

        jobject best = nullptr;
        double bestScore = 1e9;
        jint count = env->CallIntMethod(list, sizeMethod);
        for (jint i = 0; i < count; ++i) {
            jobject entity = env->CallObjectMethod(list, getMethod, i);
            if (!entity) continue;

            bool valid = !env->IsSameObject(entity, localPlayer) &&
                env->IsInstanceOf(entity, StrayCache::entityPlayerClass) &&
                !Entity::IsDead(entity);
            if (valid && query.ignoreInvisible && Entity::IsInvisible(entity))
                valid = false;
            if (valid && AntiBotManager::IsBot(entity))
                valid = false;
            if (valid && query.ignoreTeams && TeamsManager::IsFriendly(localPlayer, entity))
                valid = false;
            if (valid && query.ignoreFriends && FriendsManager::IsFriend(Entity::GetName(entity)))
                valid = false;

            double dist = valid ? Entity::GetDistanceTo(localPlayer, Entity::GetPosX(entity), Entity::GetPosY(entity), Entity::GetPosZ(entity)) : 0.0;
            float angle = valid ? AimAngle(localPlayer, entity) : 0.0f;
            if (valid && (dist > query.range || angle > query.fov * 0.5f))
                valid = false;

            if (valid) {
                double score = angle;
                if (query.sortMode == 1) score = dist;
                if (query.sortMode == 2) score = EntityLivingBase::GetHealth(entity);
                if (score < bestScore) {
                    if (best) env->DeleteLocalRef(best);
                    best = entity;
                    entity = nullptr;
                    bestScore = score;
                }
            }

            if (entity) env->DeleteLocalRef(entity);
        }

        if (listClass) env->DeleteLocalRef(listClass);
        env->DeleteLocalRef(list);
        env->DeleteLocalRef(localPlayer);
        env->DeleteLocalRef(world);
        return best;
    }
};
