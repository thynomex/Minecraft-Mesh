#include "aimassist.h"
#include "../../../../java/java.h"
#include "../../../../managers/target_manager.h"
#include "../../../../managers/target_snapshot_manager.h"
#include "../../../../rendering/projection_helper.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/world_render_batch.h"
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
#include <cstring>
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

double DistanceSq(double ax, double ay, double az, double bx, double by, double bz) {
    double dx = ax - bx;
    double dy = ay - by;
    double dz = az - bz;
    return dx * dx + dy * dy + dz * dz;
}

double ClampDouble(double value, double minValue, double maxValue) {
    return value < minValue ? minValue : (value > maxValue ? maxValue : value);
}

float ClampStep(float delta, float speed, float smoothness) {
    speed = std::max(0.05f, speed);
    smoothness = std::clamp(smoothness, 0.0f, 0.95f);
    float scaled = delta * (1.0f - smoothness);
    float step = std::clamp(scaled, -speed, speed);
    if (std::fabs(step) < 0.015f && std::fabs(delta) > 0.015f)
        step = delta > 0.0f ? 0.015f : -0.015f;
    if (std::fabs(step) > std::fabs(delta))
        step = delta;
    return step;
}
}

void AimAssist::OnEnable() {
    m_rng.seed((unsigned int)GetTickCount());
    m_hasAimPoint = false;
    m_targetName.clear();
    m_targetEntityId = 0;
    m_randomPointIndex = 0;
    m_hasStableAimPoint = false;
    m_lastRandomPointSwap = std::chrono::steady_clock::now();
}

void AimAssist::OnDisable() {
    m_hasAimPoint = false;
    m_targetName.clear();
    m_targetEntityId = 0;
    m_hasStableAimPoint = false;
}

void AimAssist::FillAngles(double sx, double sy, double sz, float localYaw, float localPitch, AimPoint& point) const {
    double dx = point.x - sx;
    double dy = point.y - sy;
    double dz = point.z - sz;
    double flat = std::sqrt(dx * dx + dz * dz);
    float yaw = (float)(std::atan2(dz, dx) * 180.0 / kPi) - 90.0f;
    float pitch = (float)(-(std::atan2(dy, flat) * 180.0 / kPi));
    point.yawDelta = Wrap(yaw - localYaw);
    point.pitchDelta = Wrap(pitch - localPitch);
    point.angle = AngleDistance(point.yawDelta, point.pitchDelta);
}

