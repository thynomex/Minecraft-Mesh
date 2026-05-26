#include "silentaim.h"
#include "../../../../java/java.h"
#include "../../../../managers/silent_attack_manager.h"
#include "../../../../managers/silent_rotation_manager.h"
#include "../../../../managers/target_manager.h"
#include "../../../../managers/target_snapshot_manager.h"
#include "../../../../rendering/projection_helper.h"
#include "../../../../rendering/render_context.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/util/Vec3.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../utilities/item_utils.h"
#include "imgui.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#undef min
#undef max
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr double kPi = 3.14159265358979323846;

float Wrap(float angle) {
    while (angle <= -180.0f) angle += 360.0f;
    while (angle > 180.0f) angle -= 360.0f;
    return angle;
}

float AngleDistance(float yawDelta, float pitchDelta) {
    return std::sqrt(yawDelta * yawDelta + pitchDelta * pitchDelta);
}

double DistanceSq(double ax, double ay, double az, double bx, double by, double bz) {
    double dx = ax - bx;
    double dy = ay - by;
    double dz = az - bz;
    return dx * dx + dy * dy + dz * dz;
}

double ClampDouble(double value, double minValue, double maxValue) {
    return value < minValue ? minValue : (value > maxValue ? maxValue : value);
}

struct AimVec3 {
    double x;
    double y;
    double z;
};

AimVec3 LookVector(float yaw, float pitch) {
    double yawRad = yaw * kPi / 180.0;
    double pitchRad = pitch * kPi / 180.0;
    double cp = std::cos(pitchRad);
    return {
        -std::sin(yawRad) * cp,
        -std::sin(pitchRad),
        std::cos(yawRad) * cp
    };
}

double Dot(const AimVec3& a, const AimVec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float SmoothAngle(float current, float target, float smoothness) {
    float delta = Wrap(target - current);
    smoothness = std::clamp(smoothness, 0.0f, 0.95f);
    return current + delta * (1.0f - smoothness);
}
}

void SilentAim::OnEnable() {
    m_rng.seed((unsigned int)GetTickCount());
    m_hasAimPoint = false;
    m_hasStableAimPoint = false;
    m_targetEntityId = 0;
    m_targetName.clear();
    m_lastRandomPointSwap = std::chrono::steady_clock::now();
}

void SilentAim::OnDisable() {
    SilentRotationManager::Disable();
    SilentAttackManager::ClearTarget();
    m_hasAimPoint = false;
    m_hasStableAimPoint = false;
    m_targetEntityId = 0;
}

void SilentAim::FillAngles(double sx, double sy, double sz, float localYaw, float localPitch, AimPoint& point) const {
    double dx = point.x - sx;
    double dy = point.y - sy;
    double dz = point.z - sz;
    double flat = std::sqrt(dx * dx + dz * dz);
    point.yaw = (float)(std::atan2(dz, dx) * 180.0 / kPi) - 90.0f;
    point.pitch = (float)(-(std::atan2(dy, flat) * 180.0 / kPi));
    point.yawDelta = Wrap(point.yaw - localYaw);
    point.pitchDelta = Wrap(point.pitch - localPitch);
    point.angle = AngleDistance(point.yawDelta, point.pitchDelta);
}

bool SilentAim::IsPointVisible(jobject world, double sx, double sy, double sz, AimPoint& point) {
    if (!world)
        return !m_visibleOnly || m_allowObstructed;
    JNIEnv* env = Java::GetEnv();
    if (!env)
        return !m_visibleOnly || m_allowObstructed;

    jobject start = Vec3::New(sx, sy, sz);
    jobject end = Vec3::New(point.x, point.y, point.z);
    jobject hit = (start && end) ? World::RayTraceBlocks(world, start, end, false, true, false) : nullptr;
    bool visible = hit == nullptr;
    if (hit) env->DeleteLocalRef(hit);
    if (start) env->DeleteLocalRef(start);
    if (end) env->DeleteLocalRef(end);
    point.visible = visible;
    return visible || !m_visibleOnly || m_allowObstructed;
}

