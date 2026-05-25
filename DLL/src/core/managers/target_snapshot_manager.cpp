#include "target_snapshot_manager.h"
#include "antibot_manager.h"
#include "friends_manager.h"
#include "teams_manager.h"
#include "../java/java.h"
#include "../rendering/render_performance.h"
#include "../sdk/strayCache.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include "../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../sdk/net/minecraft/world/World.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>

namespace {
std::vector<TargetCandidate> g_candidates;
DWORD g_tick = 0;
TargetQuery g_query{};
jmethodID g_listSize = nullptr;
jmethodID g_listGet = nullptr;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

bool EnsureList(JNIEnv* env) {
    if (!env || !StrayCache::listClass)
        return false;
    if (!g_listSize) {
        g_listSize = env->GetMethodID(StrayCache::listClass, "size", "()I");
        ClearJni(env);
    }
    if (!g_listGet) {
        g_listGet = env->GetMethodID(StrayCache::listClass, "get", "(I)Ljava/lang/Object;");
        ClearJni(env);
    }
    return g_listSize && g_listGet;
}

float WrapAngle(float angle) {
    while (angle <= -180.0f) angle += 360.0f;
    while (angle > 180.0f) angle -= 360.0f;
    return angle;
}

bool QueryCompatible(const TargetQuery& have, const TargetQuery& need) {
    return have.range >= need.range &&
        have.fov >= need.fov &&
        (!need.ignoreFriends || have.ignoreFriends) &&
        (!need.ignoreTeams || have.ignoreTeams) &&
        (!need.ignoreInvisible || have.ignoreInvisible);
}
}

void TargetSnapshotManager::BuildForTick(const TargetQuery& query) {
    DWORD tick = GetTickCount();
    if (g_tick != 0 && tick - g_tick < 45 && QueryCompatible(g_query, query))
        return;

    bool perfDebug = RenderPerformance::Enabled();
    double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;
    g_tick = tick;
    g_query = query;
    g_candidates.clear();

    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::entityPlayerClass || !EnsureList(env))
        return;

    jobject world = Minecraft::GetTheWorld();
    jobject localPlayer = Minecraft::GetThePlayer();
    if (!world || !localPlayer) {
        if (world) env->DeleteLocalRef(world);
        if (localPlayer) env->DeleteLocalRef(localPlayer);
        return;
    }

    jobject list = World::GetLoadedEntityList(world);
    if (!list) {
        env->DeleteLocalRef(localPlayer);
        env->DeleteLocalRef(world);
        return;
    }

    double lx = Entity::GetPosX(localPlayer);
    double ly = Entity::GetPosY(localPlayer);
    double ley = ly + Entity::GetEyeHeight(localPlayer);
    double lz = Entity::GetPosZ(localPlayer);
    float localYaw = Entity::GetRotationYaw(localPlayer);
    float localPitch = Entity::GetRotationPitch(localPlayer);
    double rangeSq = (double)query.range * (double)query.range;
    jint count = env->CallIntMethod(list, g_listSize);
    ClearJni(env);
    g_candidates.reserve((size_t)count);

    env->PushLocalFrame(64);
    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(list, g_listGet, i);
        ClearJni(env);
        if (!entity)
            continue;

        bool valid = !env->IsSameObject(entity, localPlayer) &&
            env->IsInstanceOf(entity, StrayCache::entityPlayerClass) &&
            !Entity::IsDead(entity);

        TargetCandidate candidate{};
        if (valid) {
            candidate.entityId = Entity::GetEntityId(entity);
            candidate.x = Entity::GetPosX(entity);
            candidate.y = Entity::GetPosY(entity);
            candidate.z = Entity::GetPosZ(entity);
            candidate.width = Entity::GetWidth(entity);
            candidate.height = Entity::GetHeight(entity);
            if (candidate.width <= 0.01f) candidate.width = 0.6f;
            if (candidate.height <= 0.01f) candidate.height = 1.8f;
            double dx = candidate.x - lx;
            double dy = candidate.y - ly;
            double dz = candidate.z - lz;
            candidate.distanceSq = dx * dx + dy * dy + dz * dz;
            if (candidate.distanceSq > rangeSq)
                valid = false;
        }

        if (valid && query.ignoreInvisible) {
            candidate.invisible = Entity::IsInvisible(entity);
            if (candidate.invisible)
                valid = false;
        }

        if (valid) {
            candidate.name = Entity::GetName(entity);
            candidate.normalizedName = FriendsManager::Normalize(candidate.name);
            candidate.friendPlayer = FriendsManager::IsFriend(candidate.name);
            candidate.bot = AntiBotManager::Enabled() ? AntiBotManager::IsBot(entity) : false;
            if (candidate.bot)
                valid = false;
        }

        if (valid && query.ignoreFriends && candidate.friendPlayer)
            valid = false;

        if (valid && query.ignoreTeams) {
            candidate.teamPlayer = TeamsManager::IsFriendly(localPlayer, entity);
            if (candidate.teamPlayer)
                valid = false;
        }

        if (valid) {
            candidate.health = EntityLivingBase::GetHealth(entity);
            candidate.maxHealth = EntityLivingBase::GetMaxHealth(entity);
            if (candidate.maxHealth <= 0.0f) candidate.maxHealth = 20.0f;
            candidate.eyeY = candidate.y + candidate.height * 0.72;
            double dx = candidate.x - lx;
            double dy = candidate.eyeY - ley;
            double dz = candidate.z - lz;
            double flat = std::sqrt(dx * dx + dz * dz);
            float targetYaw = (float)(std::atan2(dz, dx) * 180.0 / 3.14159265358979323846) - 90.0f;
            float targetPitch = (float)(-(std::atan2(dy, flat) * 180.0 / 3.14159265358979323846));
            candidate.yawDelta = WrapAngle(targetYaw - localYaw);
            candidate.pitchDelta = WrapAngle(targetPitch - localPitch);
            candidate.angleScore = std::sqrt(candidate.yawDelta * candidate.yawDelta + candidate.pitchDelta * candidate.pitchDelta);
            if (candidate.angleScore <= query.fov * 0.5f) {
                g_candidates.push_back(candidate);
            }
        }

        env->DeleteLocalRef(entity);
        if ((i % 48) == 47)
            env->PopLocalFrame(nullptr), env->PushLocalFrame(64);
    }
    env->PopLocalFrame(nullptr);
    env->DeleteLocalRef(list);
    env->DeleteLocalRef(localPlayer);
    env->DeleteLocalRef(world);
    if (perfDebug)
        RenderPerformance::AddTargetSnapshot(RenderPerformance::NowMs() - startMs, (int)g_candidates.size());
}