bool AimAssist::IsPointVisible(jobject world, double sx, double sy, double sz, AimPoint& point) {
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

bool AimAssist::SelectAimPoint(jobject world, jobject localPlayer, AimPoint& out) {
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
    double bestTargetScore = 1e18;
    AimPoint bestPoint{};
    std::string bestName;
    int bestEntityId = 0;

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
                        points.push_back({ baseX + xf * halfW, baseY + h * yf, baseZ + zf * halfW, "Head" });
                }
            }
        } else if (m_aimPointMode == 2) {
            const double xs[] = { -0.55, 0.0, 0.55 };
            const double ys[] = { 0.56, 0.66, 0.74 };
            for (double yf : ys) {
                for (double xf : xs) {
                    for (double zf : xs)
                        points.push_back({ baseX + xf * halfW, baseY + h * yf, baseZ + zf * halfW, "Chest" });
                }
            }
        } else {
            const double xs[] = { -0.82, -0.42, 0.0, 0.42, 0.82 };
            const double ys[] = { 0.10, 0.22, 0.36, 0.50, 0.64, 0.76, 0.86, 0.94 };
            for (double yf : ys) {
                const char* label = yf >= 0.82 ? "Head" : (yf >= 0.62 ? "Upper Body" : "Body");
                for (double xf : xs) {
                    for (double zf : xs)
                        points.push_back({ baseX + xf * halfW, baseY + h * yf, baseZ + zf * halfW, label });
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
            "Ray Closest"
        });

        std::vector<AimPoint> rankedPoints;
        rankedPoints.reserve(points.size());
        for (AimPoint& point : points) {
            FillAngles(sx, sy, sz, localYaw, localPitch, point);
            double pointDistSq = DistanceSq(sx, sy, sz, point.x, point.y, point.z);
            if (pointDistSq > ((double)m_range + 0.12) * ((double)m_range + 0.12))
                continue;
            if (point.angle > m_fov * 0.5f)
                continue;
            rankedPoints.push_back(point);
        }
        if (rankedPoints.empty())
            continue;

        auto pointScore = [&](const AimPoint& point) {
            double relX = (point.x - baseX) / halfW;
            double relZ = (point.z - baseZ) / halfW;
            double heightNorm = ClampDouble((point.y - baseY) / h, 0.0, 1.0);
            double edgePenalty = std::sqrt(relX * relX + relZ * relZ) * 0.045;
            double upperBias = heightNorm >= 0.82 ? 0.12 : (heightNorm >= 0.68 ? 0.055 : 0.0);
            return point.angle + edgePenalty - upperBias;
        };

        std::sort(rankedPoints.begin(), rankedPoints.end(), [&](const AimPoint& a, const AimPoint& b) {
            return pointScore(a) < pointScore(b);
        });

        std::vector<AimPoint> validPoints;
        validPoints.reserve(12);
        size_t visibleChecks = m_visibleOnly ? std::min<size_t>(rankedPoints.size(), 14) : rankedPoints.size();
        for (size_t i = 0; i < visibleChecks; ++i) {
            AimPoint point = rankedPoints[i];
            if (!IsPointVisible(world, sx, sy, sz, point))
                continue;
            validPoints.push_back(point);
            if (validPoints.size() >= 6)
                break;
        }
        if (validPoints.empty() && (!m_visibleOnly || m_allowObstructed))
            validPoints.push_back(rankedPoints.front());
        if (validPoints.empty())
            continue;

        AimPoint selectedPoint = validPoints[0];
        if (m_aimPointMode == 3) {
            std::sort(validPoints.begin(), validPoints.end(), [&](const AimPoint& a, const AimPoint& b) {
                return pointScore(a) < pointScore(b);
            });
            auto now = std::chrono::steady_clock::now();
            bool newTarget = candidate.entityId != m_targetEntityId || candidate.name != m_targetName;
            if (newTarget || std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastRandomPointSwap).count() > 160) {
                int topCount = (int)std::min<size_t>(validPoints.size(), 3);
                std::uniform_int_distribution<int> pick(0, topCount - 1);
                m_randomPointIndex = pick(m_rng);
                m_lastRandomPointSwap = now;
            }
            m_randomPointIndex = std::clamp(m_randomPointIndex, 0, (int)validPoints.size() - 1);
            selectedPoint = validPoints[(size_t)m_randomPointIndex];
        } else {
            for (const AimPoint& point : validPoints) {
                if (pointScore(point) < pointScore(selectedPoint))
                    selectedPoint = point;
            }
        }

        double score = selectedPoint.angle;
        if (m_targetMode == 1)
            score = candidate.distanceSq + selectedPoint.angle * 0.01;
        else if (m_targetMode == 2)
            score = candidate.health * 100.0 + std::sqrt(candidate.distanceSq) + selectedPoint.angle * 0.05;
        else if (m_targetMode == 3)
            score = (TargetManager::IsMarkedTarget(candidate.name) ? -100000.0 : 0.0) + selectedPoint.angle;

        if (score < bestTargetScore) {
            bestTargetScore = score;
            bestPoint = selectedPoint;
            bestName = candidate.name;
            bestEntityId = candidate.entityId;
            found = true;
        }
    }

    if (!found)
        return false;

    bool sameTarget = bestEntityId != 0 && bestEntityId == m_targetEntityId && m_hasStableAimPoint;
    if (sameTarget) {
        double blend = bestPoint.angle < 3.0f ? 0.58 : 0.38;
        bestPoint.x = m_stableAimX * blend + bestPoint.x * (1.0 - blend);
        bestPoint.y = m_stableAimY * blend + bestPoint.y * (1.0 - blend);
        bestPoint.z = m_stableAimZ * blend + bestPoint.z * (1.0 - blend);
        FillAngles(sx, sy, sz, localYaw, localPitch, bestPoint);
    }

    out = bestPoint;
    m_stableAimX = bestPoint.x;
    m_stableAimY = bestPoint.y;
    m_stableAimZ = bestPoint.z;
    m_hasStableAimPoint = true;
    m_targetName = bestName;
    m_targetEntityId = bestEntityId;
    return true;
}

