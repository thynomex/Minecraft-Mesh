#include "chestesp.h"
#include "../../../../java/java.h"
#include "../../../../managers/storage_snapshot_manager.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/world_render_batch.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../utilities/math/math.h"
#include "imgui.h"
#include <Windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>

struct ChestOverlay {
    ImVec2 min;
    ImVec2 max;
    std::string label;
};

struct ChestProjection {
    double model[16];
    double projection[16];
    GLint viewport[4];
    bool valid;
};

static std::vector<ChestOverlay> g_chestOverlays;
static DWORD g_chestOverlayTick = 0;

static bool ProjectPoint(const ChestProjection& p, double x, double y, double z, ImVec2& out) {
    double in[4] = { x, y, z, 1.0 };
    double mv[4] = {};
    double clip[4] = {};
    for (int i = 0; i < 4; ++i) {
        mv[i] = in[0] * p.model[0 * 4 + i] + in[1] * p.model[1 * 4 + i] + in[2] * p.model[2 * 4 + i] + in[3] * p.model[3 * 4 + i];
        clip[i] = mv[0] * p.projection[0 * 4 + i] + mv[1] * p.projection[1 * 4 + i] + mv[2] * p.projection[2 * 4 + i] + mv[3] * p.projection[3 * 4 + i];
    }
    if (clip[3] <= 0.05) return false;
    double ndcX = clip[0] / clip[3], ndcY = clip[1] / clip[3];
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY)) return false;
    out.x = (float)(p.viewport[0] + (1.0 + ndcX) * p.viewport[2] * 0.5);
    out.y = (float)(p.viewport[1] + (1.0 - ndcY) * p.viewport[3] * 0.5);
    return true;
}

static bool ProjectBlock(const ChestProjection& p, double x, double y, double z, ChestOverlay& out) {
    double pts[8][3] = {
        {x,y,z},{x+1,y,z},{x+1,y,z+1},{x,y,z+1},
        {x,y+1,z},{x+1,y+1,z},{x+1,y+1,z+1},{x,y+1,z+1}
    };
    float minX = FLT_MAX, minY = FLT_MAX, maxX = -FLT_MAX, maxY = -FLT_MAX;
    for (int i = 0; i < 8; ++i) {
        ImVec2 s;
        if (!ProjectPoint(p, pts[i][0], pts[i][1], pts[i][2], s)) return false;
        minX = s.x < minX ? s.x : minX; minY = s.y < minY ? s.y : minY;
        maxX = s.x > maxX ? s.x : maxX; maxY = s.y > maxY ? s.y : maxY;
    }
    if ((maxY - minY) < 5.0f || (maxY - minY) > 900.0f) return false;
    out.min = ImVec2(minX, minY);
    out.max = ImVec2(maxX, maxY);
    return true;
}

static void Draw2D(const ChestOverlay& b, ImU32 color, float thickness, bool cornerMode) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    if (!cornerMode) {
        d->AddRect(b.min, b.max, color, 0.0f, 0, thickness);
        return;
    }
    float w = (b.max.x - b.min.x) * 0.28f;
    float h = (b.max.y - b.min.y) * 0.24f;
    d->AddLine(b.min, ImVec2(b.min.x + w, b.min.y), color, thickness);
    d->AddLine(b.min, ImVec2(b.min.x, b.min.y + h), color, thickness);
    d->AddLine(ImVec2(b.max.x,b.min.y), ImVec2(b.max.x - w,b.min.y), color, thickness);
    d->AddLine(ImVec2(b.max.x,b.min.y), ImVec2(b.max.x,b.min.y + h), color, thickness);
    d->AddLine(ImVec2(b.min.x,b.max.y), ImVec2(b.min.x + w,b.max.y), color, thickness);
    d->AddLine(ImVec2(b.min.x,b.max.y), ImVec2(b.min.x,b.max.y - h), color, thickness);
    d->AddLine(b.max, ImVec2(b.max.x - w,b.max.y), color, thickness);
    d->AddLine(b.max, ImVec2(b.max.x,b.max.y - h), color, thickness);
}

