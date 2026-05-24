#include "pointers.h"
#include "../../../../java/java.h"
#include "../../../../managers/render_entity_snapshot_manager.h"
#include "../../../../rendering/render_context.h"
#include "../../../../utilities/math/math.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

static float WrapPointerAngle(float angle) {
    while (angle <= -180.0f) angle += 360.0f;
    while (angle > 180.0f) angle -= 360.0f;
    return angle;
}

static void DrawArrow(ImDrawList* draw, ImVec2 center, float angleRad, float radius, float size, ImU32 color) {
    ImVec2 dir(std::cos(angleRad), std::sin(angleRad));
    ImVec2 side(-dir.y, dir.x);
    ImVec2 tip(center.x + dir.x * radius, center.y + dir.y * radius);
    ImVec2 left(tip.x - dir.x * size - side.x * size * 0.58f, tip.y - dir.y * size - side.y * size * 0.58f);
    ImVec2 right(tip.x - dir.x * size + side.x * size * 0.58f, tip.y - dir.y * size + side.y * size * 0.58f);
    draw->AddTriangleFilled(ImVec2(tip.x + 1, tip.y + 1), ImVec2(left.x + 1, left.y + 1), ImVec2(right.x + 1, right.y + 1), IM_COL32(0, 0, 0, 150));
    draw->AddTriangleFilled(tip, left, right, color);
    draw->AddTriangle(tip, left, right, IM_COL32(0, 0, 0, 210), 1.0f);
}

void Pointers::OnRender(const RenderFrameContext& context) {
    if (!context.valid)
        return;
    RenderEntitySnapshotManager::Build(context);
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    for (const EntitySnapshot& entity : RenderEntitySnapshotManager::Players()) {
        if (entity.bot || entity.dead)
            continue;
        bool friendly = entity.friendPlayer || entity.teamPlayer;
        if ((m_ignoreFriends && entity.friendPlayer) || (m_ignoreTeams && entity.teamPlayer))
            continue;
        double dx = entity.x - context.localX;
        double dz = entity.z - context.localZ;
        double distSq = dx * dx + dz * dz;
        double maxDist = (double)m_range;
        if (distSq > maxDist * maxDist)
            continue;
        float targetYaw = (float)(std::atan2(dz, dx) * 180.0 / 3.14159265358979323846) - 90.0f;
        float delta = WrapPointerAngle(targetYaw - context.localYaw);
        if (m_onlyOutOfFov && std::fabs(delta) <= m_fov * 0.5f)
            continue;
        float angle = Math::DegToRad(delta - 90.0f);
        int* c = friendly ? m_friendColor : m_color;
        DrawArrow(draw, center, angle, m_radius, m_size, IM_COL32(c[0], c[1], c[2], c[3]));
        if (m_showDistance) {
            double dist = std::sqrt(distSq);
            ImVec2 dir(std::cos(angle), std::sin(angle));
            char text[24];
            snprintf(text, sizeof(text), "%.0fm", dist);
            ImVec2 ts = ImGui::CalcTextSize(text);
            ImVec2 p(center.x + dir.x * (m_radius + m_size + 5.0f) - ts.x * 0.5f,
                     center.y + dir.y * (m_radius + m_size + 5.0f) - ts.y * 0.5f);
            draw->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 180), text);
            draw->AddText(p, IM_COL32(235, 255, 244, 235), text);
        }
    }
}

void Pointers::OnRender() {
}

void Pointers::ContributeSnapshotOptions(RenderSnapshotOptions& options) const {
    if (!IsEnabled())
        return;
    options.players = true;
    if (m_ignoreFriends) {
        options.playerNames = true;
        options.playerFriendTarget = true;
    }
    if (m_ignoreTeams) {
        options.playerNames = true;
        options.playerTeams = true;
    }
}


void Pointers::DrawSettings() {
    ImGui::SliderFloat("Range", &m_range, 16.0f, 192.0f, "%.0f");
    ImGui::SliderFloat("FOV", &m_fov, 40.0f, 180.0f, "%.0f");
    ImGui::SliderFloat("Radius", &m_radius, 35.0f, 180.0f, "%.0f px");
    ImGui::SliderFloat("Size", &m_size, 6.0f, 24.0f, "%.0f px");
    ImGui::Checkbox("Only Out Of FOV", &m_onlyOutOfFov);
    ImGui::Checkbox("Distance", &m_showDistance);
    ImGui::Checkbox("Ignore Friends", &m_ignoreFriends);
    ImGui::Checkbox("Ignore Teams", &m_ignoreTeams);
    ImGui::Separator();
    ImGui::Text("Enemy Color");
    ImGui::SliderInt("R##ptr", &m_color[0], 0, 255);
    ImGui::SliderInt("G##ptr", &m_color[1], 0, 255);
    ImGui::SliderInt("B##ptr", &m_color[2], 0, 255);
    ImGui::SliderInt("A##ptr", &m_color[3], 0, 255);
    ImGui::Text("Friend Color");
    ImGui::SliderInt("R##ptrf", &m_friendColor[0], 0, 255);
    ImGui::SliderInt("G##ptrf", &m_friendColor[1], 0, 255);
    ImGui::SliderInt("B##ptrf", &m_friendColor[2], 0, 255);
    ImGui::SliderInt("A##ptrf", &m_friendColor[3], 0, 255);
}

nlohmann::json Pointers::SaveSettings() const {
    return {
        {"range", m_range}, {"fov", m_fov}, {"radius", m_radius}, {"size", m_size},
        {"onlyOutOfFov", m_onlyOutOfFov}, {"showDistance", m_showDistance},
        {"ignoreFriends", m_ignoreFriends}, {"ignoreTeams", m_ignoreTeams},
        {"color", {m_color[0], m_color[1], m_color[2], m_color[3]}},
        {"friendColor", {m_friendColor[0], m_friendColor[1], m_friendColor[2], m_friendColor[3]}}
    };
}

void Pointers::LoadSettings(const nlohmann::json& settings) {
    m_range = std::clamp(settings.value("range", m_range), 16.0f, 192.0f);
    m_fov = std::clamp(settings.value("fov", m_fov), 40.0f, 180.0f);
    m_radius = std::clamp(settings.value("radius", m_radius), 35.0f, 180.0f);
    m_size = std::clamp(settings.value("size", m_size), 6.0f, 24.0f);
    m_onlyOutOfFov = settings.value("onlyOutOfFov", m_onlyOutOfFov);
    m_showDistance = settings.value("showDistance", m_showDistance);
    m_ignoreFriends = settings.value("ignoreFriends", m_ignoreFriends);
    m_ignoreTeams = settings.value("ignoreTeams", m_ignoreTeams);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_color[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
    if (settings.contains("friendColor") && settings["friendColor"].is_array() && settings["friendColor"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_friendColor[i] = std::clamp(settings["friendColor"][i].get<int>(), 0, 255);
}
