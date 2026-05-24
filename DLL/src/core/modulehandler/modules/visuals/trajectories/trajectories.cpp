#include "trajectories.h"
#include "../../../../java/java.h"
#include "../../../../managers/render_entity_snapshot_manager.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../sdk/net/minecraft/util/Vec3.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/world_render_batch.h"
#include "../../../../utilities/color_controls.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../utilities/math/math.h"
#include "imgui.h"
#include <Windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

struct PathPoint {
    double x;
    double y;
    double z;
    DWORD tick = 0;
};

struct ProjectileTrail {
    SnapshotEntityKind kind = SnapshotEntityKind::Other;
    const char* label = "";
    DWORD lastSeen = 0;
    std::deque<PathPoint> points;
};

struct TrajectoryRuntime {
    jclass blockPosClass = nullptr;
    jmethodID blockPosCtor = nullptr;
    jmethodID isAirBlock = nullptr;
    jfieldID hitVecField = nullptr;
    bool attempted = false;
};

static TrajectoryRuntime g_runtime;
static std::unordered_map<int, ProjectileTrail> g_projectileTrails;

static std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

static void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

static jmethodID FindMethod(JNIEnv* env, jclass clazz, const char* const* names, int nameCount,
                            const char* const* sigs, int sigCount) {
    for (int i = 0; i < nameCount; ++i) {
        for (int s = 0; s < sigCount; ++s) {
            jmethodID method = MappingResolver::Method(env, clazz, { names[i] }, sigs[s]);
            if (method) return method;
        }
    }
    return nullptr;
}

static bool EnsureRuntime(JNIEnv* env, jobject world) {
    if (!env || !world) return false;
    if (g_runtime.blockPosClass && g_runtime.blockPosCtor && g_runtime.isAirBlock)
        return true;
    if (g_runtime.attempted)
        return false;

    g_runtime.attempted = true;
    jclass blockPosLocal = MappingResolver::ResolveClass(env, McClassId::BlockPos);
    if (!blockPosLocal) return false;

    g_runtime.blockPosCtor = env->GetMethodID(blockPosLocal, "<init>", "(III)V");
    ClearJni(env);
    if (!g_runtime.blockPosCtor) {
        return false;
    }

    jclass worldClass = env->GetObjectClass(world);
    const char* names[] = { "d", "func_175623_d", "isAirBlock" };
    const char* sigs[] = { "(Lcj;)Z", "(Lnet/minecraft/util/BlockPos;)Z" };
    g_runtime.isAirBlock = FindMethod(env, worldClass, names, IM_ARRAYSIZE(names), sigs, IM_ARRAYSIZE(sigs));
    if (worldClass) env->DeleteLocalRef(worldClass);
    if (!g_runtime.isAirBlock) {
        return false;
    }

    g_runtime.blockPosClass = (jclass)env->NewGlobalRef(blockPosLocal);
    return g_runtime.blockPosClass != nullptr;
}

static bool IsAirAt(const RenderFrameContext& context, double x, double y, double z) {
    if (!EnsureRuntime(context.env, context.world))
        return true;

    jobject pos = context.env->NewObject(g_runtime.blockPosClass, g_runtime.blockPosCtor,
        (int)std::floor(x), (int)std::floor(y), (int)std::floor(z));
    if (!pos || context.env->ExceptionCheck()) {
        ClearJni(context.env);
        return true;
    }

    bool air = context.env->CallBooleanMethod(context.world, g_runtime.isAirBlock, pos) == JNI_TRUE;
    context.env->DeleteLocalRef(pos);
    ClearJni(context.env);
    return air;
}

static bool ProjectileAllowed(SnapshotEntityKind kind, bool bow, bool pearl, bool fireball, bool throwables, bool fishingRods) {
    if (kind == SnapshotEntityKind::Arrow)
        return bow;
    if (kind == SnapshotEntityKind::Pearl)
        return pearl;
    if (kind == SnapshotEntityKind::Fireball)
        return fireball;
    if (kind == SnapshotEntityKind::FishHook)
        return fishingRods;
    if (kind == SnapshotEntityKind::Snowball || kind == SnapshotEntityKind::Egg ||
        kind == SnapshotEntityKind::Potion || kind == SnapshotEntityKind::ExpBottle ||
        kind == SnapshotEntityKind::WitherSkull || kind == SnapshotEntityKind::Throwable)
        return throwables;
    return false;
}

