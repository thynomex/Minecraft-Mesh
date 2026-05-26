#include "render_entity_snapshot_manager.h"
#include "antibot_manager.h"
#include "friends_manager.h"
#include "target_manager.h"
#include "teams_manager.h"
#include "../modulehandler/modulehandler.h"
#include "../rendering/render_performance.h"
#include "../sdk/strayCache.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include "../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../sdk/net/minecraft/world/World.h"
#include "../utilities/logger.h"
#include <algorithm>
#include <unordered_map>

namespace {
std::vector<EntitySnapshot> g_entities;
std::vector<EntitySnapshot> g_players;
std::vector<EntitySnapshot> g_items;
std::vector<EntitySnapshot> g_projectiles;
int g_frameId = -1;
RenderSnapshotOptions g_options;
int g_runtimeClassFallbackBudget = 0;

jmethodID g_listSize = nullptr;
jmethodID g_listGet = nullptr;
jclass g_entityItemClass = nullptr;
jclass g_fireballClass = nullptr;
jclass g_largeFireballClass = nullptr;
jclass g_smallFireballClass = nullptr;
jclass g_pearlClass = nullptr;
jclass g_arrowClass = nullptr;
jclass g_snowballClass = nullptr;
jclass g_eggClass = nullptr;
jclass g_potionClass = nullptr;
jclass g_expBottleClass = nullptr;
jclass g_fishHookClass = nullptr;
jclass g_witherSkullClass = nullptr;
jclass g_throwableClass = nullptr;
jmethodID g_classGetName = nullptr;
jclass g_classClass = nullptr;
jmethodID g_getItemStack = nullptr;
jmethodID g_stackDisplayName = nullptr;
jfieldID g_stackSizeField = nullptr;

struct StringCacheEntry { std::string value; DWORD tick = 0; };
struct CharCacheEntry { char value = 0; DWORD tick = 0; };
struct BoolCacheEntry { bool value = false; DWORD tick = 0; };
std::unordered_map<std::string, StringCacheEntry> g_teamCache;
std::unordered_map<std::string, CharCacheEntry> g_colorCache;
std::unordered_map<std::string, BoolCacheEntry> g_botCache;
constexpr DWORD kTeamCacheMs = 500;
constexpr DWORD kColorCacheMs = 500;
constexpr DWORD kBotCacheMs = 250;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

jclass CacheClassAny(JNIEnv* env, jclass& target, std::initializer_list<const char*> names) {
    if (target || !env)
        return target;
    for (const char* name : names) {
        jclass local = StrayCache::FindClass(env, name);
        if (local && !env->ExceptionCheck()) {
            target = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            return target;
        }
        ClearJni(env);
    }
    return nullptr;
}

jclass CacheClassId(JNIEnv* env, jclass& target, McClassId id) {
    if (target || !env)
        return target;
    jclass resolved = MappingResolver::ResolveClass(env, id);
    if (resolved)
        target = (jclass)env->NewGlobalRef(resolved);
    return target;
}

bool EnsureList(JNIEnv* env) {
    if (!env || !StrayCache::listClass)
        return false;
    if (!g_listSize) {
        g_listSize = env->GetMethodID(StrayCache::listClass, "size", "()I");
        ClearJni(env);
    }
    if (!g_listGet) {
        g_listGet = env->GetMethodID(StrayCache::listClass, "get", "(I)Ljava/lang/Object;");
        ClearJni(env);
    }
    return g_listSize && g_listGet;
}

std::string JavaString(JNIEnv* env, jstring value) {
    if (!env || !value)
        return "";
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string out = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return out;
}

std::string StripFormatting(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == 0xC2 && i + 2 < text.size() && (unsigned char)text[i + 1] == 0xA7) {
            i += 2;
            continue;
        }
        if ((text[i] == '&' || (unsigned char)text[i] == 0xA7) && i + 1 < text.size()) {
            ++i;
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

std::string RuntimeClassName(JNIEnv* env, jobject obj) {
    if (!env || !obj)
        return "";
    if (!g_classClass) {
        jclass local = env->FindClass("java/lang/Class");
        if (local && !env->ExceptionCheck()) {
            g_classClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
        }
        ClearJni(env);
    }
    if (!g_classGetName && g_classClass) {
        g_classGetName = env->GetMethodID(g_classClass, "getName", "()Ljava/lang/String;");
        ClearJni(env);
    }
    if (!g_classGetName)
        return "";
    jclass cls = env->GetObjectClass(obj);
    jstring raw = cls ? (jstring)env->CallObjectMethod(cls, g_classGetName) : nullptr;
    ClearJni(env);
    std::string out = JavaString(env, raw);
    if (raw) env->DeleteLocalRef(raw);
    if (cls) env->DeleteLocalRef(cls);
    return out;
}

bool IsInstance(JNIEnv* env, jobject entity, jclass clazz) {
    return env && entity && clazz && env->IsInstanceOf(entity, clazz);
}

std::string CachedTeamName(jobject entity, const std::string& key) {
    DWORD now = GetTickCount();
    if (!key.empty()) {
        auto it = g_teamCache.find(key);
        if (it != g_teamCache.end() && now - it->second.tick <= kTeamCacheMs)
            return it->second.value;
    }
    std::string value = Entity::GetTeamName(entity);
    if (!key.empty()) {
        if (g_teamCache.size() > 256) g_teamCache.clear();
        g_teamCache[key] = { value, now };
    }
    return value;
}

char CachedNameColor(jobject entity, const std::string& key) {
    DWORD now = GetTickCount();
    if (!key.empty()) {
        auto it = g_colorCache.find(key);
        if (it != g_colorCache.end() && now - it->second.tick <= kColorCacheMs)
            return it->second.value;
    }
    char value = Entity::GetNameColorCode(entity);
    if (!key.empty()) {
        if (g_colorCache.size() > 256) g_colorCache.clear();
        g_colorCache[key] = { value, now };
    }
    return value;
}

bool CachedBot(jobject entity, const std::string& key) {
    if (!AntiBotManager::Enabled())
        return false;
    DWORD now = GetTickCount();
    if (!key.empty()) {
        auto it = g_botCache.find(key);
        if (it != g_botCache.end() && now - it->second.tick <= kBotCacheMs)
            return it->second.value;
    }
    bool value = AntiBotManager::IsBot(entity);
    if (!key.empty()) {
        if (g_botCache.size() > 256) g_botCache.clear();
        g_botCache[key] = { value, now };
    }
    return value;
}

SnapshotEntityKind Classify(JNIEnv* env, jobject entity, const RenderSnapshotOptions& options, std::string& className) {
    if (options.players && (MappingResolver::IsInstance(env, entity, McClassId::EntityPlayer) ||
        IsInstance(env, entity, StrayCache::entityPlayerClass)))
        return SnapshotEntityKind::Player;

    if (options.items)
        CacheClassId(env, g_entityItemClass, McClassId::EntityItem);
    if (options.projectiles) {
        CacheClassId(env, g_fireballClass, McClassId::EntityFireball);
        CacheClassId(env, g_largeFireballClass, McClassId::EntityLargeFireball);
        CacheClassId(env, g_smallFireballClass, McClassId::EntitySmallFireball);
        CacheClassId(env, g_pearlClass, McClassId::EntityEnderPearl);
        CacheClassId(env, g_arrowClass, McClassId::EntityArrow);
        CacheClassId(env, g_snowballClass, McClassId::EntitySnowball);
        CacheClassId(env, g_throwableClass, McClassId::EntityThrowable);
        CacheClassId(env, g_eggClass, McClassId::EntityEgg);
        CacheClassId(env, g_expBottleClass, McClassId::EntityExpBottle);
        CacheClassId(env, g_potionClass, McClassId::EntityPotion);
        CacheClassId(env, g_witherSkullClass, McClassId::EntityWitherSkull);
        CacheClassId(env, g_fishHookClass, McClassId::EntityFishHook);
    }

    if (options.items && IsInstance(env, entity, g_entityItemClass))
        return SnapshotEntityKind::Item;
    if (options.projectiles && (IsInstance(env, entity, g_fireballClass) ||
        IsInstance(env, entity, g_largeFireballClass) || IsInstance(env, entity, g_smallFireballClass)))
        return SnapshotEntityKind::Fireball;
    if (options.projectiles && IsInstance(env, entity, g_pearlClass))
        return SnapshotEntityKind::Pearl;
    if (options.projectiles && IsInstance(env, entity, g_arrowClass))
        return SnapshotEntityKind::Arrow;
    if (options.projectiles && IsInstance(env, entity, g_snowballClass))
        return SnapshotEntityKind::Snowball;
    if (options.projectiles && IsInstance(env, entity, g_eggClass))
        return SnapshotEntityKind::Egg;
    if (options.projectiles && IsInstance(env, entity, g_potionClass))
        return SnapshotEntityKind::Potion;
    if (options.projectiles && IsInstance(env, entity, g_expBottleClass))
        return SnapshotEntityKind::ExpBottle;
    if (options.projectiles && IsInstance(env, entity, g_fishHookClass))
        return SnapshotEntityKind::FishHook;
    if (options.projectiles && IsInstance(env, entity, g_witherSkullClass))
        return SnapshotEntityKind::WitherSkull;
    if (options.projectiles && IsInstance(env, entity, g_throwableClass))
        return SnapshotEntityKind::Throwable;

    if (!options.projectiles && (!options.items || g_entityItemClass))
        return SnapshotEntityKind::Other;

    if (g_runtimeClassFallbackBudget <= 0)
        return SnapshotEntityKind::Other;
    --g_runtimeClassFallbackBudget;

    className = RuntimeClassName(env, entity);
    auto cacheRuntimeClass = [&](jclass& target) {
        if (!target && env && entity) {
            jclass cls = env->GetObjectClass(entity);
            if (cls) {
                target = (jclass)env->NewGlobalRef(cls);
                env->DeleteLocalRef(cls);
            }
        }
    };

    if (options.items && (className.find("EntityItem") != std::string::npos || className == "uz")) {
        cacheRuntimeClass(g_entityItemClass);
        return SnapshotEntityKind::Item;
    }
    if (options.projectiles && (className.find("Fireball") != std::string::npos ||
        className == "ws" || className == "wu" || className == "ww")) {
        cacheRuntimeClass(g_fireballClass);
        return SnapshotEntityKind::Fireball;
    }
    if (options.projectiles && (className.find("EnderPearl") != std::string::npos || className.find("Pearl") != std::string::npos || className == "xa")) {
        cacheRuntimeClass(g_pearlClass);
        return SnapshotEntityKind::Pearl;
    }
    if (options.projectiles && (className.find("EntityArrow") != std::string::npos || className == "wq")) {
        cacheRuntimeClass(g_arrowClass);
        return SnapshotEntityKind::Arrow;
    }
    if (options.projectiles && (className.find("EntitySnowball") != std::string::npos || className == "wx")) {
        cacheRuntimeClass(g_snowballClass);
        return SnapshotEntityKind::Snowball;
    }
    if (options.projectiles && (className.find("EntityEgg") != std::string::npos || className == "wz")) {
        cacheRuntimeClass(g_eggClass);
        return SnapshotEntityKind::Egg;
    }
    if (options.projectiles && (className.find("EntityPotion") != std::string::npos || className == "xc")) {
        cacheRuntimeClass(g_potionClass);
        return SnapshotEntityKind::Potion;
    }
    if (options.projectiles && (className.find("EntityExpBottle") != std::string::npos || className == "xb")) {
        cacheRuntimeClass(g_expBottleClass);
        return SnapshotEntityKind::ExpBottle;
    }
    if (options.projectiles && (className.find("EntityFishHook") != std::string::npos || className == "ur")) {
        cacheRuntimeClass(g_fishHookClass);
        return SnapshotEntityKind::FishHook;
    }
    if (options.projectiles && (className.find("EntityWitherSkull") != std::string::npos || className == "xd")) {
        cacheRuntimeClass(g_witherSkullClass);
        return SnapshotEntityKind::WitherSkull;
    }
    if (options.projectiles && (className.find("EntityThrowable") != std::string::npos || className == "wy")) {
        cacheRuntimeClass(g_throwableClass);
        return SnapshotEntityKind::Throwable;
    }
    return SnapshotEntityKind::Other;
}

jobject GetEntityItem(JNIEnv* env, jobject entity) {
    if (!env || !entity)
        return nullptr;
    if (!g_getItemStack) {
        jclass cls = env->GetObjectClass(entity);
        const char* names[] = { "func_92059_d", "getEntityItem", "l", "d" };
        const char* sigs[] = { "()Lzx;", "()Lnet/minecraft/item/ItemStack;" };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                g_getItemStack = MappingResolver::Method(env, cls, { name }, sig);
                if (g_getItemStack) break;
            }
            if (g_getItemStack) break;
        }
        if (cls) env->DeleteLocalRef(cls);
    }
    jobject stack = g_getItemStack ? env->CallObjectMethod(entity, g_getItemStack) : nullptr;
    ClearJni(env);
    return stack;
}