void AimAssist::ApplyAim(jobject localPlayer, const AimPoint& point) {
    float yaw = Entity::GetRotationYaw(localPlayer);
    float pitch = Entity::GetRotationPitch(localPlayer);
    float yawStep = ClampStep(point.yawDelta, m_hSpeed, m_smoothness);
    float pitchStep = ClampStep(point.pitchDelta, m_vSpeed, m_smoothness);

    if (m_randomization > 0.0f && std::fabs(point.yawDelta) > 0.05f) {
        std::uniform_real_distribution<float> noise(-m_randomization, m_randomization);
        yawStep += std::clamp(noise(m_rng), -std::fabs(point.yawDelta) * 0.18f, std::fabs(point.yawDelta) * 0.18f);
        pitchStep += std::clamp(noise(m_rng) * 0.5f, -std::fabs(point.pitchDelta) * 0.18f, std::fabs(point.pitchDelta) * 0.18f);
    }

    if (std::fabs(yawStep) > std::fabs(point.yawDelta))
        yawStep = point.yawDelta;
    if (std::fabs(pitchStep) > std::fabs(point.pitchDelta))
        pitchStep = point.pitchDelta;

    Entity::SetRotationYaw(localPlayer, yaw + yawStep);
    Entity::SetRotationPitch(localPlayer, std::clamp(pitch + pitchStep, -90.0f, 90.0f));
}

void AimAssist::OnUpdate() {
    if (m_mousePressed && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        m_hasAimPoint = false;
        m_hasStableAimPoint = false;
        return;
    }
    if (m_weaponOnly) {
        const HotbarSlotInfo& held = HotbarCache::Slot(HotbarCache::CurrentSlot());
        if (!held.sword && !held.axe) {
            m_hasAimPoint = false;
            m_hasStableAimPoint = false;
            return;
        }
    }

    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    jobject world = Minecraft::GetTheWorld();
    if (!env || !player || !world) {
        if (player && env) env->DeleteLocalRef(player);
        if (world && env) env->DeleteLocalRef(world);
        m_hasAimPoint = false;
        m_hasStableAimPoint = false;
        return;
    }

    AimPoint point{};
    if (SelectAimPoint(world, player, point)) {
        ApplyAim(player, point);
        m_aimX = point.x;
        m_aimY = point.y;
        m_aimZ = point.z;
        m_hasAimPoint = true;
        m_lastAimPointUpdate = std::chrono::steady_clock::now();
    } else {
        m_hasAimPoint = false;
        m_hasStableAimPoint = false;
    }

    env->DeleteLocalRef(world);
    env->DeleteLocalRef(player);
}

void AimAssist::OnRender(const RenderFrameContext& context) {
    if (!m_aimline || !m_hasAimPoint || !context.valid)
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
    ImU32 shadow = IM_COL32(0, 0, 0, std::clamp(m_lineA + 35, 0, 220));
    ImU32 color = IM_COL32(
        std::clamp(m_lineR, 0, 255),
        std::clamp(m_lineG, 0, 255),
        std::clamp(m_lineB, 0, 255),
        std::clamp(m_lineA, 0, 255));
    draw->AddLine(ImVec2(crosshair.x + 1.0f, crosshair.y + 1.0f), ImVec2(target.x + 1.0f, target.y + 1.0f), shadow, 2.2f);
    draw->AddLine(crosshair, target, color, 1.6f);
    if (m_aimlineMarker) {
        draw->AddCircleFilled(target, 4.4f, IM_COL32(m_lineR, m_lineG, m_lineB, 50), 18);
        draw->AddCircle(target, 4.8f, color, 18, 1.4f);
    }
}

void AimAssist::OnWorldRender(const RenderFrameContext&, WorldRenderBatch&) {
}