bool SilentAim::SelectAimPoint(jobject world, jobject localPlayer, AimPoint& out) {
    if (!localPlayer)
        return false;

    TargetQuery query{};
    query.range = m_range;
    query.fov = 180.0f;
    query.ignoreFriends = m_ignoreFriends;
    query.ignoreTeams = m_ignoreTeams;
    query.ignoreInvisible = m_ignoreInvisible;
    query.sortMode = m_targetMode == 1 ? 1 : (m_targetMode == 2 ? 2 : 0);
    TargetSnapshotManager::BuildForTick(query);

    const auto& candidates = TargetSnapshotManager::Candidates();
    if (candidates.empty())
        return false;

    double sx = Entity::GetPosX(localPlayer);
    double sy = Entity::GetPosY(localPlayer) + Entity::GetEyeHeight(localPlayer);
    double sz = Entity::GetPosZ(localPlayer);
    float localYaw = Entity::GetRotationYaw(localPlayer);
    float localPitch = Entity::GetRotationPitch(localPlayer);
    AimVec3 look = LookVector(localYaw, localPitch);

    bool found = false;
    double bestScore = 1e18;
    AimPoint bestPoint{};
    int bestEntityId = 0;
    std::string bestName;

    for (const TargetCandidate& candidate : candidates) {
        if (candidate.distanceSq > (double)m_range * (double)m_range)
            continue;
        if (candidate.angleScore > m_fov * 0.5f)
            continue;
        if (m_ignoreFriends && candidate.friendPlayer)
            continue;
        if (m_ignoreTeams && candidate.teamPlayer)
            continue;
        if (m_ignoreInvisible && candidate.invisible)
            continue;

        double halfW = std::max(0.30f, candidate.width * 0.50f) + 0.10;
        double baseX = candidate.x;
        double baseY = candidate.y;
        double baseZ = candidate.z;
        double h = std::max(1.2f, candidate.height);
        std::vector<AimPoint> points;
        points.reserve(210);

        if (m_aimPointMode == 1) {
            const double xs[] = { -0.50, 0.0, 0.50 };
            const double ys[] = { 0.82, 0.88, 0.94 };
            for (double yf : ys) {
                for (double xf : xs) {
                    for (double zf : xs)
                        points.push_back({ baseX + xf * halfW, baseY + h * yf, baseZ + zf * halfW, false });
                }
            }
        } else if (m_aimPointMode == 2) {
            const double xs[] = { -0.55, 0.0, 0.55 };
            const double ys[] = { 0.56, 0.66, 0.74 };
            for (double yf : ys) {
                for (double xf : xs) {
                    for (double zf : xs)
                        points.push_back({ baseX + xf * halfW, baseY + h * yf, baseZ + zf * halfW, false });
                }
            }
        } else {
            const double xs[] = { -0.82, -0.42, 0.0, 0.42, 0.82 };
            const double ys[] = { 0.10, 0.22, 0.36, 0.50, 0.64, 0.76, 0.86, 0.94 };
            for (double yf : ys) {
                for (double xf : xs) {
                    for (double zf : xs)
                        points.push_back({ baseX + xf * halfW, baseY + h * yf, baseZ + zf * halfW, false });
                }
            }
        }

        double centerX = baseX;
        double centerY = baseY + h * 0.62;
        double centerZ = baseZ;
        double rayT = Dot({ centerX - sx, centerY - sy, centerZ - sz }, look);
        rayT = ClampDouble(rayT, 0.0, (double)m_range);
        points.push_back({
            ClampDouble(sx + look.x * rayT, baseX - halfW, baseX + halfW),
            ClampDouble(sy + look.y * rayT, baseY + h * 0.08, baseY + h * 0.96),
            ClampDouble(sz + look.z * rayT, baseZ - halfW, baseZ + halfW),
            false
        });

        std::vector<AimPoint> ranked;
        ranked.reserve(points.size());
        for (AimPoint& point : points) {
            FillAngles(sx, sy, sz, localYaw, localPitch, point);
            if (point.angle > m_fov * 0.5f)
                continue;
            if (DistanceSq(sx, sy, sz, point.x, point.y, point.z) > ((double)m_range + 0.12) * ((double)m_range + 0.12))
                continue;
            ranked.push_back(point);
        }
        if (ranked.empty())
            continue;

        auto pointScore = [&](const AimPoint& point) {
            double relX = (point.x - baseX) / halfW;
            double relZ = (point.z - baseZ) / halfW;
            double heightNorm = ClampDouble((point.y - baseY) / h, 0.0, 1.0);
            double edgePenalty = std::sqrt(relX * relX + relZ * relZ) * 0.045;
            double upperBias = heightNorm >= 0.82 ? 0.12 : (heightNorm >= 0.68 ? 0.055 : 0.0);
            return point.angle + edgePenalty - upperBias;
        };

        std::sort(ranked.begin(), ranked.end(), [&](const AimPoint& a, const AimPoint& b) {
            return pointScore(a) < pointScore(b);
        });

        std::vector<AimPoint> valid;
        valid.reserve(12);
        size_t visibleChecks = m_visibleOnly ? std::min<size_t>(ranked.size(), 14) : ranked.size();
        for (size_t i = 0; i < visibleChecks; ++i) {
            AimPoint point = ranked[i];
            if (!IsPointVisible(world, sx, sy, sz, point))
                continue;
            valid.push_back(point);
            if (valid.size() >= 6)
                break;
        }
        if (valid.empty() && (!m_visibleOnly || m_allowObstructed))
            valid.push_back(ranked.front());
        if (valid.empty())
            continue;

        AimPoint selected = valid.front();
        if (m_aimPointMode == 3 && valid.size() > 1) {
            std::sort(valid.begin(), valid.end(), [&](const AimPoint& a, const AimPoint& b) {
                return pointScore(a) < pointScore(b);
            });
            auto now = std::chrono::steady_clock::now();
            bool newTarget = candidate.entityId != m_targetEntityId || candidate.name != m_targetName;
            if (newTarget || std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastRandomPointSwap).count() > 160) {
                std::uniform_int_distribution<int> pick(0, (int)std::min<size_t>(valid.size(), 3) - 1);
                m_randomPointIndex = pick(m_rng);
                m_lastRandomPointSwap = now;
            }
            m_randomPointIndex = std::clamp(m_randomPointIndex, 0, (int)valid.size() - 1);
            selected = valid[(size_t)m_randomPointIndex];
        } else {
            for (const AimPoint& point : valid) {
                if (pointScore(point) < pointScore(selected))
                    selected = point;
            }
        }

        double score = selected.angle;
        if (m_targetMode == 1)
            score = candidate.distanceSq + selected.angle * 0.01;
        else if (m_targetMode == 2)
            score = candidate.health * 100.0 + std::sqrt(candidate.distanceSq) + selected.angle * 0.05;
        else if (m_targetMode == 3)
            score = (TargetManager::IsMarkedTarget(candidate.name) ? -100000.0 : 0.0) + selected.angle;

        if (score < bestScore) {
            bestScore = score;
            bestPoint = selected;
            bestEntityId = candidate.entityId;
            bestName = candidate.name;
            found = true;
        }
    }

    if (!found)
        return false;

    bool sameTarget = bestEntityId != 0 && bestEntityId == m_targetEntityId && m_hasStableAimPoint;
    if (sameTarget) {
        double blend = bestPoint.angle < 3.0f ? 0.55 : 0.32;
        bestPoint.x = m_stableAimX * blend + bestPoint.x * (1.0 - blend);
        bestPoint.y = m_stableAimY * blend + bestPoint.y * (1.0 - blend);
        bestPoint.z = m_stableAimZ * blend + bestPoint.z * (1.0 - blend);
        FillAngles(sx, sy, sz, localYaw, localPitch, bestPoint);
    }

    if (m_randomization > 0.0f) {
        std::uniform_real_distribution<float> noise(-m_randomization, m_randomization);
        bestPoint.yaw += noise(m_rng);
        bestPoint.pitch = std::clamp(bestPoint.pitch + noise(m_rng) * 0.5f, -90.0f, 90.0f);
    }

    float smoothYaw = SilentRotationManager::IsActive() ? SilentRotationManager::ServerYaw() : localYaw;
    float smoothPitch = SilentRotationManager::IsActive() ? SilentRotationManager::ServerPitch() : localPitch;
    bestPoint.yaw = SmoothAngle(smoothYaw, bestPoint.yaw, m_smoothness);
    bestPoint.pitch = SmoothAngle(smoothPitch, bestPoint.pitch, m_smoothness);

    out = bestPoint;
    m_stableAimX = bestPoint.x;
    m_stableAimY = bestPoint.y;
    m_stableAimZ = bestPoint.z;
    m_hasStableAimPoint = true;
    m_targetEntityId = bestEntityId;
    m_targetName = bestName;
    return true;
}

