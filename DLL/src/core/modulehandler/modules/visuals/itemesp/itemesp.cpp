#include "itemesp.h"
#include "../../../../managers/render_entity_snapshot_manager.h"
#include "../../../../rendering/projection_helper.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/render_text_cache.h"
#include "../../../../rendering/world_render_batch.h"
#include "../../../../utilities/color_controls.h"
#include "../../../../utilities/math/math.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>

struct ItemBounds {
    ImVec2 min;
    ImVec2 max;
    ImVec2 corners[8];
    std::string label;
    ImVec2 center;
};

struct ItemProjection {
    double model[16];
    double projection[16];
    GLint viewport[4];
    double originX;
    double originY;
    double originZ;
    bool valid;
};

static std::vector<ItemBounds> g_itemOverlays;
static DWORD g_itemOverlayTick = 0;

static float MaxF(float a, float b) { return a > b ? a : b; }

static double Interp(double last, double now, float partial) {
    if (std::fabs(last) < 0.00001 && std::fabs(now) > 0.00001)
        return now;
    return last + (now - last) * (double)partial;
}

static bool ProjectPoint(const ItemProjection& p, double x, double y, double z, ImVec2& out) {
    double in[4] = { x, y, z, 1.0 };
    double mv[4] = {};
    double clip[4] = {};
    for (int i = 0; i < 4; ++i) {
        mv[i] = in[0] * p.model[0 * 4 + i] +
                in[1] * p.model[1 * 4 + i] +
                in[2] * p.model[2 * 4 + i] +
                in[3] * p.model[3 * 4 + i];
    }
    for (int i = 0; i < 4; ++i) {
        clip[i] = mv[0] * p.projection[0 * 4 + i] +
                  mv[1] * p.projection[1 * 4 + i] +
                  mv[2] * p.projection[2 * 4 + i] +
                  mv[3] * p.projection[3 * 4 + i];
    }
    if (clip[3] <= 0.05) return false;
    double ndcX = clip[0] / clip[3];
    double ndcY = clip[1] / clip[3];
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY)) return false;
    out.x = (float)(p.viewport[0] + (1.0 + ndcX) * p.viewport[2] * 0.5);
    out.y = (float)(p.viewport[1] + (1.0 - ndcY) * p.viewport[3] * 0.5);
    return true;
}

static bool ProjectBox(const ItemProjection& p, double x, double y, double z, float width, float height, ItemBounds& out) {
    float half = MaxF(width * 0.52f, 0.08f);
    double minX = x - half, maxX = x + half;
    double minY = y + 0.02, maxY = y + height;
    double minZ = z - half, maxZ = z + half;
    double pts[8][3] = {
        {minX,minY,minZ},{maxX,minY,minZ},{maxX,minY,maxZ},{minX,minY,maxZ},
        {minX,maxY,minZ},{maxX,maxY,minZ},{maxX,maxY,maxZ},{minX,maxY,maxZ}
    };
    float minSX = FLT_MAX, minSY = FLT_MAX, maxSX = -FLT_MAX, maxSY = -FLT_MAX;
    for (int i = 0; i < 8; ++i) {
        ImVec2 s;
        if (!ProjectPoint(p, pts[i][0], pts[i][1], pts[i][2], s)) return false;
        out.corners[i] = s;
        minSX = s.x < minSX ? s.x : minSX;
        minSY = s.y < minSY ? s.y : minSY;
        maxSX = s.x > maxSX ? s.x : maxSX;
        maxSY = s.y > maxSY ? s.y : maxSY;
    }
    if ((maxSY - minSY) < 4.0f || (maxSY - minSY) > 500.0f) return false;
    out.min = ImVec2(minSX, minSY);
    out.max = ImVec2(maxSX, maxSY);
    ProjectPoint(p, x, y + height * 0.5, z, out.center);
    return true;
}

