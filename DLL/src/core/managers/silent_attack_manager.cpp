#include "silent_attack_manager.h"
#include "friends_manager.h"
#include "../java/java.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/strayCache.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include "../sdk/net/minecraft/world/World.h"
#include "../sdk/net/minecraft/util/Vec3.h"
#include "../modulehandler/modules/combat/sprintreset/sprintreset.h"
#include "../utilities/logger.h"
#include <Windows.h>
#include <chrono>
#include <mutex>

namespace {
std::mutex g_mutex;
int g_entityId = 0;
std::string g_name;
double g_hitX = 0.0;
double g_hitY = 0.0;
double g_hitZ = 0.0;
DWORD g_lastSet = 0;
bool g_pendingClick = false;

jmethodID g_listSize = nullptr;
jmethodID g_listGet = nullptr;
jfieldID g_objectMouseOverField = nullptr;
jfieldID g_pointedEntityField = nullptr;
jmethodID g_clickMouseMethod = nullptr;
jmethodID g_mopEntityCtor = nullptr;
bool g_loggedResolveFailure = false;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

bool FreshTargetLocked() {
    return g_entityId != 0 && GetTickCount() - g_lastSet < 350;
}

bool CopyFreshTarget(int& entityId, std::string& name, double& hitX, double& hitY, double& hitZ) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!FreshTargetLocked())
        return false;
    entityId = g_entityId;
    name = g_name;
    hitX = g_hitX;
    hitY = g_hitY;
    hitZ = g_hitZ;
    return true;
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

jobject ResolveTarget(JNIEnv* env, int wantedId, const std::string& wantedName) {
    if (!env || !EnsureList(env) || wantedId == 0)
        return nullptr;

    jobject world = Minecraft::GetTheWorld();
    jobject list = world ? World::GetLoadedEntityList(world) : nullptr;
    if (!list) {
        if (world) env->DeleteLocalRef(world);
        return nullptr;
    }

    jobject result = nullptr;
    std::string normalized = FriendsManager::Normalize(wantedName);
    jint count = env->CallIntMethod(list, g_listSize);
    ClearJni(env);
    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(list, g_listGet, i);
        ClearJni(env);
        if (!entity)
            continue;
        bool match = Entity::GetEntityId(entity) == wantedId;
        if (!match && !normalized.empty())
            match = FriendsManager::Normalize(Entity::GetName(entity)) == normalized;
        if (match) {
            result = entity;
            break;
        }
        env->DeleteLocalRef(entity);
    }

    env->DeleteLocalRef(list);
    env->DeleteLocalRef(world);
    return result;
}

bool EnsureMinecraftFields(JNIEnv* env) {
    if (!env || !StrayCache::minecraftClass)
        return false;
    if (!g_objectMouseOverField) {
        g_objectMouseOverField = MappingResolver::Field(env, StrayCache::minecraftClass,
            { "s", "field_71476_x", "objectMouseOver" }, "Lauh;");
        if (!g_objectMouseOverField)
            g_objectMouseOverField = MappingResolver::Field(env, StrayCache::minecraftClass,
                { "field_71476_x", "objectMouseOver" }, "Lnet/minecraft/util/MovingObjectPosition;");
        ClearJni(env);
    }
    if (!g_pointedEntityField) {
        g_pointedEntityField = MappingResolver::Field(env, StrayCache::minecraftClass,
            { "i", "field_147125_j", "pointedEntity" }, "Lpk;");
        if (!g_pointedEntityField)
            g_pointedEntityField = MappingResolver::Field(env, StrayCache::minecraftClass,
                { "field_147125_j", "pointedEntity" }, "Lnet/minecraft/entity/Entity;");
        ClearJni(env);
    }
    if (!g_clickMouseMethod) {
        g_clickMouseMethod = MappingResolver::Method(env, StrayCache::minecraftClass,
            { "aw", "func_147116_af", "clickMouse", "af", "aE" }, "()V");
        ClearJni(env);
    }
    return g_objectMouseOverField && g_pointedEntityField && g_clickMouseMethod;
}