void SilentAim::OnUpdate() {
    bool mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool pendingClick = SilentAttackManager::HasPendingClick();
    if (m_weaponOnly) {
        const HotbarSlotInfo& held = HotbarCache::Slot(HotbarCache::CurrentSlot());
        if (!held.sword && !held.axe) {
            SilentRotationManager::Disable();
            SilentAttackManager::ClearTarget();
            m_hasAimPoint = false;
            return;
        }
    }

    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    jobject world = Minecraft::GetTheWorld();
    if (!env || !player || !world) {
        if (player && env) env->DeleteLocalRef(player);
        if (world && env) env->DeleteLocalRef(world);
        SilentRotationManager::Disable();
        SilentAttackManager::ClearTarget();
        m_hasAimPoint = false;
        return;
    }

    AimPoint point{};
    if (SelectAimPoint(world, player, point)) {
        SilentAttackManager::SetTarget(m_targetEntityId, m_targetName, point.x, point.y, point.z);
        if (m_mousePressed && !mouseDown && !pendingClick) {
            SilentRotationManager::Disable();
            m_hasAimPoint = false;
            m_hasStableAimPoint = false;
            env->DeleteLocalRef(world);
            env->DeleteLocalRef(player);
            return;
        }

        SilentRotationManager::SetActive(point.yaw, point.pitch, m_moveFix, m_visualHead);
        m_aimX = point.x;
        m_aimY = point.y;
        m_aimZ = point.z;
        m_hasAimPoint = true;
        m_lastAimPointUpdate = std::chrono::steady_clock::now();
    } else {
        SilentRotationManager::Disable();
        SilentAttackManager::ClearTarget();
        m_hasAimPoint = false;
        m_hasStableAimPoint = false;
    }

    env->DeleteLocalRef(world);
    env->DeleteLocalRef(player);
}

