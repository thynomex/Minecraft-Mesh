#include "trajectories.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/world_render_batch.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../utilities/math/math.h"
#include "imgui.h"
#include <Windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

struct PathPoint {
    double x;
    double y;
    double z;
};

static std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

void Trajectories::OnWorldRender(const RenderFrameContext& context) {
    if (!context.valid || !context.localPlayer)
        return;
    std::string held = Lower(ItemUtils::GetHotbarItemName(ItemUtils::GetCurrentSlot()));
    bool isPearl = held.find("ender pearl") != std::string::npos || held.find("pearl") != std::string::npos;
    bool isBow = held.find("bow") != std::string::npos;
    if ((!m_pearl || !isPearl) && (!m_bow || !isBow))
        return;

    float yawRad = Math::DegToRad(context.localYaw);
    float pitchRad = Math::DegToRad(context.localPitch);
    double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    double dirY = -std::sin(pitchRad);
    double dirZ = std::cos(yawRad) * std::cos(pitchRad);
    double x = context.localX - std::cos(yawRad) * 0.16;
    double y = context.localEyeY - 0.10;
    double z = context.localZ - std::sin(yawRad) * 0.16;
    double speed = isBow ? (3.0 * std::clamp(m_bowPower, 0.2f, 1.0f)) : 1.50;
    double gravity = isBow ? 0.050 : 0.030;
    double drag = 0.99;
    double mx = dirX * speed;
    double my = dirY * speed;
    double mz = dirZ * speed;

    std::vector<WorldVec3> points;
    points.reserve((size_t)m_ticks);
    for (int i = 0; i < m_ticks; ++i) {
        points.push_back({ x - context.originX, y - context.originY, z - context.originZ });
        x += mx; y += my; z += mz;
        mx *= drag; my = my * drag - gravity; mz *= drag;
        if (y < 0.0) break;
    }
    if (points.size() < 2)
        return;

    WorldRenderBatch batch;
    batch.Begin(context.model, context.projection);
    batch.AddLineStrip(points, WorldColor{ 0, 0, 0, 145 }, m_thickness + 2.0f);
    batch.AddLineStrip(points, WorldColor{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], (unsigned char)m_color[3] }, m_thickness);
    if (m_landingMarker) {
        const WorldVec3& p = points.back();
        double r = 0.18;
        WorldColor c{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], 210 };
        batch.AddLine({ p.x - r, p.y, p.z }, { p.x + r, p.y, p.z }, c, 1.5f);
        batch.AddLine({ p.x, p.y, p.z - r }, { p.x, p.y, p.z + r }, c, 1.5f);
        batch.AddLine({ p.x, p.y - r, p.z }, { p.x, p.y + r, p.z }, c, 1.5f);
    }
    batch.Flush();
}

void Trajectories::OnWorldRender() {
}


void Trajectories::DrawSettings() {
    ImGui::Checkbox("Bow", &m_bow);
    ImGui::Checkbox("Ender Pearl", &m_pearl);
    ImGui::Checkbox("Landing Marker", &m_landingMarker);
    ImGui::SliderInt("Simulation Ticks", &m_ticks, 20, 140);
    ImGui::SliderFloat("Bow Power", &m_bowPower, 0.2f, 1.0f, "%.2f");
    ImGui::SliderFloat("Thickness", &m_thickness, 0.6f, 5.0f, "%.1f");
    ImGui::SliderInt("R", &m_color[0], 0, 255);
    ImGui::SliderInt("G", &m_color[1], 0, 255);
    ImGui::SliderInt("B", &m_color[2], 0, 255);
    ImGui::SliderInt("A", &m_color[3], 0, 255);
}

nlohmann::json Trajectories::SaveSettings() const {
    return {
        {"bow", m_bow}, {"pearl", m_pearl}, {"landingMarker", m_landingMarker},
        {"ticks", m_ticks}, {"bowPower", m_bowPower}, {"thickness", m_thickness},
        {"color", {m_color[0], m_color[1], m_color[2], m_color[3]}}
    };
}

void Trajectories::LoadSettings(const nlohmann::json& settings) {
    m_bow = settings.value("bow", m_bow);
    m_pearl = settings.value("pearl", m_pearl);
    m_landingMarker = settings.value("landingMarker", m_landingMarker);
    m_ticks = std::clamp(settings.value("ticks", m_ticks), 20, 140);
    m_bowPower = std::clamp(settings.value("bowPower", m_bowPower), 0.2f, 1.0f);
    m_thickness = std::clamp(settings.value("thickness", m_thickness), 0.6f, 5.0f);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_color[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
}