void FillItem(JNIEnv* env, jobject entity, EntitySnapshot& snap, const RenderSnapshotOptions& options) {
    if (!options.itemLabels && !options.itemCounts) {
        snap.itemName = "Item";
        snap.stackSize = 1;
        return;
    }
    jobject stack = GetEntityItem(env, entity);
    if (!stack) {
        snap.itemName = "Item";
        return;
    }
    jclass cls = env->GetObjectClass(stack);
    if (cls && !g_stackDisplayName) {
        const char* names[] = { "func_82833_r", "getDisplayName", "q" };
        for (const char* name : names) {
            g_stackDisplayName = MappingResolver::Method(env, cls, { name }, "()Ljava/lang/String;");
            if (g_stackDisplayName) break;
        }
    }
    if (cls && !g_stackSizeField) {
        const char* names[] = { "field_77994_a", "stackSize", "b" };
        for (const char* name : names) {
            g_stackSizeField = MappingResolver::Field(env, cls, { name }, "I");
            if (g_stackSizeField) break;
        }
    }
    if (options.itemLabels) {
        jstring raw = g_stackDisplayName ? (jstring)env->CallObjectMethod(stack, g_stackDisplayName) : nullptr;
        ClearJni(env);
        snap.itemName = StripFormatting(JavaString(env, raw));
        if (snap.itemName.empty()) snap.itemName = "Item";
        if (raw) env->DeleteLocalRef(raw);
    } else {
        snap.itemName = "Item";
    }
    snap.stackSize = (options.itemCounts && g_stackSizeField) ? env->GetIntField(stack, g_stackSizeField) : 1;
    ClearJni(env);
    if (snap.stackSize < 1) snap.stackSize = 1;
    if (cls) env->DeleteLocalRef(cls);
    env->DeleteLocalRef(stack);
}