bool TargetSnapshotManager::FindBest(const TargetQuery& query, TargetCandidate& out) {
    BuildForTick(query);
    bool found = false;
    double bestScore = 1e9;
    for (const TargetCandidate& candidate : g_candidates) {
        if (candidate.distanceSq > (double)query.range * (double)query.range)
            continue;
        if (candidate.angleScore > query.fov * 0.5f)
            continue;
        if (query.ignoreFriends && candidate.friendPlayer)
            continue;
        if (query.ignoreTeams && candidate.teamPlayer)
            continue;
        if (query.ignoreInvisible && candidate.invisible)
            continue;
        double score = candidate.angleScore;
        if (query.sortMode == 1)
            score = candidate.distanceSq;
        if (query.sortMode == 2)
            score = candidate.health;
        if (score < bestScore) {
            bestScore = score;
            out = candidate;
            found = true;
        }
    }
    return found;
}

const std::vector<TargetCandidate>& TargetSnapshotManager::Candidates() {
    return g_candidates;
}

jobject TargetSnapshotManager::ResolveEntity(const TargetCandidate& candidate) {
    if (candidate.normalizedName.empty())
        return nullptr;

    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::entityPlayerClass || !EnsureList(env))
        return nullptr;
    jobject world = Minecraft::GetTheWorld();
    jobject list = world ? World::GetLoadedEntityList(world) : nullptr;
    if (!list) {
        if (world) env->DeleteLocalRef(world);
        return nullptr;
    }

    jobject result = nullptr;
    jint count = env->CallIntMethod(list, g_listSize);
    ClearJni(env);
    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(list, g_listGet, i);
        ClearJni(env);
        if (!entity)
            continue;
        bool match = env->IsInstanceOf(entity, StrayCache::entityPlayerClass) &&
            FriendsManager::Normalize(Entity::GetName(entity)) == candidate.normalizedName;
        if (match) {
            result = entity;
            break;
        }
        env->DeleteLocalRef(entity);
    }
    env->DeleteLocalRef(list);
    env->DeleteLocalRef(world);
    return result;
}