static void AddSegment(WorldRenderBatch& batch, const RenderFrameContext& context,
                       const PathPoint& a, const PathPoint& b, WorldColor color, float thickness) {
    batch.AddDepthLine({ a.x - context.originX, a.y - context.originY, a.z - context.originZ },
        { b.x - context.originX, b.y - context.originY, b.z - context.originZ },
        WorldColor{ 0, 0, 0, (unsigned char)(color.a > 80 ? 120 : color.a) }, thickness + 2.0f);
    batch.AddDepthLine({ a.x - context.originX, a.y - context.originY, a.z - context.originZ },
        { b.x - context.originX, b.y - context.originY, b.z - context.originZ },
        color, thickness);
}

static double DistSq(const PathPoint& a, const PathPoint& b) {
    double dx = a.x - b.x;
    double dy = a.y - b.y;
    double dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

static double Distance(const PathPoint& a, const PathPoint& b) {
    return std::sqrt(DistSq(a, b));
}

static PathPoint LerpPoint(const PathPoint& a, const PathPoint& b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return {
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t,
        b.tick
    };
}

static bool DrawCappedPath(WorldRenderBatch& batch,
                           const RenderFrameContext& context,
                           const std::vector<PathPoint>& points,
                           double maxDistance,
                           WorldColor color,
                           float thickness,
                           PathPoint& visibleEnd) {
    if (points.size() < 2)
        return false;

    visibleEnd = points.front();
    double remaining = (std::max)(0.25, maxDistance);
    for (size_t i = 1; i < points.size(); ++i) {
        const PathPoint& a = points[i - 1];
        const PathPoint& b = points[i];
        double length = Distance(a, b);
        if (length <= 0.0001)
            continue;

        if (length > remaining) {
            PathPoint clipped = LerpPoint(a, b, remaining / length);
            AddSegment(batch, context, a, clipped, color, thickness);
            visibleEnd = clipped;
            return false;
        }

        AddSegment(batch, context, a, b, color, thickness);
        visibleEnd = b;
        remaining -= length;
    }

    return true;
}

static bool FindCollisionPoint(const RenderFrameContext& context,
                               double x, double y, double z,
                               double nextX, double nextY, double nextZ,
                               PathPoint& hit, DWORD tick) {
    if (context.env && context.world) {
        jobject start = Vec3::New(x, y, z);
        jobject end = Vec3::New(nextX, nextY, nextZ);
        jobject mop = (start && end) ? World::RayTraceBlocks(context.world, start, end, false, true, false) : nullptr;
        if (start) context.env->DeleteLocalRef(start);
        if (end) context.env->DeleteLocalRef(end);

        if (mop) {
            if (!g_runtime.hitVecField) {
                jclass cls = context.env->GetObjectClass(mop);
                const char* names[] = { "field_72307_f", "hitVec", "f" };
                const char* sigs[] = { "Laui;", "Lnet/minecraft/util/Vec3;" };
                for (const char* name : names) {
                    for (const char* sig : sigs) {
                        g_runtime.hitVecField = MappingResolver::Field(context.env, cls, { name }, sig);
                        if (g_runtime.hitVecField)
                            break;
                    }
                    if (g_runtime.hitVecField)
                        break;
                }
                if (cls) context.env->DeleteLocalRef(cls);
            }

            jobject hitVec = g_runtime.hitVecField ? context.env->GetObjectField(mop, g_runtime.hitVecField) : nullptr;
            ClearJni(context.env);
            if (hitVec) {
                hit = { Vec3::GetX(hitVec), Vec3::GetY(hitVec), Vec3::GetZ(hitVec), tick };
                context.env->DeleteLocalRef(hitVec);
                context.env->DeleteLocalRef(mop);
                return true;
            }
            context.env->DeleteLocalRef(mop);
            hit = { nextX, nextY, nextZ, tick };
            return true;
        }
    }

    double dx = nextX - x;
    double dy = nextY - y;
    double dz = nextZ - z;
    double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    int steps = std::clamp((int)std::ceil(distance / 0.20), 1, 24);
    for (int i = 1; i <= steps; ++i) {
        double t = (double)i / (double)steps;
        double sx = x + dx * t;
        double sy = y + dy * t;
        double sz = z + dz * t;
        if (!IsAirAt(context, sx, sy, sz)) {
            hit = { sx, sy, sz, tick };
            return true;
        }
    }
    return false;
}

static void PruneTrail(ProjectileTrail& trail, DWORD now, DWORD lifetime) {
    while (!trail.points.empty() && now - trail.points.front().tick > lifetime)
        trail.points.pop_front();
    constexpr size_t kMaxTrailPoints = 96;
    while (trail.points.size() > kMaxTrailPoints)
        trail.points.pop_front();
}

static int FallbackProjectileKey(const EntitySnapshot& entity) {
    int x = (int)std::floor(entity.x * 8.0);
    int y = (int)std::floor(entity.y * 8.0);
    int z = (int)std::floor(entity.z * 8.0);
    int kind = (int)entity.kind;
    return -((kind * 73856093) ^ (x * 19349663) ^ (y * 83492791) ^ z);
}

void Trajectories::OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) {
    if (!context.valid || !context.localPlayer)
        return;

    DWORD now = GetTickCount();
    DWORD historyLifetime = (DWORD)std::clamp(m_historyMs, 250, 8000);
    if (m_projectileHistory) {
        const auto& projectiles = RenderEntitySnapshotManager::Projectiles();
        for (const EntitySnapshot& projectile : projectiles) {
            if (!ProjectileAllowed(projectile.kind, m_bow, m_pearl, m_fireballHistory, m_throwables, m_fishingRods))
                continue;

            int key = projectile.entityId != 0 ? projectile.entityId : FallbackProjectileKey(projectile);
            ProjectileTrail& trail = g_projectileTrails[key];
            trail.kind = projectile.kind;
            trail.label = projectile.projectileLabel;
            trail.lastSeen = now;
            PathPoint point{ projectile.x, projectile.y + (double)projectile.height * 0.5, projectile.z, now };
            if (trail.points.empty() || DistSq(trail.points.back(), point) > 0.0025)
                trail.points.push_back(point);
            PruneTrail(trail, now, historyLifetime);
        }

        for (auto it = g_projectileTrails.begin(); it != g_projectileTrails.end();) {
            PruneTrail(it->second, now, historyLifetime);
            if (it->second.points.size() < 2 || now - it->second.lastSeen > historyLifetime + 350) {
                it = g_projectileTrails.erase(it);
                continue;
            }

            const auto& points = it->second.points;
            for (size_t i = 1; i < points.size(); ++i) {
                DWORD age = now - points[i].tick;
                float fade = 1.0f - std::clamp((float)age / (float)historyLifetime, 0.0f, 1.0f);
                unsigned char alpha = (unsigned char)std::clamp((int)((float)m_color[3] * fade), 20, 255);
                WorldColor color{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], alpha };
                AddSegment(batch, context, points[i - 1], points[i], color, (std::max)(0.6f, m_thickness * 0.82f));
            }
            ++it;
        }
    } else if (!g_projectileTrails.empty()) {
        g_projectileTrails.clear();
    }

    HotbarCache::Refresh(false);
    const HotbarSlotInfo& held = HotbarCache::Slot(HotbarCache::CurrentSlot());
    bool isPearl = held.pearl;
    bool isBow = held.bow;
    bool isThrowable = held.snowball || held.egg || held.potion || held.expBottle;
    if ((!m_pearl || !isPearl) && (!m_bow || !isBow) && (!m_throwables || !isThrowable))
        return;

    float yawRad = Math::DegToRad(context.localYaw);
    float pitchRad = Math::DegToRad(context.localPitch);
    double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    double dirY = -std::sin(pitchRad);
    double dirZ = std::cos(yawRad) * std::cos(pitchRad);
    double x = context.localX + dirX * 0.18;
    double y = context.localEyeY - 0.10;
    double z = context.localZ + dirZ * 0.18;
    double speed = isBow ? (3.0 * std::clamp(m_bowPower, 0.2f, 1.0f)) : 1.50;
    if (held.potion || held.expBottle)
        speed = 0.50;
    double gravity = isBow ? 0.050 : (held.potion || held.expBottle ? 0.050 : 0.030);
    double drag = 0.99;
    double mx = dirX * speed;
    double my = dirY * speed;
    double mz = dirZ * speed;

    std::vector<PathPoint> worldPoints;
    std::vector<WorldVec3> points;
    worldPoints.reserve((size_t)m_ticks);
    points.reserve((size_t)m_ticks);
    for (int i = 0; i < m_ticks; ++i) {
        worldPoints.push_back({ x, y, z, now });
        points.push_back({ x - context.originX, y - context.originY, z - context.originZ });

        double nextX = x + mx;
        double nextY = y + my;
        double nextZ = z + mz;
        PathPoint hit{};
        if (m_collision && FindCollisionPoint(context, x, y, z, nextX, nextY, nextZ, hit, now)) {
            worldPoints.push_back(hit);
            points.push_back({ hit.x - context.originX, hit.y - context.originY, hit.z - context.originZ });
            break;
        }

        x = nextX; y = nextY; z = nextZ;
        mx *= drag; my = my * drag - gravity; mz *= drag;
        if (y < 0.0) break;
    }
    if (points.size() < 2)
        return;

    PathPoint visibleEnd{};
    bool fullPathVisible = DrawCappedPath(batch, context, worldPoints, m_previewDistance,
        WorldColor{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], (unsigned char)m_color[3] },
        m_thickness, visibleEnd);

    if (m_landingMarker && fullPathVisible) {
        WorldVec3 p{ visibleEnd.x - context.originX, visibleEnd.y - context.originY, visibleEnd.z - context.originZ };
        double r = 0.18;
        WorldColor c{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], 210 };
        batch.AddDepthLine({ p.x - r, p.y, p.z }, { p.x + r, p.y, p.z }, c, 1.5f);
        batch.AddDepthLine({ p.x, p.y, p.z - r }, { p.x, p.y, p.z + r }, c, 1.5f);
        batch.AddDepthLine({ p.x, p.y - r, p.z }, { p.x, p.y + r, p.z }, c, 1.5f);
    }
}