static void DrawProjected2D(const ItemBounds& b, ImU32 color, float thickness, bool cornerMode) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImVec2 min = b.min, max = b.max;
    if (cornerMode) {
        float w = (max.x - min.x) * 0.28f;
        float h = (max.y - min.y) * 0.24f;
        d->AddLine(min, ImVec2(min.x + w, min.y), color, thickness);
        d->AddLine(min, ImVec2(min.x, min.y + h), color, thickness);
        d->AddLine(ImVec2(max.x, min.y), ImVec2(max.x - w, min.y), color, thickness);
        d->AddLine(ImVec2(max.x, min.y), ImVec2(max.x, min.y + h), color, thickness);
        d->AddLine(ImVec2(min.x, max.y), ImVec2(min.x + w, max.y), color, thickness);
        d->AddLine(ImVec2(min.x, max.y), ImVec2(min.x, max.y - h), color, thickness);
        d->AddLine(max, ImVec2(max.x - w, max.y), color, thickness);
        d->AddLine(max, ImVec2(max.x, max.y - h), color, thickness);
    } else {
        d->AddRect(min, max, color, 0.0f, 0, thickness);
    }
}

void ItemESP::OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) {
    g_itemOverlays.clear();
    g_itemOverlayTick = 0;
    if (!context.valid || (!m_plateMode && !m_show2DBox && !m_show3DBox && !m_showLabel))
        return;

    RenderEntitySnapshotManager::Build(context);
    const auto& items = RenderEntitySnapshotManager::Items();
    if (items.empty())
        return;

    g_itemOverlays.reserve(items.size());
    double maxDistSq = (double)m_range * (double)m_range;

    for (const EntitySnapshot& item : items) {
        double dx = item.x - context.localX;
        double dy = item.y - context.localY;
        double dz = item.z - context.localZ;
        if (dx * dx + dy * dy + dz * dz > maxDistSq)
            continue;
        double rx = Interp(item.lastX, item.x, context.partialTicks) - context.originX;
        double ry = Interp(item.lastY, item.y, context.partialTicks) - context.originY + 0.10;
        double rz = Interp(item.lastZ, item.z, context.partialTicks) - context.originZ;
        float width = MaxF(item.width, 0.18f);
        float height = MaxF(item.height, 0.18f);

        if (m_show3DBox) {
            double half = MaxF(width * 0.52f, 0.08f);
            batch.AddBox(rx - half, ry + 0.02, rz - half, half * 2.0, height, half * 2.0,
                WorldColor{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], (unsigned char)m_color[3] },
                m_thickness, m_cornerMode);
        }
        if (m_plateMode || m_show2DBox || m_showLabel) {
            ItemBounds b{};
            b.label = item.itemName;
            if (m_showCount && item.stackSize > 1)
                b.label += " [" + std::to_string(item.stackSize) + "]";
            RenderProjectedBounds projected{};
            if (ProjectionHelper::ProjectEntityBounds(context, rx, ry, rz, width, height, projected)) {
                b.min = projected.min;
                b.max = projected.max;
                for (int i = 0; i < 8; ++i)
                    b.corners[i] = projected.corners[i];
                ProjectionHelper::ProjectPoint(context, rx, ry + height * 0.5, rz, b.center);
                g_itemOverlays.push_back(b);
            }
        }
    }

    g_itemOverlayTick = GetTickCount();
}

void ItemESP::OnWorldRender(const RenderFrameContext& context) {
    WorldRenderBatch localBatch;
    localBatch.Begin(context.model, context.projection);
    OnWorldRender(context, localBatch);
    localBatch.Flush();
}

void ItemESP::OnWorldRender() {
}

void ItemESP::ContributeSnapshotOptions(RenderSnapshotOptions& options) const {
    if (!IsEnabled())
        return;
    if (!m_plateMode && !m_show2DBox && !m_show3DBox && !m_showLabel)
        return;
    options.items = true;
    options.itemLastPosition = true;
    options.itemBounds = true;
    options.itemLabels = options.itemLabels || m_plateMode || m_showLabel;
    options.itemCounts = options.itemCounts || ((m_plateMode || m_showLabel) && m_showCount);
}