jobject NewEntityHitResult(JNIEnv* env, jobject entity, double hitX, double hitY, double hitZ) {
    if (!env || !entity)
        return nullptr;

    jclass mopClass = MappingResolver::ResolveClass(env, McClassId::MovingObjectPosition);
    if (!mopClass)
        return nullptr;

    jobject hitVec = Vec3::New(hitX, hitY, hitZ);
    if (!g_mopEntityCtor && hitVec) {
        g_mopEntityCtor = env->GetMethodID(mopClass, "<init>", "(Lpk;Laui;)V");
        if (!g_mopEntityCtor)
            g_mopEntityCtor = env->GetMethodID(mopClass, "<init>",
                "(Lnet/minecraft/entity/Entity;Lnet/minecraft/util/Vec3;)V");
        ClearJni(env);
    }

    jobject result = nullptr;
    if (g_mopEntityCtor && hitVec)
        result = env->NewObject(mopClass, g_mopEntityCtor, entity, hitVec);
    if ((!result || env->ExceptionCheck())) {
        ClearJni(env);
        jmethodID simpleCtor = env->GetMethodID(mopClass, "<init>", "(Lpk;)V");
        if (!simpleCtor)
            simpleCtor = env->GetMethodID(mopClass, "<init>", "(Lnet/minecraft/entity/Entity;)V");
        ClearJni(env);
        if (simpleCtor)
            result = env->NewObject(mopClass, simpleCtor, entity);
    }
    ClearJni(env);
    if (hitVec) env->DeleteLocalRef(hitVec);
    return result;
}
}

void SilentAttackManager::SetTarget(int entityId, const std::string& name, double hitX, double hitY, double hitZ) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_entityId = entityId;
    g_name = name;
    g_hitX = hitX;
    g_hitY = hitY;
    g_hitZ = hitZ;
    g_lastSet = GetTickCount();
}

void SilentAttackManager::ClearTarget() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_entityId = 0;
    g_name.clear();
    g_pendingClick = false;
}

bool SilentAttackManager::HasTarget() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return FreshTargetLocked();
}

bool SilentAttackManager::HasPendingClick() {
    return false;
}

bool SilentAttackManager::RequestClick() {
    if (!HasTarget())
        return false;
    return TryClick();
}

void SilentAttackManager::Pump() {
}

bool SilentAttackManager::TryClick() {
    JNIEnv* env = Java::GetEnv();
    jobject mc = Minecraft::GetInstance();
    int wantedId = 0;
    std::string wantedName;
    double hitX = 0.0, hitY = 0.0, hitZ = 0.0;
    if (!CopyFreshTarget(wantedId, wantedName, hitX, hitY, hitZ))
        return false;

    if (!env || !mc || !EnsureMinecraftFields(env))
        return false;

    jobject target = ResolveTarget(env, wantedId, wantedName);
    if (!target) {
        if (!g_loggedResolveFailure) {
            Logger::Warn("SilentAttack: target entity could not be resolved");
            g_loggedResolveFailure = true;
        }
        return false;
    }

    jobject hitResult = NewEntityHitResult(env, target, hitX, hitY, hitZ);
    if (!hitResult) {
        env->DeleteLocalRef(target);
        return false;
    }

    jobject oldMouseOver = env->GetObjectField(mc, g_objectMouseOverField);
    jobject oldPointed = env->GetObjectField(mc, g_pointedEntityField);
    ClearJni(env);

    env->SetObjectField(mc, g_objectMouseOverField, hitResult);
    env->SetObjectField(mc, g_pointedEntityField, target);
    ClearJni(env);
    env->CallVoidMethod(mc, g_clickMouseMethod);
    bool ok = !env->ExceptionCheck();
    ClearJni(env);
    env->SetObjectField(mc, g_objectMouseOverField, oldMouseOver);
    env->SetObjectField(mc, g_pointedEntityField, oldPointed);
    ClearJni(env);

    if (oldMouseOver) env->DeleteLocalRef(oldMouseOver);
    if (oldPointed) env->DeleteLocalRef(oldPointed);
    env->DeleteLocalRef(hitResult);
    env->DeleteLocalRef(target);
    if (ok)
        SprintReset::NotifyAttack(std::chrono::steady_clock::now(), true);
    return ok;
}
