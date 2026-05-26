#include "sprintreset.h"
#include "../../../../java/java.h"
#include "../../../../managers/silent_rotation_manager.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/client/entity/EntityPlayerSP.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../utilities/item_utils.h"
#include "imgui.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#undef min
#undef max
#include <algorithm>
#include <atomic>
#include <cmath>

namespace {
std::atomic<unsigned long long> g_attackSerial{ 0 };
std::atomic<unsigned long long> g_confirmedAttackSerial{ 0 };
std::atomic<int> g_movementBlockTicks{ 0 };
std::atomic<int> g_sneakTicks{ 0 };

jfieldID g_inputStrafe = nullptr;
jfieldID g_inputForward = nullptr;
jfieldID g_inputSneak = nullptr;
jfieldID g_mouseOverType = nullptr;
jfieldID g_pointedEntity = nullptr;
jmethodID g_enumOrdinal = nullptr;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

jfieldID MovementFloatField(JNIEnv* env, jobject input, jfieldID& cache, std::initializer_list<const char*> names) {
    if (cache)
        return cache;
    jclass cls = env && input ? env->GetObjectClass(input) : nullptr;
    cache = MappingResolver::Field(env, cls, names, "F");
    if (cls) env->DeleteLocalRef(cls);
    ClearJni(env);
    return cache;
}

jfieldID MovementBoolField(JNIEnv* env, jobject input, jfieldID& cache, std::initializer_list<const char*> names) {
    if (cache)
        return cache;
    jclass cls = env && input ? env->GetObjectClass(input) : nullptr;
    cache = MappingResolver::Field(env, cls, names, "Z");
    if (cls) env->DeleteLocalRef(cls);
    ClearJni(env);
    return cache;
}

bool ChancePass(int chance, std::mt19937& rng) {
    chance = std::clamp(chance, 0, 100);
    if (chance >= 100)
        return true;
    std::uniform_int_distribution<int> dist(1, 100);
    return dist(rng) <= chance;
}

bool IsEntityMouseOver(JNIEnv* env, jobject mouseOver) {
    if (!env || !mouseOver)
        return false;

    jclass mouseOverClass = env->GetObjectClass(mouseOver);
    if (!mouseOverClass)
        return false;

    if (!g_mouseOverType) {
        const char* sigs[] = {
            "Lauh$a;",
            "Lnet/minecraft/util/MovingObjectPosition$MovingObjectType;",
            "Ljava/lang/Object;"
        };
        for (const char* sig : sigs) {
            g_mouseOverType = MappingResolver::Field(env, mouseOverClass,
                { "a", "field_72313_a", "typeOfHit" }, sig);
            ClearJni(env);
            if (g_mouseOverType)
                break;
        }
    }

    bool entityHit = false;
    if (g_mouseOverType) {
        jobject type = env->GetObjectField(mouseOver, g_mouseOverType);
        ClearJni(env);
        if (type) {
            jclass enumClass = env->GetObjectClass(type);
            if (enumClass && !g_enumOrdinal) {
                g_enumOrdinal = env->GetMethodID(enumClass, "ordinal", "()I");
                ClearJni(env);
            }
            if (g_enumOrdinal)
                entityHit = env->CallIntMethod(type, g_enumOrdinal) == 2;
            ClearJni(env);
            if (enumClass) env->DeleteLocalRef(enumClass);
            env->DeleteLocalRef(type);
        }
    }

    env->DeleteLocalRef(mouseOverClass);
    return entityHit;
}

jobject CurrentPointedEntity(JNIEnv* env) {
    if (!env || !StrayCache::minecraftClass)
        return nullptr;

    jobject mc = Minecraft::GetInstance();
    if (!mc)
        return nullptr;

    if (!g_pointedEntity) {
        g_pointedEntity = MappingResolver::Field(env, StrayCache::minecraftClass,
            { "i", "field_147125_j", "pointedEntity" }, "Lpk;");
        if (!g_pointedEntity)
            g_pointedEntity = MappingResolver::Field(env, StrayCache::minecraftClass,
                { "field_147125_j", "pointedEntity" }, "Lnet/minecraft/entity/Entity;");
        ClearJni(env);
    }

    jobject entity = g_pointedEntity ? env->GetObjectField(mc, g_pointedEntity) : nullptr;
    ClearJni(env);
    return entity;
}

bool IsLookingAtEntity(JNIEnv* env) {
    jobject mouseOver = Minecraft::GetObjectMouseOver();
    bool entityHit = IsEntityMouseOver(env, mouseOver);
    if (mouseOver)
        env->DeleteLocalRef(mouseOver);
    return entityHit;
}
}

