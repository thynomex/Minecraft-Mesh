#include "player_render_cache_manager.h"
#include "../rendering/render_performance.h"
#include <algorithm>
#include <cmath>

namespace {
std::vector<PlayerRenderEntry> g_entries;
int g_frameId = -1;
PlayerRenderCacheOptions g_options{};

double Interpolate(double last, double current, float partial) {
    if (std::fabs(last) < 0.00001 && std::fabs(current) > 0.00001)
        return current;
    return last + (current - last) * (double)partial;
}

float WrapAngle(float angle) {
    while (angle <= -180.0f) angle += 360.0f;
    while (angle > 180.0f) angle -= 360.0f;
    return angle;
}

bool Covers(const PlayerRenderCacheOptions& have, const PlayerRenderCacheOptions& need) {
    return (!need.needProjectedBox || have.needProjectedBox) &&
        (!need.needNametagAnchor || have.needNametagAnchor) &&
        (!need.needPointerAngles || have.needPointerAngles) &&
        (!need.needRadarCoords || have.needRadarCoords) &&
        (!need.needHealth || have.needHealth) &&
        (!need.needHurtTime || have.needHurtTime);
}
}

void PlayerRenderCacheManager::Build(const RenderFrameContext& context, const PlayerRenderCacheOptions& options) {
    if (g_frameId == context.frameId && Covers(g_options, options))
        return;

    bool perfDebug = RenderPerformance::Enabled();
    double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;
    g_frameId = context.frameId;
    g_options = options;
    g_entries.clear();

    if (!context.valid)
        return;

    RenderEntitySnapshotManager::Build(context);
    const auto& players = RenderEntitySnapshotManager::Players();
    g_entries.reserve(players.size());

    float yawRad = context.localYaw * 3.14159265358979323846f / 180.0f;
    double rightX = std::cos(yawRad);
    double rightZ = std::sin(yawRad);
    double forwardX = -std::sin(yawRad);
    double forwardZ = std::cos(yawRad);

    for (const EntitySnapshot& entity : players) {
        PlayerRenderEntry entry{};
        entry.source = &entity;
        entry.name = entity.name;
        entry.friendPlayer = entity.friendPlayer;
        entry.teamPlayer = entity.teamPlayer;
        entry.markedTarget = entity.markedTarget;
        entry.bot = entity.bot;
        entry.dead = entity.dead;
        entry.dx = entity.x - context.localX;
        entry.dy = entity.y - context.localY;
        entry.dz = entity.z - context.localZ;
        entry.distanceSq = entry.dx * entry.dx + entry.dy * entry.dy + entry.dz * entry.dz;
        entry.renderX = Interpolate(entity.lastX, entity.x, context.partialTicks) - context.originX;
        entry.renderY = Interpolate(entity.lastY, entity.y, context.partialTicks) - context.originY;
        entry.renderZ = Interpolate(entity.lastZ, entity.z, context.partialTicks) - context.originZ;
        entry.width = entity.width <= 0.01f ? 0.6f : entity.width;
        entry.height = entity.height <= 0.01f ? 1.8f : entity.height;
        entry.health = entity.health;
        entry.maxHealth = entity.maxHealth;
        entry.hurtTime = entity.hurtTime;

        if (options.needProjectedBox)
            entry.hasProjectedBox = ProjectionHelper::ProjectEntityBounds(context, entry.renderX, entry.renderY, entry.renderZ,
                entry.width, entry.height, entry.box);
        if (options.needNametagAnchor)
            entry.hasNametagAnchor = ProjectionHelper::ProjectPoint(context, entry.renderX, entry.renderY + entry.height + 0.45, entry.renderZ,
                entry.nametagAnchor);
        if (options.needPointerAngles) {
            float targetYaw = (float)(std::atan2(entry.dz, entry.dx) * 180.0 / 3.14159265358979323846) - 90.0f;
            entry.pointerDelta = WrapAngle(targetYaw - context.localYaw);
        }
        if (options.needRadarCoords) {
            entry.radarX = (float)(-(entry.dx * rightX + entry.dz * rightZ));
            entry.radarY = (float)(-(entry.dx * forwardX + entry.dz * forwardZ));
        }

        g_entries.push_back(entry);
    }
    if (perfDebug)
        RenderPerformance::AddPlayerCache(RenderPerformance::NowMs() - startMs, (int)g_entries.size());
}

const std::vector<PlayerRenderEntry>& PlayerRenderCacheManager::Entries() {
    return g_entries;
}

int PlayerRenderCacheManager::FrameId() {
    return g_frameId;
}
