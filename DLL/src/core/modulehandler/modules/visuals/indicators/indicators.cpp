#include "indicators.h"
#include "../../../../managers/render_entity_snapshot_manager.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/projection_helper.h"
#include "../../../../rendering/render_text_cache.h"
#include "../../../../utilities/color_controls.h"
#include "../../../../utilities/math/math.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

static void DrawIndicatorArrow(ImDrawList* draw, ImVec2 center, float angleRad, float radius, float size, ImU32 color) {
    ImVec2 dir(std::cos(angleRad), std::sin(angleRad));
    ImVec2 side(-dir.y, dir.x);
    ImVec2 tip(center.x + dir.x * radius, center.y + dir.y * radius);
    ImVec2 left(tip.x - dir.x * size - side.x * size * 0.62f, tip.y - dir.y * size - side.y * size * 0.62f);
    ImVec2 right(tip.x - dir.x * size + side.x * size * 0.62f, tip.y - dir.y * size + side.y * size * 0.62f);
    draw->AddCircleFilled(tip, size * 1.25f, IM_COL32(255, 60, 60, 28), 24);
    draw->AddTriangleFilled(ImVec2(tip.x + 1, tip.y + 1), ImVec2(left.x + 1, left.y + 1), ImVec2(right.x + 1, right.y + 1), IM_COL32(0, 0, 0, 165));
    draw->AddTriangleFilled(tip, left, right, color);
}

static bool IndicatorProjectileAllowed(SnapshotEntityKind kind, bool fireballs, bool pearls, bool arrows, bool throwables, bool fishingRods) {
    if (kind == SnapshotEntityKind::Fireball)
        return fireballs;
    if (kind == SnapshotEntityKind::Pearl)
        return pearls;
    if (kind == SnapshotEntityKind::Arrow)
        return arrows;
    if (kind == SnapshotEntityKind::FishHook)
        return fishingRods;
    if (kind == SnapshotEntityKind::Snowball || kind == SnapshotEntityKind::Egg ||
        kind == SnapshotEntityKind::Potion || kind == SnapshotEntityKind::ExpBottle ||
        kind == SnapshotEntityKind::WitherSkull || kind == SnapshotEntityKind::Throwable)
        return throwables;
    return false;
}

void Indicators::OnRender(const RenderFrameContext& context) {
    if (!context.valid)
        return;
    RenderEntitySnapshotManager::Build(context);
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 screenCenter(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImU32 color = IM_COL32(m_color[0], m_color[1], m_color[2], m_color[3]);

    for (const EntitySnapshot& entity : RenderEntitySnapshotManager::Projectiles()) {
        if (!IndicatorProjectileAllowed(entity.kind, m_fireballs, m_pearls, m_arrows, m_throwables, m_fishingRods))
            continue;
        double dx = entity.x - context.localX;
        double dy = entity.y - context.localEyeY;
        double dz = entity.z - context.localZ;
        double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist > (double)m_range)
            continue;
        if (m_onlyIncoming) {
            double nextDx = entity.x + entity.motionX - context.localX;
            double nextDy = entity.y + entity.motionY - context.localEyeY;
            double nextDz = entity.z + entity.motionZ - context.localZ;
            double nextDist = std::sqrt(nextDx * nextDx + nextDy * nextDy + nextDz * nextDz);
            if (nextDist >= dist)
                continue;
        }

        ImVec2 projected;
        bool onscreen = ProjectionHelper::ProjectPoint(context,
            entity.x - context.originX, entity.y - context.originY, entity.z - context.originZ, projected) &&
            projected.x >= 0.0f && projected.y >= 0.0f && projected.x <= io.DisplaySize.x && projected.y <= io.DisplaySize.y;
        if (onscreen) {
            draw->AddCircleFilled(projected, 12.0f, IM_COL32(m_color[0], m_color[1], m_color[2], 36), 24);
            draw->AddCircle(projected, 11.0f, color, 24, 2.0f);
            draw->AddCircleFilled(projected, 3.0f, color, 16);
            if (m_labels) {
                char text[40];
                snprintf(text, sizeof(text), "%s %.0fm", entity.projectileLabel, dist);
                ImVec2 ts = RenderTextCache::Size(text);
                ImVec2 p(projected.x - ts.x * 0.5f, projected.y - 28.0f);
                draw->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 190), text);
                draw->AddText(p, IM_COL32(255, 235, 235, 240), text);
            }
        } else {
            float targetYaw = (float)(std::atan2(dz, dx) * 180.0 / 3.14159265358979323846) - 90.0f;
            float delta = targetYaw - context.localYaw;
            while (delta <= -180.0f) delta += 360.0f;
            while (delta > 180.0f) delta -= 360.0f;
            DrawIndicatorArrow(draw, screenCenter, Math::DegToRad(delta - 90.0f), m_radius, m_size, color);
        }
    }
}

void Indicators::OnRender() {
}

void Indicators::ContributeSnapshotOptions(RenderSnapshotOptions& options) const {
    if (!IsEnabled())
        return;
    options.projectiles = true;
    options.projectileMotion = options.projectileMotion || m_onlyIncoming;
}


void Indicators::DrawSettings() {
    ImGui::SliderFloat("Range", &m_range, 12.0f, 160.0f, "%.0f");
    ImGui::SliderFloat("Arrow Radius", &m_radius, 45.0f, 220.0f, "%.0f");
    ImGui::SliderFloat("Arrow Size", &m_size, 7.0f, 26.0f, "%.0f");
    ImGui::Checkbox("Only Incoming", &m_onlyIncoming);
    ImGui::Checkbox("Fireballs", &m_fireballs);
    ImGui::Checkbox("Ender Pearls", &m_pearls);
    ImGui::Checkbox("Arrows", &m_arrows);
    ImGui::Checkbox("Throwables", &m_throwables);
    ImGui::Checkbox("Fishing Rods", &m_fishingRods);
    ImGui::Checkbox("Labels", &m_labels);
    ColorControls::ColorControl4("Color", m_color);
}

nlohmann::json Indicators::SaveSettings() const {
    return {
        {"range", m_range}, {"radius", m_radius}, {"size", m_size}, {"onlyIncoming", m_onlyIncoming},
        {"fireballs", m_fireballs}, {"pearls", m_pearls}, {"arrows", m_arrows},
        {"throwables", m_throwables}, {"fishingRods", m_fishingRods}, {"labels", m_labels},
        {"color", {m_color[0], m_color[1], m_color[2], m_color[3]}}
    };
}

void Indicators::LoadSettings(const nlohmann::json& settings) {
    m_range = std::clamp(settings.value("range", m_range), 12.0f, 160.0f);
    m_radius = std::clamp(settings.value("radius", m_radius), 45.0f, 220.0f);
    m_size = std::clamp(settings.value("size", m_size), 7.0f, 26.0f);
    m_onlyIncoming = settings.value("onlyIncoming", m_onlyIncoming);
    m_fireballs = settings.value("fireballs", m_fireballs);
    m_pearls = settings.value("pearls", m_pearls);
    m_arrows = settings.value("arrows", m_arrows);
    m_throwables = settings.value("throwables", m_throwables);
    m_fishingRods = settings.value("fishingRods", m_fishingRods);
    m_labels = settings.value("labels", m_labels);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_color[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
}