void SprintReset::NotifyAttack(std::chrono::steady_clock::time_point, bool confirmedEntityHit) {
    g_attackSerial.fetch_add(1, std::memory_order_relaxed);
    if (confirmedEntityHit)
        g_confirmedAttackSerial.fetch_add(1, std::memory_order_relaxed);
}

void SprintReset::ApplyMovementInput(JNIEnv* env, jobject input) {
    if (!env || !input)
        return;

    int blockTicks = g_movementBlockTicks.load(std::memory_order_relaxed);
    if (blockTicks > 0) {
        jfieldID strafeField = MovementFloatField(env, input, g_inputStrafe, { "a", "field_78902_a", "moveStrafe" });
        jfieldID forwardField = MovementFloatField(env, input, g_inputForward, { "b", "field_78900_b", "moveForward" });
        if (strafeField)
            env->SetFloatField(input, strafeField, 0.0f);
        if (forwardField)
            env->SetFloatField(input, forwardField, 0.0f);
        ClearJni(env);
    }

    int sneakTicks = g_sneakTicks.load(std::memory_order_relaxed);
    if (sneakTicks > 0) {
        jfieldID sneakField = MovementBoolField(env, input, g_inputSneak, { "d", "field_78901_c", "sneak" });
        if (sneakField)
            env->SetBooleanField(input, sneakField, JNI_TRUE);
        ClearJni(env);
    }
}

void SprintReset::OnEnable() {
    m_rng.seed((unsigned int)GetTickCount());
    SilentRotationManager::EnsureMovementInputHook();
    m_lastClick = false;
    m_seenAttackSerial = g_attackSerial.load(std::memory_order_relaxed);
    m_seenConfirmedSerial = g_confirmedAttackSerial.load(std::memory_order_relaxed);
    m_lastAttackConfirmed = false;
    m_stage = Stage::Idle;
    m_stageTicks = 0;
    m_cooldownLeft = 0;
}

void SprintReset::OnDisable() {
    m_stage = Stage::Idle;
    m_stageTicks = 0;
    m_cooldownLeft = 0;
    g_movementBlockTicks.store(0, std::memory_order_relaxed);
    g_sneakTicks.store(0, std::memory_order_relaxed);
}

int SprintReset::RandInt(int minValue, int maxValue) {
    if (minValue > maxValue)
        std::swap(minValue, maxValue);
    std::uniform_int_distribution<int> dist(minValue, maxValue);
    return dist(m_rng);
}

bool SprintReset::ConsumeAttackRequest() {
    bool click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool physicalAttack = m_mousePressed && click && !m_lastClick;
    m_lastClick = click;

    unsigned long long serial = g_attackSerial.load(std::memory_order_relaxed);
    unsigned long long confirmedSerial = g_confirmedAttackSerial.load(std::memory_order_relaxed);
    bool moduleAttack = serial != m_seenAttackSerial;
    bool confirmedAttack = confirmedSerial != m_seenConfirmedSerial;
    m_seenAttackSerial = serial;
    m_seenConfirmedSerial = confirmedSerial;
    m_lastAttackConfirmed = confirmedAttack;

    return physicalAttack || moduleAttack;
}

