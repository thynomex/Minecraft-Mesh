#include "nametags.h"
#include "../../../../java/java.h"
#include "../../../../managers/antibot_manager.h"
#include "../../../../managers/friends_manager.h"
#include "../../../../managers/player_render_cache_manager.h"
#include "../../../../managers/render_entity_snapshot_manager.h"
#include "../../../../managers/target_manager.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/projection_helper.h"
#include "../../../../rendering/render_text_cache.h"
#include "../../../../rendering/world_render_batch.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../utilities/math/math.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"
#include <Windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

struct RenderProjection {
    double model[16];
    double projection[16];
    GLint viewport[4];
    double originX;
    double originY;
    double originZ;
    bool valid;
};

struct CachedNametagOverlay {
    ImVec2 screen;
    char label[160] = {};
    float health;
    float maxHealth;
    bool showHealth;
    bool friendState;
    bool markedTarget;
    ImVec2 textSize;
    float cachedFontSize;
};

static std::vector<CachedNametagOverlay> g_nametagOverlayCache;
static DWORD g_nametagOverlayCacheTick = 0;

static float ClampFloat(float value, float minValue, float maxValue) {
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

static double Interpolate(double last, double current, float partial) {
    if (std::fabs(last) < 0.00001 && std::fabs(current) > 0.00001)
        return current;
    return last + (current - last) * (double)partial;
}

static bool ProjectRenderPoint(const RenderProjection& projection, double x, double y, double z, ImVec2& out) {
    double in[4] = { x, y, z, 1.0 };
    double mv[4] = {};
    double clip[4] = {};

    for (int i = 0; i < 4; ++i) {
        mv[i] = in[0] * projection.model[0 * 4 + i] +
                in[1] * projection.model[1 * 4 + i] +
                in[2] * projection.model[2 * 4 + i] +
                in[3] * projection.model[3 * 4 + i];
    }

    for (int i = 0; i < 4; ++i) {
        clip[i] = mv[0] * projection.projection[0 * 4 + i] +
                  mv[1] * projection.projection[1 * 4 + i] +
                  mv[2] * projection.projection[2 * 4 + i] +
                  mv[3] * projection.projection[3 * 4 + i];
    }

    if (clip[3] <= 0.05)
        return false;

    double ndcX = clip[0] / clip[3];
    double ndcY = clip[1] / clip[3];
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY))
        return false;

    out.x = (float)(projection.viewport[0] + (1.0 + ndcX) * projection.viewport[2] * 0.5);
    out.y = (float)(projection.viewport[1] + (1.0 - ndcY) * projection.viewport[3] * 0.5);
    return true;
}

static bool ProjectNametagAnchor(const RenderProjection& projection,
                                 double x, double y, double z,
                                 float height, float yOffset,
                                 ImVec2& out) {
    return ProjectRenderPoint(projection, x, y + height + yOffset, z, out);
}

void Nametags::OnWorldRender(const RenderFrameContext& context, WorldRenderBatch&) {
    g_nametagOverlayCache.clear();
    g_nametagOverlayCacheTick = 0;
    if (!context.valid)
        return;

    PlayerRenderCacheOptions cacheOptions{};
    cacheOptions.needHealth = m_showHealth;
    PlayerRenderCacheManager::Build(context, cacheOptions);
    const auto& players = PlayerRenderCacheManager::Entries();
    if (players.empty())
        return;
    g_nametagOverlayCache.reserve(players.size());

    for (const PlayerRenderEntry& entity : players) {
        if (entity.bot || entity.dead)
            continue;
        double distSq = entity.distanceSq;
        if (m_maxDistance > 0.0f && distSq > (double)m_maxDistance * (double)m_maxDistance)
            continue;

        ImVec2 screen;
        if (!ProjectionHelper::ProjectPoint(context, entity.renderX, entity.renderY + entity.height + m_yOffset, entity.renderZ, screen))
            continue;

        const char* friendPrefix = entity.friendPlayer ? "[F] " : "";
        const char* targetPrefix = entity.markedTarget ? "[TARGET] " : "";
        double dist = m_showDistance ? std::sqrt(distSq) : 0.0;

        CachedNametagOverlay cached{};
        cached.screen = screen;
        if (m_showHealth && m_showDistance)
            snprintf(cached.label, sizeof(cached.label), "%s%s%s  %.0f HP  %.0fm",
                targetPrefix, friendPrefix, entity.name.c_str(), entity.health, dist);
        else if (m_showHealth)
            snprintf(cached.label, sizeof(cached.label), "%s%s%s  %.0f HP",
                targetPrefix, friendPrefix, entity.name.c_str(), entity.health);
        else if (m_showDistance)
            snprintf(cached.label, sizeof(cached.label), "%s%s%s  %.0fm",
                targetPrefix, friendPrefix, entity.name.c_str(), dist);
        else
            snprintf(cached.label, sizeof(cached.label), "%s%s%s",
                targetPrefix, friendPrefix, entity.name.c_str());
        cached.health = entity.health;
        cached.maxHealth = entity.maxHealth;
        cached.showHealth = m_showHealth;
        cached.friendState = entity.friendPlayer;
        cached.markedTarget = entity.markedTarget;
        cached.textSize = ImVec2(0.0f, 0.0f);
        cached.cachedFontSize = 0.0f;
        g_nametagOverlayCache.push_back(cached);
    }

    g_nametagOverlayCacheTick = GetTickCount();
}