void SilentAim::OnRender(const RenderFrameContext& context) {
    if (!m_indicator || !m_hasAimPoint || !context.valid)
        return;
    auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastAimPointUpdate).count() > 250)
        return;

    ImVec2 target;
    if (!ProjectionHelper::ProjectPoint(context, m_aimX - context.originX, m_aimY - context.originY, m_aimZ - context.originZ, target))
        return;

    ImGuiIO& io = ImGui::GetIO();
    ImVec2 crosshair(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImU32 color = IM_COL32(m_lineR, m_lineG, m_lineB, m_lineA);
    draw->AddLine(ImVec2(crosshair.x + 1.0f, crosshair.y + 1.0f), ImVec2(target.x + 1.0f, target.y + 1.0f),
        IM_COL32(0, 0, 0, std::clamp(m_lineA + 35, 0, 230)), 2.2f);
    draw->AddLine(crosshair, target, color, 1.6f);
    if (m_indicatorMarker) {
        draw->AddCircleFilled(target, 4.6f, IM_COL32(m_lineR, m_lineG, m_lineB, 45), 18);
        draw->AddCircle(target, 5.0f, color, 18, 1.4f);
    }
}

void SilentAim::DrawSettings() {
    const char* targetModes[] = { "Crosshair", "Nearest", "Lowest Health", "Marked First" };
    const char* pointModes[] = { "Best Visible", "Head", "Chest", "Randomized Multipoint" };
    ImGui::TextWrapped("Spoofs server rotations, keeps your camera untouched, and routes clicks through the silent target.");
    ImGui::Spacing();
    ImGui::Combo("Target Mode", &m_targetMode, targetModes, IM_ARRAYSIZE(targetModes));
    ImGui::Combo("Aim Point", &m_aimPointMode, pointModes, IM_ARRAYSIZE(pointModes));
    ImGui::SliderFloat("Range", &m_range, 2.0f, 8.0f, "%.1f");
    ImGui::SliderFloat("FOV", &m_fov, 20.0f, 180.0f, "%.0f");
    ImGui::SliderFloat("Aim Smoothness", &m_smoothness, 0.0f, 0.95f, "%.2f");
    ImGui::SliderFloat("Randomization", &m_randomization, 0.0f, 1.0f, "%.2f");
    ImGui::Separator();
    ImGui::Checkbox("Mouse Pressed", &m_mousePressed);
    ImGui::Checkbox("Weapon Only", &m_weaponOnly);
    ImGui::Checkbox("Ignore Teams", &m_ignoreTeams);
    ImGui::Checkbox("Ignore Friends", &m_ignoreFriends);
    ImGui::Checkbox("Ignore Invisible", &m_ignoreInvisible);
    ImGui::Checkbox("Visible Only", &m_visibleOnly);
    if (m_visibleOnly)
        ImGui::Checkbox("Allow Obstructed Fallback", &m_allowObstructed);
    ImGui::Separator();
    ImGui::Checkbox("MoveFix", &m_moveFix);
    ImGui::Checkbox("3rd Person Head", &m_visualHead);
    ImGui::Checkbox("Aim Indicator", &m_indicator);
    if (m_indicator) {
        ImGui::Checkbox("Indicator Marker", &m_indicatorMarker);
        ImGui::SliderInt("Line Red", &m_lineR, 0, 255);
        ImGui::SliderInt("Line Green", &m_lineG, 0, 255);
        ImGui::SliderInt("Line Blue", &m_lineB, 0, 255);
        ImGui::SliderInt("Line Alpha", &m_lineA, 20, 255);
        if (!m_targetName.empty())
            ImGui::Text("Target: %s", m_targetName.c_str());
    }
}