bool SprintReset::ShouldStart() const {
    if (m_cooldownLeft > 0 || m_stage != Stage::Idle)
        return false;
    if (m_weaponOnly) {
        const HotbarSlotInfo& held = HotbarCache::Slot(HotbarCache::CurrentSlot());
        if (!held.sword && !held.axe)
            return false;
    }

    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    if (!env || !player)
        return false;

    bool sprinting = EntityPlayerSP::IsSprinting(player);
    float forward = EntityPlayerSP::GetMoveForward(player);
    float strafe = EntityPlayerSP::GetMoveStrafing(player);
    bool onGround = Entity::IsOnGround(player);
    bool moving = std::fabs(forward) > 0.01f || std::fabs(strafe) > 0.01f;
    bool forwardOnly = forward > 0.01f && std::fabs(strafe) <= 0.01f;
    bool ok = true;
    if (m_requireTarget && !m_lastAttackConfirmed && !IsLookingAtEntity(env))
        ok = false;
    if (m_onlyOnGround && !onGround)
        ok = false;
    if (m_requireSprinting && !sprinting)
        ok = false;
    if (m_onlyOnMove && !moving)
        ok = false;
    if (m_onlyForward && !forwardOnly)
        ok = false;
    if (ok && !m_lastAttackConfirmed) {
        jobject target = CurrentPointedEntity(env);
        if (target) {
            ok = EntityLivingBase::GetHurtTime(target) <= 10;
            env->DeleteLocalRef(target);
        }
    }

    env->DeleteLocalRef(player);
    return ok;
}

void SprintReset::StartSequence() {
    if (!ChancePass(m_chance, m_rng))
        return;

    m_stage = Stage::Waiting;
    m_stageTicks = RandInt(m_delayMinTicks, m_delayMaxTicks);
    if (m_stageTicks <= 0) {
        m_stage = Stage::Blocking;
        m_stageTicks = std::max(1, RandInt(m_durationMinTicks, m_durationMaxTicks));
    }
}

void SprintReset::OnUpdate() {
    SilentRotationManager::EnsureMovementInputHook();

    if (m_cooldownLeft > 0)
        --m_cooldownLeft;

    if (ConsumeAttackRequest() && ShouldStart())
        StartSequence();

    if (m_stage == Stage::Idle) {
        g_movementBlockTicks.store(0, std::memory_order_relaxed);
        g_sneakTicks.store(0, std::memory_order_relaxed);
        return;
    }

    if (m_stage == Stage::Waiting) {
        if (--m_stageTicks <= 0) {
            m_stage = Stage::Blocking;
            m_stageTicks = std::max(1, RandInt(m_durationMinTicks, m_durationMaxTicks));
        }
        return;
    }

    if (m_stage == Stage::Blocking) {
        if (m_mode == 0) {
            g_movementBlockTicks.store(1, std::memory_order_relaxed);
        } else if (m_mode == 1) {
            JNIEnv* env = Java::GetEnv();
            jobject player = Minecraft::GetThePlayer();
            if (env && player) {
                EntityPlayerSP::SetSprinting(player, false);
                env->DeleteLocalRef(player);
            }
        } else {
            g_sneakTicks.store(1, std::memory_order_relaxed);
        }

        if (--m_stageTicks <= 0) {
            m_stage = Stage::Idle;
            m_cooldownLeft = std::max(0, m_cooldownTicks);
            g_movementBlockTicks.store(0, std::memory_order_relaxed);
            g_sneakTicks.store(0, std::memory_order_relaxed);
        }
    }
}