static ImU32 HealthTextColor(float health, float maxHealth) {
    if (maxHealth <= 0.0f) maxHealth = 20.0f;
    float ratio = ClampFloat(health / maxHealth, 0.0f, 1.0f);
    if (ratio > 0.55f) return IM_COL32(235, 255, 244, 245);
    if (ratio > 0.25f) return IM_COL32(255, 215, 95, 245);
    return IM_COL32(255, 90, 95, 245);
}

void Nametags::OnWorldRender() {
}

void Nametags::OnWorldRender(const RenderFrameContext& context) {
    WorldRenderBatch localBatch;
    OnWorldRender(context, localBatch);
}

void Nametags::ContributeSnapshotOptions(RenderSnapshotOptions& options) const {
    if (!IsEnabled())
        return;
    options.players = true;
    options.playerLastPosition = true;
    options.playerBounds = true;
    options.playerDead = true;
    options.playerNames = true;
    options.playerFriendTarget = true;
    options.playerHealth = options.playerHealth || m_showHealth;
}

void Nametags::ContributePlayerRenderCacheOptions(PlayerRenderCacheOptions& options) const {
    if (!IsEnabled())
        return;
    options.needHealth = options.needHealth || m_showHealth;
}


void Nametags::OnRender(const RenderFrameContext&) {
    DWORD now = GetTickCount();
    if (!g_nametagOverlayCache.empty() && now - g_nametagOverlayCacheTick <= 100) {
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        ImFont* font = ImGui::GetFont();
        float fontSize = ImGui::GetFontSize() * ClampFloat(m_scale, 0.7f, 1.8f);
        float fontScale = fontSize / ImGui::GetFontSize();

        for (CachedNametagOverlay& cached : g_nametagOverlayCache) {
            const char* label = cached.label;
            if (cached.cachedFontSize != fontSize || cached.textSize.x <= 0.0f) {
                cached.textSize = RenderTextCache::Size(label, fontSize);
                cached.cachedFontSize = fontSize;
            }
            ImVec2 baseSize = cached.textSize;
            ImVec2 textSize(baseSize.x * fontScale, baseSize.y * fontScale);
            ImVec2 pos(cached.screen.x - textSize.x * 0.5f, cached.screen.y - textSize.y);
            if (m_background) {
                draw->AddRectFilled(ImVec2(pos.x - 5.0f, pos.y - 3.0f),
                    ImVec2(pos.x + textSize.x + 5.0f, pos.y + textSize.y + 3.0f),
                    cached.markedTarget ? IM_COL32(35, 8, 8, 190) : IM_COL32(5, 8, 8, 170), 4.0f);
                if (cached.markedTarget) {
                    draw->AddRect(ImVec2(pos.x - 9.0f, pos.y - 7.0f),
                        ImVec2(pos.x + textSize.x + 9.0f, pos.y + textSize.y + 7.0f),
                        IM_COL32(255, 80, 80, 135), 6.0f, 0, 2.0f);
                }
                draw->AddRect(ImVec2(pos.x - 5.0f, pos.y - 3.0f),
                    ImVec2(pos.x + textSize.x + 5.0f, pos.y + textSize.y + 3.0f),
                    cached.markedTarget ? IM_COL32(255, 90, 90, 150) :
                    cached.friendState ? IM_COL32(90, 190, 255, 130) : IM_COL32(155, 231, 183, 80), 4.0f, 0, 1.0f);
            }

            draw->AddText(font, fontSize, ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 180), label);
            draw->AddText(font, fontSize, pos,
                cached.markedTarget ? IM_COL32(255, 105, 105, 255) :
                cached.friendState ? IM_COL32(120, 200, 255, 255) :
                cached.showHealth ? HealthTextColor(cached.health, cached.maxHealth) : IM_COL32(235, 255, 244, 245),
                label);
        }
        return;
    }
}

void Nametags::OnRender() {
}


void Nametags::DrawSettings() {
    ImGui::Checkbox("Show Health", &m_showHealth);
    ImGui::Checkbox("Show Distance", &m_showDistance);
    ImGui::Checkbox("Background", &m_background);
    ImGui::SliderFloat("Scale", &m_scale, 0.7f, 1.8f, "%.2f");
    ImGui::SliderFloat("Y Offset", &m_yOffset, 0.15f, 1.2f, "%.2f");
    ImGui::SliderFloat("Max Distance", &m_maxDistance, 24.0f, 192.0f, "%.0f blocks");
}

nlohmann::json Nametags::SaveSettings() const {
    return {
        {"showHealth", m_showHealth},
        {"showDistance", m_showDistance},
        {"background", m_background},
        {"scale", m_scale},
        {"yOffset", m_yOffset},
        {"maxDistance", m_maxDistance}
    };
}

void Nametags::LoadSettings(const nlohmann::json& settings) {
    m_showHealth = settings.value("showHealth", m_showHealth);
    m_showDistance = settings.value("showDistance", m_showDistance);
    m_background = settings.value("background", m_background);
    m_scale = settings.value("scale", m_scale);
    m_yOffset = settings.value("yOffset", m_yOffset);
    m_maxDistance = settings.value("maxDistance", m_maxDistance);
}