void Trajectories::OnWorldRender(const RenderFrameContext& context) {
    WorldRenderBatch localBatch;
    localBatch.Begin(context.model, context.projection);
    OnWorldRender(context, localBatch);
    localBatch.Flush();
}

void Trajectories::OnWorldRender() {
}

void Trajectories::ContributeSnapshotOptions(RenderSnapshotOptions& options) const {
    if (!IsEnabled() || !m_projectileHistory)
        return;
    options.projectiles = true;
    options.projectileMotion = true;
}

void Trajectories::DrawSettings() {
    ImGui::Checkbox("Bow", &m_bow);
    ImGui::Checkbox("Ender Pearl", &m_pearl);
    ImGui::Checkbox("Fireball History", &m_fireballHistory);
    ImGui::Checkbox("Throwables", &m_throwables);
    ImGui::Checkbox("Fishing Rods", &m_fishingRods);
    ImGui::Checkbox("Projectile History", &m_projectileHistory);
    ImGui::Checkbox("Landing Marker", &m_landingMarker);
    ImGui::Checkbox("Stop On Blocks", &m_collision);
    ImGui::SliderInt("Simulation Ticks", &m_ticks, 20, 140);
    ImGui::SliderInt("History Lifetime", &m_historyMs, 250, 8000, "%d ms");
    ImGui::SliderFloat("Bow Power", &m_bowPower, 0.2f, 1.0f, "%.2f");
    ImGui::SliderFloat("Preview Length", &m_previewDistance, 3.0f, 35.0f, "%.1f blocks");
    ImGui::SliderFloat("Thickness", &m_thickness, 0.6f, 5.0f, "%.1f");
    ColorControls::ColorControl4("Color", m_color);
}