nlohmann::json SilentAim::SaveSettings() const {
    return {
        {"targetMode", m_targetMode}, {"aimPointMode", m_aimPointMode},
        {"range", m_range}, {"fov", m_fov}, {"smoothness", m_smoothness}, {"randomization", m_randomization},
        {"mousePressed", m_mousePressed}, {"weaponOnly", m_weaponOnly},
        {"ignoreTeams", m_ignoreTeams}, {"ignoreFriends", m_ignoreFriends}, {"ignoreInvisible", m_ignoreInvisible},
        {"visibleOnly", m_visibleOnly}, {"allowObstructed", m_allowObstructed},
        {"moveFix", m_moveFix}, {"visualHead", m_visualHead},
        {"indicator", m_indicator}, {"indicatorMarker", m_indicatorMarker},
        {"lineR", m_lineR}, {"lineG", m_lineG}, {"lineB", m_lineB}, {"lineA", m_lineA}
    };
}

void SilentAim::LoadSettings(const nlohmann::json& settings) {
    m_targetMode = std::clamp(settings.value("targetMode", m_targetMode), 0, 3);
    m_aimPointMode = std::clamp(settings.value("aimPointMode", m_aimPointMode), 0, 3);
    m_range = std::clamp(settings.value("range", m_range), 2.0f, 8.0f);
    m_fov = std::clamp(settings.value("fov", m_fov), 20.0f, 180.0f);
    m_smoothness = std::clamp(settings.value("smoothness", m_smoothness), 0.0f, 0.95f);
    m_randomization = std::clamp(settings.value("randomization", m_randomization), 0.0f, 1.0f);
    m_mousePressed = settings.value("mousePressed", m_mousePressed);
    m_weaponOnly = settings.value("weaponOnly", m_weaponOnly);
    m_ignoreTeams = settings.value("ignoreTeams", m_ignoreTeams);
    m_ignoreFriends = settings.value("ignoreFriends", m_ignoreFriends);
    m_ignoreInvisible = settings.value("ignoreInvisible", m_ignoreInvisible);
    m_visibleOnly = settings.value("visibleOnly", m_visibleOnly);
    m_allowObstructed = settings.value("allowObstructed", m_allowObstructed);
    m_moveFix = settings.value("moveFix", m_moveFix);
    m_visualHead = settings.value("visualHead", m_visualHead);
    m_indicator = settings.value("indicator", m_indicator);
    m_indicatorMarker = settings.value("indicatorMarker", m_indicatorMarker);
    m_lineR = std::clamp(settings.value("lineR", m_lineR), 0, 255);
    m_lineG = std::clamp(settings.value("lineG", m_lineG), 0, 255);
    m_lineB = std::clamp(settings.value("lineB", m_lineB), 0, 255);
    m_lineA = std::clamp(settings.value("lineA", m_lineA), 20, 255);
}