void SprintReset::DrawSettings() {
    const char* modes[] = { "WTap", "SprintTap", "SneakTap" };
    ImGui::Combo("Mode", &m_mode, modes, IM_ARRAYSIZE(modes));
    ImGui::SliderInt("Delay Min", &m_delayMinTicks, 0, 5, "%d ticks");
    ImGui::SliderInt("Delay Max", &m_delayMaxTicks, 0, 5, "%d ticks");
    ImGui::SliderInt("Duration Min", &m_durationMinTicks, 1, 5, "%d ticks");
    ImGui::SliderInt("Duration Max", &m_durationMaxTicks, 1, 5, "%d ticks");
    ImGui::SliderInt("Cooldown", &m_cooldownTicks, 0, 12, "%d ticks");
    ImGui::SliderInt("Chance", &m_chance, 0, 100, "%d%%");
    ImGui::Separator();
    ImGui::Checkbox("Manual Clicks", &m_mousePressed);
    ImGui::Checkbox("Weapon Only", &m_weaponOnly);
    ImGui::Checkbox("Require Target", &m_requireTarget);
    ImGui::Checkbox("Only On Ground", &m_onlyOnGround);
    ImGui::Checkbox("Require Sprinting", &m_requireSprinting);
    ImGui::Checkbox("Only On Move", &m_onlyOnMove);
    if (m_onlyOnMove)
        ImGui::Checkbox("Only Forward", &m_onlyForward);

    m_delayMinTicks = std::clamp(m_delayMinTicks, 0, 5);
    m_delayMaxTicks = std::clamp(m_delayMaxTicks, m_delayMinTicks, 5);
    m_durationMinTicks = std::clamp(m_durationMinTicks, 1, 5);
    m_durationMaxTicks = std::clamp(m_durationMaxTicks, m_durationMinTicks, 5);
    m_cooldownTicks = std::clamp(m_cooldownTicks, 0, 12);
    m_chance = std::clamp(m_chance, 0, 100);
}

nlohmann::json SprintReset::SaveSettings() const {
    return {
        {"mode", m_mode},
        {"delayMinTicks", m_delayMinTicks}, {"delayMaxTicks", m_delayMaxTicks},
        {"durationMinTicks", m_durationMinTicks}, {"durationMaxTicks", m_durationMaxTicks},
        {"cooldownTicks", m_cooldownTicks}, {"chance", m_chance},
        {"mousePressed", m_mousePressed}, {"weaponOnly", m_weaponOnly},
        {"requireTarget", m_requireTarget}, {"onlyOnGround", m_onlyOnGround},
        {"requireSprinting", m_requireSprinting}, {"onlyOnMove", m_onlyOnMove}, {"onlyForward", m_onlyForward}
    };
}

void SprintReset::LoadSettings(const nlohmann::json& settings) {
    m_mode = std::clamp(settings.value("mode", m_mode), 0, 2);

    if (settings.contains("delayMs")) {
        int oldDelayTicks = std::clamp((settings.value("delayMs", 50) + 49) / 50, 0, 5);
        m_delayMinTicks = oldDelayTicks;
        m_delayMaxTicks = oldDelayTicks;
    } else {
        m_delayMinTicks = std::clamp(settings.value("delayMinTicks", m_delayMinTicks), 0, 5);
        m_delayMaxTicks = std::clamp(settings.value("delayMaxTicks", m_delayMaxTicks), m_delayMinTicks, 5);
    }

    if (settings.contains("durationMs")) {
        int oldDurationTicks = std::clamp((settings.value("durationMs", 50) + 49) / 50, 1, 5);
        m_durationMinTicks = oldDurationTicks;
        m_durationMaxTicks = oldDurationTicks;
    } else {
        m_durationMinTicks = std::clamp(settings.value("durationMinTicks", m_durationMinTicks), 1, 5);
        m_durationMaxTicks = std::clamp(settings.value("durationMaxTicks", m_durationMaxTicks), m_durationMinTicks, 5);
    }

    m_cooldownTicks = std::clamp(settings.value("cooldownTicks", m_cooldownTicks), 0, 12);
    m_chance = std::clamp(settings.value("chance", m_chance), 0, 100);
    m_mousePressed = settings.value("mousePressed", m_mousePressed);
    m_weaponOnly = settings.value("weaponOnly", m_weaponOnly);
    m_requireTarget = settings.value("requireTarget", m_requireTarget);
    m_onlyOnGround = settings.value("onlyOnGround", m_onlyOnGround);
    m_requireSprinting = settings.value("requireSprinting", m_requireSprinting);
    m_onlyOnMove = settings.value("onlyOnMove", m_onlyOnMove);
    m_onlyForward = settings.value("onlyForward", m_onlyForward);
}