void ChestESP::OnWorldRender(const RenderFrameContext& context) {
    g_chestOverlays.clear();
    g_chestOverlayTick = 0;
    if (!context.valid || (!m_show2DBox && !m_show3DBox && !m_showLabel))
        return;

    StorageSnapshotManager::Update(context);
    const auto& storages = StorageSnapshotManager::Storages();
    if (storages.empty())
        return;

    ChestProjection p{};
    std::copy(context.model, context.model + 16, p.model);
    std::copy(context.projection, context.projection + 16, p.projection);
    std::copy(context.viewport, context.viewport + 4, p.viewport);
    p.valid = p.viewport[2] > 0 && p.viewport[3] > 0;

    WorldRenderBatch batch;
    batch.Begin(context.model, context.projection);
    double maxDistSq = (double)m_range * (double)m_range;
    g_chestOverlays.reserve(storages.size());

    for (const StorageSnapshot& target : storages) {
        if ((target.type == StorageType::Chest && !m_chests) ||
            (target.type == StorageType::EnderChest && !m_enderChests))
            continue;
        double cx = (double)target.x + target.w * 0.5;
        double cy = (double)target.y + target.h * 0.5;
        double cz = (double)target.z + target.d * 0.5;
        double dx = cx - context.localX;
        double dy = cy - context.localY;
        double dz = cz - context.localZ;
        if (dx * dx + dy * dy + dz * dz > maxDistSq)
            continue;

        double rx = (double)target.x - context.originX;
        double ry = (double)target.y - context.originY;
        double rz = (double)target.z - context.originZ;
        WorldColor line{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], 210 };
        WorldColor fill{ (unsigned char)m_color[0], (unsigned char)m_color[1], (unsigned char)m_color[2], (unsigned char)m_color[3] };
        if (m_show3DBox) {
            if (m_filled)
                batch.AddFilledBox(rx, ry, rz, (double)target.w, (double)target.h, (double)target.d, fill);
            batch.AddBox(rx, ry, rz, (double)target.w, (double)target.h, (double)target.d, line, m_thickness, false);
        }
        if (p.valid && (m_show2DBox || m_showLabel)) {
            ChestOverlay overlay{};
            overlay.label = target.label;
            if (ProjectBlock(p, rx, ry, rz, overlay)) {
                if (target.w > 1 || target.d > 1) {
                    ChestOverlay merged{};
                    if (ProjectBlock(p, rx + target.w - 1, ry, rz + target.d - 1, merged)) {
                        overlay.min.x = (std::min)(overlay.min.x, merged.min.x);
                        overlay.min.y = (std::min)(overlay.min.y, merged.min.y);
                        overlay.max.x = (std::max)(overlay.max.x, merged.max.x);
                        overlay.max.y = (std::max)(overlay.max.y, merged.max.y);
                    }
                }
                g_chestOverlays.push_back(overlay);
            }
        }
    }

    batch.Flush();
    g_chestOverlayTick = GetTickCount();
}

void ChestESP::OnWorldRender() {
}


void ChestESP::OnRender(const RenderFrameContext&) {
    OnRender();
}

void ChestESP::OnRender() {
    if (g_chestOverlays.empty() || GetTickCount() - g_chestOverlayTick > 100) return;
    ImU32 color = IM_COL32(m_color[0], m_color[1], m_color[2], 210);
    for (const ChestOverlay& b : g_chestOverlays) {
        if (m_show2DBox)
            Draw2D(b, color, m_thickness, m_cornerMode);
        if (m_showLabel) {
            ImVec2 text = ImGui::CalcTextSize(b.label.c_str());
            ImVec2 p(b.min.x + (b.max.x - b.min.x - text.x) * 0.5f, b.min.y - text.y - 3.0f);
            ImGui::GetBackgroundDrawList()->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 180), b.label.c_str());
            ImGui::GetBackgroundDrawList()->AddText(p, IM_COL32(255, 230, 185, 240), b.label.c_str());
        }
    }
}

void ChestESP::DrawSettings() {
    ImGui::SliderFloat("Range", &m_range, 8.0f, 128.0f, "%.0f");
    ImGui::Checkbox("2D Box", &m_show2DBox);
    ImGui::Checkbox("3D Box", &m_show3DBox);
    ImGui::Checkbox("Corner Mode", &m_cornerMode);
    ImGui::Checkbox("Label", &m_showLabel);
    ImGui::Checkbox("Chests", &m_chests);
    ImGui::Checkbox("Ender Chests", &m_enderChests);
    ImGui::SliderFloat("Thickness", &m_thickness, 0.5f, 4.0f, "%.1f");
    ImGui::SliderInt("R", &m_color[0], 0, 255);
    ImGui::SliderInt("G", &m_color[1], 0, 255);
    ImGui::SliderInt("B", &m_color[2], 0, 255);
    ImGui::SliderInt("A", &m_color[3], 0, 255);
}

nlohmann::json ChestESP::SaveSettings() const {
    return {
        {"range", m_range}, {"show2DBox", m_show2DBox}, {"show3DBox", m_show3DBox},
        {"cornerMode", m_cornerMode}, {"showLabel", m_showLabel}, {"filled", m_filled},
        {"chests", m_chests}, {"enderChests", m_enderChests}, {"thickness", m_thickness},
        {"color", {m_color[0],m_color[1],m_color[2],m_color[3]}}
    };
}

void ChestESP::LoadSettings(const nlohmann::json& settings) {
    m_range = std::clamp(settings.value("range", m_range), 8.0f, 128.0f);
    m_show2DBox = settings.value("show2DBox", m_show2DBox);
    m_show3DBox = settings.value("show3DBox", m_show3DBox);
    m_cornerMode = settings.value("cornerMode", m_cornerMode);
    m_showLabel = settings.value("showLabel", m_showLabel);
    m_filled = settings.value("filled", m_filled);
    m_chests = settings.value("chests", m_chests);
    m_enderChests = settings.value("enderChests", m_enderChests);
    m_thickness = std::clamp(settings.value("thickness", m_thickness), 0.5f, 4.0f);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4)
        for (int i = 0; i < 4; ++i) m_color[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
}
