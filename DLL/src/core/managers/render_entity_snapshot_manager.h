#pragma once

#include "../rendering/render_context.h"
#include <string>
#include <vector>

enum class SnapshotEntityKind {
    Player,
    Item,
    Fireball,
    Pearl,
    Arrow,
    Snowball,
    Egg,
    Potion,
    ExpBottle,
    FishHook,
    WitherSkull,
    Throwable,
    Other
};

struct EntitySnapshot {
    SnapshotEntityKind kind = SnapshotEntityKind::Other;
    std::string name;
    std::string itemName;
    const char* projectileLabel = "";
    int entityId = 0;
    int stackSize = 1;

    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double lastX = 0.0;
    double lastY = 0.0;
    double lastZ = 0.0;
    double motionX = 0.0;
    double motionY = 0.0;
    double motionZ = 0.0;

    float width = 0.6f;
    float height = 1.8f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float bodyYaw = 0.0f;
    float prevBodyYaw = 0.0f;
    float headYaw = 0.0f;
    float prevHeadYaw = 0.0f;
    float limbSwing = 0.0f;
    float limbSwingAmount = 0.0f;
    float prevLimbSwingAmount = 0.0f;
    float swingProgress = 0.0f;
    float health = 20.0f;
    float maxHealth = 20.0f;

    int ticksExisted = 0;
    int hurtTime = 0;
    bool dead = false;
    bool invisible = false;
    bool sneaking = false;
    bool bot = false;
    bool friendPlayer = false;
    bool teamPlayer = false;
    bool markedTarget = false;
};

struct RenderSnapshotOptions {
    bool players = false;
    bool items = false;
    bool projectiles = false;

    bool playerLastPosition = false;
    bool playerBounds = false;
    bool playerRotation = false;
    bool playerDead = false;
    bool playerInvisible = false;
    bool playerNames = false;
    bool playerHealth = false;
    bool playerHurtTime = false;
    bool playerSkeleton = false;
    bool playerFriendTarget = false;
    bool playerTeams = false;
    bool itemLabels = false;
    bool itemCounts = false;
    bool itemLastPosition = false;
    bool itemBounds = false;
    bool projectileMotion = false;
};

class RenderEntitySnapshotManager {
public:
    static void Build(const RenderFrameContext& context);
    static const std::vector<EntitySnapshot>& Entities();
    static const std::vector<EntitySnapshot>& Players();
    static const std::vector<EntitySnapshot>& Items();
    static const std::vector<EntitySnapshot>& Projectiles();
    static int FrameId();
};