void AimAssist::DrawSettings() {
    const char* targetModes[] = { "Crosshair", "Nearest", "Lowest Health", "Marked First" };
    const char* pointModes[] = { "Best Visible", "Head", "Chest", "Randomized Multipoint" };
    ImGui::TextWrapped("Legit multipoint aim assist with target sorting and visible hit-vector selection.");
    ImGui::Spacing();
    ImGui::Combo("Target Mode", &m_targetMode, targetModes, IM_ARRAYSIZE(targetModes));
    ImGui::Combo("Aim Point", &m_aimPointMode, pointModes, IM_ARRAYSIZE(pointModes));
    ImGui::SliderFloat("Horizontal Speed", &m_hSpeed, 0.2f, 12.0f, "%.1f");
    ImGui::SliderFloat("Vertical Speed", &m_vSpeed, 0.0f, 8.0f, "%.1f");
    ImGui::SliderFloat("Smoothness", &m_smoothness, 0.0f, 0.95f, "%.2f");
    ImGui::SliderFloat("Randomization", &m_randomization, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Range", &m_range, 2.0f, 8.0f, "%.1f");
    ImGui::SliderFloat("FOV", &m_fov, 20.0f, 180.0f, "%.0f");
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
    ImGui::Checkbox("Aimline", &m_aimline);
    if (m_aimline) {
        ImGui::Checkbox("Aim Point Marker", &m_aimlineMarker);
        ImGui::SliderInt("Line Red", &m_lineR, 0, 255);
        ImGui::SliderInt("Line Green", &m_lineG, 0, 255);
        ImGui::SliderInt("Line Blue", &m_lineB, 0, 255);
        ImGui::SliderInt("Line Alpha", &m_lineA, 20, 255);
        if (!m_targetName.empty())
            ImGui::Text("Target: %s", m_targetName.c_str());
    }
}

nlohmann::json AimAssist::SaveSettings() const {
    return {
        {"mode", m_mode},
        {"targetMode", m_targetMode},
        {"aimPointMode", m_aimPointMode},
        {"hSpeed", m_hSpeed},
        {"vSpeed", m_vSpeed},
        {"range", m_range},
        {"fov", m_fov},
        {"smoothness", m_smoothness},
        {"randomization", m_randomization},
        {"mousePressed", m_mousePressed},
        {"weaponOnly", m_weaponOnly},
        {"ignoreTeams", m_ignoreTeams},
        {"ignoreFriends", m_ignoreFriends},
        {"ignoreInvisible", m_ignoreInvisible},
        {"visibleOnly", m_visibleOnly},
        {"allowObstructed", m_allowObstructed},
        {"aimline", m_aimline},
        {"aimlineMarker", m_aimlineMarker},
        {"lineR", m_lineR},
        {"lineG", m_lineG},
        {"lineB", m_lineB},
        {"lineA", m_lineA}
    };
}

void AimAssist::LoadSettings(const nlohmann::json& settings) {
    int oldMode = std::clamp(settings.value("mode", m_mode), 0, 2);
    m_mode = oldMode;
    m_targetMode = std::clamp(settings.value("targetMode", oldMode == 2 ? 0 : m_targetMode), 0, 3);
    m_aimPointMode = std::clamp(settings.value("aimPointMode", m_aimPointMode), 0, 3);
    m_hSpeed = std::clamp(settings.value("hSpeed", oldMode == 2 ? 8.0f : m_hSpeed), 0.2f, 12.0f);
    m_vSpeed = std::clamp(settings.value("vSpeed", oldMode == 2 ? 4.0f : m_vSpeed), 0.0f, 8.0f);
    m_range = std::clamp(settings.value("range", m_range), 2.0f, 8.0f);
    m_fov = std::clamp(settings.value("fov", m_fov), 20.0f, 180.0f);
    m_smoothness = std::clamp(settings.value("smoothness", oldMode == 2 ? 0.15f : m_smoothness), 0.0f, 0.95f);
    m_randomization = std::clamp(settings.value("randomization", m_randomization), 0.0f, 1.0f);
    m_mousePressed = settings.value("mousePressed", m_mousePressed);
    m_weaponOnly = settings.value("weaponOnly", m_weaponOnly);
    m_ignoreTeams = settings.value("ignoreTeams", m_ignoreTeams);
    m_ignoreFriends = settings.value("ignoreFriends", m_ignoreFriends);
    m_ignoreInvisible = settings.value("ignoreInvisible", m_ignoreInvisible);
    m_visibleOnly = settings.value("visibleOnly", m_visibleOnly);
    m_allowObstructed = settings.value("allowObstructed", m_allowObstructed);
    m_aimline = settings.value("aimline", m_aimline);
    m_aimlineMarker = settings.value("aimlineMarker", m_aimlineMarker);
    m_lineR = std::clamp(settings.value("lineR", m_lineR), 0, 255);
    m_lineG = std::clamp(settings.value("lineG", m_lineG), 0, 255);
    m_lineB = std::clamp(settings.value("lineB", m_lineB), 0, 255);
    m_lineA = std::clamp(settings.value("lineA", m_lineA), 20, 255);
}