void FillCommon(jobject entity, EntitySnapshot& snap, const RenderSnapshotOptions& options) {
    snap.entityId = Entity::GetEntityId(entity);
    snap.x = Entity::GetPosX(entity);
    snap.y = Entity::GetPosY(entity);
    snap.z = Entity::GetPosZ(entity);
    snap.lastX = snap.x;
    snap.lastY = snap.y;
    snap.lastZ = snap.z;

    bool needsLast = (snap.kind == SnapshotEntityKind::Item && options.itemLastPosition) ||
        (snap.kind != SnapshotEntityKind::Player && snap.kind != SnapshotEntityKind::Item && options.projectiles) ||
        (snap.kind == SnapshotEntityKind::Player &&
            (options.playerLastPosition || options.playerHealth || options.playerHurtTime || options.playerSkeleton || options.playerNames || options.playerFriendTarget || options.playerTeams));
    bool needsBounds = (snap.kind == SnapshotEntityKind::Item && options.itemBounds) ||
        (snap.kind != SnapshotEntityKind::Player && snap.kind != SnapshotEntityKind::Item && options.projectiles) ||
        (snap.kind == SnapshotEntityKind::Player &&
            (options.playerBounds || options.playerHealth || options.playerHurtTime || options.playerSkeleton || options.playerNames || options.playerFriendTarget || options.playerTeams));

    if (needsLast) {
        snap.lastX = Entity::GetLastTickPosX(entity);
        snap.lastY = Entity::GetLastTickPosY(entity);
        snap.lastZ = Entity::GetLastTickPosZ(entity);
    }
    if (needsBounds) {
        snap.width = Entity::GetWidth(entity);
        snap.height = Entity::GetHeight(entity);
    }
    if (snap.kind == SnapshotEntityKind::Player) {
        snap.dead = Entity::IsDead(entity);
        if (options.playerInvisible)
            snap.invisible = Entity::IsInvisible(entity);
        if (options.playerSkeleton || options.playerRotation) {
            snap.yaw = Entity::GetRotationYaw(entity);
            snap.pitch = Entity::GetRotationPitch(entity);
        }
        if (options.playerSkeleton) {
            snap.sneaking = Entity::IsSneaking(entity);
        }
    }
}

