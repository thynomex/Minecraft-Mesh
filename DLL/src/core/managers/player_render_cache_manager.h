#pragma once

#include "../rendering/projection_helper.h"
#include "../rendering/render_context.h"
#include "render_entity_snapshot_manager.h"
#include <vector>

struct PlayerRenderCacheOptions {
    bool needProjectedBox = false;
    bool needNametagAnchor = false;
    bool needPointerAngles = false;
    bool needRadarCoords = false;
    bool needHealth = false;
    bool needHurtTime = false;
};

struct PlayerRenderEntry {
    const EntitySnapshot* source = nullptr;

    std::string name;
    bool friendPlayer = false;
    bool teamPlayer = false;
    bool markedTarget = false;
    bool bot = false;
    bool dead = false;

    double distanceSq = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    double dz = 0.0;
    double renderX = 0.0;
    double renderY = 0.0;
    double renderZ = 0.0;

    float width = 0.6f;
    float height = 1.8f;
    float health = 20.0f;
    float maxHealth = 20.0f;
    int hurtTime = 0;

    bool hasProjectedBox = false;
    RenderProjectedBounds box;
    bool hasNametagAnchor = false;
    ImVec2 nametagAnchor;

    float pointerDelta = 0.0f;
    bool pointerOutOfFov = false;
    float radarX = 0.0f;
    float radarY = 0.0f;
};

class PlayerRenderCacheManager {
public:
    static void Build(const RenderFrameContext& context, const PlayerRenderCacheOptions& options);
    static const std::vector<PlayerRenderEntry>& Entries();
    static int FrameId();
};