nlohmann::json Trajectories::SaveSettings() const {
    return {
        {"bow", m_bow}, {"pearl", m_pearl}, {"fireballHistory", m_fireballHistory},
        {"throwables", m_throwables}, {"fishingRods", m_fishingRods},
        {"projectileHistory", m_projectileHistory}, {"landingMarker", m_landingMarker},
        {"collision", m_collision}, {"ticks", m_ticks}, {"historyMs", m_historyMs},
        {"bowPower", m_bowPower}, {"previewDistance", m_previewDistance}, {"thickness", m_thickness},
        {"color", {m_color[0], m_color[1], m_color[2], m_color[3]}}
    };
}

void Trajectories::LoadSettings(const nlohmann::json& settings) {
    m_bow = settings.value("bow", m_bow);
    m_pearl = settings.value("pearl", m_pearl);
    m_fireballHistory = settings.value("fireballHistory", m_fireballHistory);
    m_throwables = settings.value("throwables", m_throwables);
    m_fishingRods = settings.value("fishingRods", m_fishingRods);
    m_projectileHistory = settings.value("projectileHistory", m_projectileHistory);
    m_landingMarker = settings.value("landingMarker", m_landingMarker);
    m_collision = settings.value("collision", m_collision);
    m_ticks = std::clamp(settings.value("ticks", m_ticks), 20, 140);
    m_historyMs = std::clamp(settings.value("historyMs", m_historyMs), 250, 8000);
    m_bowPower = std::clamp(settings.value("bowPower", m_bowPower), 0.2f, 1.0f);
    m_previewDistance = std::clamp(settings.value("previewDistance", m_previewDistance), 3.0f, 35.0f);
    m_thickness = std::clamp(settings.value("thickness", m_thickness), 0.6f, 5.0f);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_color[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
}