RenderSnapshotOptions AggregateOptions() {
    RenderSnapshotOptions options{};
    for (const auto& module : ModuleManager::GetModules()) {
        if (module && module->IsEnabled())
            module->ContributeSnapshotOptions(options);
    }
    return options;
}
}

void RenderEntitySnapshotManager::Build(const RenderFrameContext& context) {
    if (g_frameId == context.frameId)
        return;
    g_frameId = context.frameId;
    g_players.clear();
    g_items.clear();
    g_projectiles.clear();
    g_options = AggregateOptions();
    g_runtimeClassFallbackBudget = 16;
    if (!g_options.players && !g_options.items && !g_options.projectiles)
        return;

    JNIEnv* env = context.env;
    if (!context.valid || !env || !context.world || !context.localPlayer || !EnsureList(env))
        return;
    bool perfDebug = RenderPerformance::Enabled();
    double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;

    jobject list = World::GetLoadedEntityList(context.world);
    if (!list) {
        if (perfDebug) RenderPerformance::AddEntitySnapshot(RenderPerformance::NowMs() - startMs, 0, 0, 0, 0);
        return;
    }

    jint count = env->CallIntMethod(list, g_listSize);
    ClearJni(env);
    if (count <= 0) {
        env->DeleteLocalRef(list);
        if (perfDebug) RenderPerformance::AddEntitySnapshot(RenderPerformance::NowMs() - startMs, 0, 0, 0, 0);
        return;
    }

    g_players.reserve((size_t)count);
    g_items.reserve(32);
    g_projectiles.reserve(16);

    std::string localTeam;
    char localColor = 0;
    if (g_options.playerTeams) {
        if (TeamsManager::MatchScoreboard())
            localTeam = CachedTeamName(context.localPlayer, "__local");
        if (TeamsManager::MatchNameColor())
            localColor = CachedNameColor(context.localPlayer, "__local");
    }

    env->PushLocalFrame(64);
    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(list, g_listGet, i);
        ClearJni(env);
        if (!entity)
            continue;
        if (env->IsSameObject(entity, context.localPlayer)) {
            env->DeleteLocalRef(entity);
            continue;
        }

        std::string className;
        EntitySnapshot snap{};
        snap.kind = Classify(env, entity, g_options, className);
        if (snap.kind == SnapshotEntityKind::Other) {
            env->DeleteLocalRef(entity);
            continue;
        }

        FillCommon(entity, snap, g_options);
        if (snap.width <= 0.01f) snap.width = snap.kind == SnapshotEntityKind::Item ? 0.25f : 0.6f;
        if (snap.height <= 0.01f) snap.height = snap.kind == SnapshotEntityKind::Item ? 0.25f : 1.8f;

        if (snap.kind == SnapshotEntityKind::Player) {
            snap.name = (g_options.playerNames || g_options.playerFriendTarget || g_options.playerTeams) ? Entity::GetName(entity) : "";
            snap.bot = CachedBot(entity, snap.name);
            if (g_options.playerFriendTarget) {
                snap.friendPlayer = FriendsManager::IsFriend(snap.name);
                snap.markedTarget = TargetManager::IsMarkedTarget(snap.name);
            }
            if (g_options.playerTeams) {
                if (TeamsManager::TreatFriendsAsTeam() && FriendsManager::IsFriend(snap.name)) {
                    snap.teamPlayer = true;
                } else if (TeamsManager::MatchScoreboard() && !localTeam.empty()) {
                    std::string targetTeam = CachedTeamName(entity, snap.name);
                    snap.teamPlayer = !targetTeam.empty() && targetTeam == localTeam;
                }
                if (!snap.teamPlayer && (TeamsManager::MatchNameColor() || !TeamsManager::ManualColors().empty())) {
                    char targetColor = CachedNameColor(entity, snap.name);
                    snap.teamPlayer = (TeamsManager::MatchNameColor() && localColor != 0 && localColor == targetColor) ||
                        (targetColor != 0 && TeamsManager::IsManualColor(targetColor));
                }
            }
            if (g_options.playerHealth) {
                snap.health = EntityLivingBase::GetHealth(entity);
                snap.maxHealth = EntityLivingBase::GetMaxHealth(entity);
            }
            if (g_options.playerHurtTime) {
                snap.hurtTime = EntityLivingBase::GetHurtTime(entity);
            }
            if (g_options.playerSkeleton) {
                snap.bodyYaw = EntityLivingBase::GetRenderYawOffset(entity);
                snap.prevBodyYaw = EntityLivingBase::GetPrevRenderYawOffset(entity);
                snap.headYaw = EntityLivingBase::GetRotationYawHead(entity);
                snap.prevHeadYaw = EntityLivingBase::GetPrevRotationYawHead(entity);
                snap.limbSwing = EntityLivingBase::GetLimbSwing(entity);
                snap.limbSwingAmount = EntityLivingBase::GetLimbSwingAmount(entity);
                snap.prevLimbSwingAmount = EntityLivingBase::GetPrevLimbSwingAmount(entity);
                snap.swingProgress = EntityLivingBase::GetSwingProgress(entity, context.partialTicks);
            }
            g_players.push_back(snap);
        } else if (snap.kind == SnapshotEntityKind::Item) {
            FillItem(env, entity, snap, g_options);
            g_items.push_back(snap);
        } else {
            if (g_options.projectileMotion) {
                snap.motionX = Entity::GetMotionX(entity);
                snap.motionY = Entity::GetMotionY(entity);
                snap.motionZ = Entity::GetMotionZ(entity);
            }
            switch (snap.kind) {
            case SnapshotEntityKind::Fireball: snap.projectileLabel = "Fireball"; break;
            case SnapshotEntityKind::Pearl: snap.projectileLabel = "Pearl"; break;
            case SnapshotEntityKind::Arrow: snap.projectileLabel = "Arrow"; break;
            case SnapshotEntityKind::Snowball: snap.projectileLabel = "Snowball"; break;
            case SnapshotEntityKind::Egg: snap.projectileLabel = "Egg"; break;
            case SnapshotEntityKind::Potion: snap.projectileLabel = "Potion"; break;
            case SnapshotEntityKind::ExpBottle: snap.projectileLabel = "XP Bottle"; break;
            case SnapshotEntityKind::FishHook: snap.projectileLabel = "Fish Hook"; break;
            case SnapshotEntityKind::WitherSkull: snap.projectileLabel = "Wither Skull"; break;
            default: snap.projectileLabel = "Projectile"; break;
            }
            g_projectiles.push_back(snap);
        }

        env->DeleteLocalRef(entity);
        if ((i % 48) == 47)
            env->PopLocalFrame(nullptr), env->PushLocalFrame(64);
    }
    env->PopLocalFrame(nullptr);
    env->DeleteLocalRef(list);
    int total = (int)(g_players.size() + g_items.size() + g_projectiles.size());
    if (perfDebug) {
        RenderPerformance::AddEntitySnapshot(RenderPerformance::NowMs() - startMs, total,
            (int)g_players.size(), (int)g_items.size(), (int)g_projectiles.size());
    }
}

const std::vector<EntitySnapshot>& RenderEntitySnapshotManager::Entities() { return g_entities; }
const std::vector<EntitySnapshot>& RenderEntitySnapshotManager::Players() { return g_players; }
const std::vector<EntitySnapshot>& RenderEntitySnapshotManager::Items() { return g_items; }
const std::vector<EntitySnapshot>& RenderEntitySnapshotManager::Projectiles() { return g_projectiles; }
int RenderEntitySnapshotManager::FrameId() { return g_frameId; }