void ItemESP::OnRender(const RenderFrameContext&) {
    OnRender();
}

void ItemESP::OnRender() {
    if (g_itemOverlays.empty() || GetTickCount() - g_itemOverlayTick > 100) return;
    ImU32 color = IM_COL32(m_color[0], m_color[1], m_color[2], m_color[3]);
    for (const ItemBounds& b : g_itemOverlays) {
        if (m_plateMode) {
            ImDrawList* draw = ImGui::GetBackgroundDrawList();
            ImVec2 labelSize = RenderTextCache::Size(b.label.c_str());
            float w = (std::max)(26.0f, labelSize.x + 10.0f);
            float h = 18.0f;
            ImVec2 plateMin(b.center.x - w * 0.5f, b.center.y - h * 0.5f);
            ImVec2 plateMax(b.center.x + w * 0.5f, b.center.y + h * 0.5f);
            draw->AddRectFilled(plateMin, plateMax, IM_COL32(m_color[0], m_color[1], m_color[2], m_color[3]), 3.0f);
            draw->AddRect(plateMin, plateMax, IM_COL32(m_color[0], m_color[1], m_color[2], 210), 3.0f, 0, 1.0f);
        }
        if (m_show2DBox)
            DrawProjected2D(b, color, m_thickness, m_cornerMode);
        if (m_showLabel) {
            ImVec2 text = RenderTextCache::Size(b.label.c_str());
            ImVec2 p = m_plateMode
                ? ImVec2(b.center.x - text.x * 0.5f, b.center.y - text.y * 0.5f)
                : ImVec2(b.min.x + (b.max.x - b.min.x - text.x) * 0.5f, b.min.y - text.y - 3.0f);
            ImGui::GetBackgroundDrawList()->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 180), b.label.c_str());
            ImGui::GetBackgroundDrawList()->AddText(p, IM_COL32(235, 255, 244, 240), b.label.c_str());
        }
    }
}

void ItemESP::DrawSettings() {
    ImGui::SliderFloat("Range", &m_range, 8.0f, 128.0f, "%.0f");
    ImGui::Checkbox("Plate", &m_plateMode);
    ImGui::Checkbox("2D Box", &m_show2DBox);
    ImGui::Checkbox("3D Box", &m_show3DBox);
    ImGui::Checkbox("Corner Mode", &m_cornerMode);
    ImGui::Checkbox("Label", &m_showLabel);
    ImGui::Checkbox("Show Count", &m_showCount);
    ImGui::Checkbox("Highlight All", &m_highlightAll);
    ImGui::SliderFloat("Thickness", &m_thickness, 0.5f, 4.0f, "%.1f");
    ColorControls::ColorControl4("Color", m_color);
}

nlohmann::json ItemESP::SaveSettings() const {
    return {
        {"range", m_range}, {"plateMode", m_plateMode}, {"show2DBox", m_show2DBox}, {"show3DBox", m_show3DBox},
        {"cornerMode", m_cornerMode}, {"showLabel", m_showLabel}, {"showCount", m_showCount},
        {"highlightAll", m_highlightAll}, {"thickness", m_thickness},
        {"color", {m_color[0],m_color[1],m_color[2],m_color[3]}}
    };
}

void ItemESP::LoadSettings(const nlohmann::json& settings) {
    m_range = std::clamp(settings.value("range", m_range), 8.0f, 128.0f);
    m_plateMode = settings.value("plateMode", m_plateMode);
    m_show2DBox = settings.value("show2DBox", m_show2DBox);
    m_show3DBox = settings.value("show3DBox", m_show3DBox);
    m_cornerMode = settings.value("cornerMode", m_cornerMode);
    m_showLabel = settings.value("showLabel", m_showLabel);
    m_showCount = settings.value("showCount", m_showCount);
    m_highlightAll = settings.value("highlightAll", m_highlightAll);
    m_thickness = std::clamp(settings.value("thickness", m_thickness), 0.5f, 4.0f);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_color[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
}
