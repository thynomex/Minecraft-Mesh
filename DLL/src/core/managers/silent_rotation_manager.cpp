#include "silent_rotation_manager.h"
#include "silent_attack_manager.h"
#include "../java/java.h"
#include "../network/netty_packet_hook.h"
#include "../network/mesh_movement_input_class.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/strayCache.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include "../modulehandler/modules/combat/sprintreset/sprintreset.h"
#include "../utilities/logger.h"
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <mutex>

namespace {
std::mutex g_mutex;
bool g_active = false;
bool g_moveFix = true;
bool g_visualHead = true;
float g_yaw = 0.0f;
float g_pitch = 0.0f;
DWORD g_lastUpdate = 0;
bool g_loggedInstallFailure = false;
int g_lastMoveFixTick = -1;

jfieldID g_packetYaw = nullptr;
jfieldID g_packetPitch = nullptr;
jfieldID g_packetRotating = nullptr;
jfieldID g_playerMovementInput = nullptr;
jfieldID g_inputForward = nullptr;
jfieldID g_inputStrafe = nullptr;
jfieldID g_headYaw = nullptr;
jfieldID g_prevHeadYaw = nullptr;
jfieldID g_renderYaw = nullptr;
jclass g_movementInputHookClass = nullptr;
jmethodID g_movementInputHookCtor = nullptr;
bool g_loggedMovementHookFailure = false;

struct RotationState {
    bool active = false;
    bool moveFix = false;
    bool visualHead = false;
    float yaw = 0.0f;
    float pitch = 0.0f;
};

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

float Wrap(float angle) {
    while (angle <= -180.0f) angle += 360.0f;
    while (angle > 180.0f) angle -= 360.0f;
    return angle;
}

bool IsC03Packet(JNIEnv* env, jobject packet) {
    if (!env || !packet)
        return false;
    jclass cls = env->GetObjectClass(packet);
    if (!cls)
        return false;
    std::string name = MappingResolver::ClassName(env, cls);
    env->DeleteLocalRef(cls);
    ClearJni(env);
    if (name == "ip" || name == "ip$a" || name == "ip$b" || name == "ip$c")
        return true;
    return name.find("C03PacketPlayer") != std::string::npos ||
        name.find("C04PacketPlayerPosition") != std::string::npos ||
        name.find("C05PacketPlayerLook") != std::string::npos ||
        name.find("C06PacketPlayerPosLook") != std::string::npos;
}

RotationState SnapshotState() {
    std::lock_guard<std::mutex> lock(g_mutex);
    RotationState state{};
    if (g_active && GetTickCount() - g_lastUpdate > 350)
        g_active = false;
    state.active = g_active;
    state.moveFix = g_moveFix;
    state.visualHead = g_visualHead;
    state.yaw = g_yaw;
    state.pitch = g_pitch;
    return state;
}

jfieldID PacketField(JNIEnv* env, jobject packet, jfieldID& cache, std::initializer_list<const char*> names, const char* sig) {
    if (cache)
        return cache;
    jclass cls = env && packet ? env->GetObjectClass(packet) : nullptr;
    cache = MappingResolver::Field(env, cls, names, sig);
    if (cls) env->DeleteLocalRef(cls);
    ClearJni(env);
    return cache;
}

jobject GetMovementInput(JNIEnv* env, jobject player) {
    if (!env || !player)
        return nullptr;
    if (!g_playerMovementInput) {
        jclass cls = env->GetObjectClass(player);
        g_playerMovementInput = MappingResolver::Field(env, cls,
            { "b", "field_71158_b", "movementInput" }, "Lbeu;");
        if (!g_playerMovementInput)
            g_playerMovementInput = MappingResolver::Field(env, cls,
                { "field_71158_b", "movementInput" }, "Lnet/minecraft/util/MovementInput;");
        if (cls) env->DeleteLocalRef(cls);
        ClearJni(env);
    }
    return g_playerMovementInput ? env->GetObjectField(player, g_playerMovementInput) : nullptr;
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

void ApplyMoveFixToInput(JNIEnv* env, jobject player, jobject input) {
    RotationState state = SnapshotState();
    if (!env || !player || !input || !state.active || !state.moveFix)
        return;

    jfieldID forwardField = MovementFloatField(env, input, g_inputForward, { "b", "field_78900_b", "moveForward" });
    jfieldID strafeField = MovementFloatField(env, input, g_inputStrafe, { "a", "field_78902_a", "moveStrafe" });
    if (!forwardField || !strafeField)
        return;

    float forward = env->GetFloatField(input, forwardField);
    float strafe = env->GetFloatField(input, strafeField);
    if (std::fabs(forward) <= 0.001f && std::fabs(strafe) <= 0.001f)
        return;

    float clientYaw = Entity::GetRotationYaw(player);
    float delta = Wrap(clientYaw - state.yaw) * 3.14159265358979323846f / 180.0f;
    float cosD = std::cos(delta);
    float sinD = std::sin(delta);
    float fixedStrafe = strafe * cosD - forward * sinD;
    float fixedForward = forward * cosD + strafe * sinD;
    env->SetFloatField(input, forwardField, fixedForward);
    env->SetFloatField(input, strafeField, fixedStrafe);
    ClearJni(env);
}

void JNICALL OnMovementInputUpdate(JNIEnv* env, jclass, jobject input) {
    jobject player = Minecraft::GetThePlayer();
    if (!player)
        return;
    ApplyMoveFixToInput(env, player, input);
    SprintReset::ApplyMovementInput(env, input);
    env->DeleteLocalRef(player);
}

bool EnsureMovementInputHookClass(JNIEnv* env) {
    if (!env)
        return false;
    if (g_movementInputHookClass)
        return true;

    jobject loader = StrayCache::GetClassLoader(env);
    jclass local = env->DefineClass(
        "MeshMovementInput",
        loader,
        reinterpret_cast<const jbyte*>(kMeshMovementInputClass),
        (jsize)kMeshMovementInputClassSize);

    if (!local || env->ExceptionCheck()) {
        ClearJni(env);
        local = StrayCache::FindClass(env, "MeshMovementInput");
    }
    if (!local || env->ExceptionCheck()) {
        ClearJni(env);
        return false;
    }

    JNINativeMethod natives[] = {
        { const_cast<char*>("onUpdate"), const_cast<char*>("(Ljava/lang/Object;)V"), reinterpret_cast<void*>(&OnMovementInputUpdate) }
    };
    if (env->RegisterNatives(local, natives, 1) != JNI_OK || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(local);
        return false;
    }

    g_movementInputHookCtor = env->GetMethodID(local, "<init>", "(Lavh;)V");
    if (!g_movementInputHookCtor || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(local);
        return false;
    }

    g_movementInputHookClass = (jclass)env->NewGlobalRef(local);
    env->DeleteLocalRef(local);
    return g_movementInputHookClass != nullptr;
}

bool EnsureMovementInputHookInstalled(JNIEnv* env) {
    if (!env || !EnsureMovementInputHookClass(env))
        return false;

    jobject player = Minecraft::GetThePlayer();
    if (!player)
        return false;

    if (!g_playerMovementInput)
        GetMovementInput(env, player);
    if (!g_playerMovementInput) {
        env->DeleteLocalRef(player);
        return false;
    }

    jobject currentInput = env->GetObjectField(player, g_playerMovementInput);
    if (currentInput && env->IsInstanceOf(currentInput, g_movementInputHookClass)) {
        env->DeleteLocalRef(currentInput);
        env->DeleteLocalRef(player);
        return true;
    }
    if (currentInput)
        env->DeleteLocalRef(currentInput);

    jobject settings = Minecraft::GetGameSettings();
    if (!settings) {
        env->DeleteLocalRef(player);
        return false;
    }

    jobject hookedInput = env->NewObject(g_movementInputHookClass, g_movementInputHookCtor, settings);
    env->DeleteLocalRef(settings);
    if (!hookedInput || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(player);
        return false;
    }

    env->SetObjectField(player, g_playerMovementInput, hookedInput);
    ClearJni(env);
    env->DeleteLocalRef(hookedInput);
    env->DeleteLocalRef(player);
    return true;
}

void SetLivingFloat(JNIEnv* env, jobject entity, jfieldID& cache, std::initializer_list<const char*> names, float value) {
    if (!env || !entity)
        return;
    if (!cache) {
        jclass cls = MappingResolver::ResolveClass(env, McClassId::EntityLivingBase);
        cache = MappingResolver::Field(env, cls, names, "F");
        ClearJni(env);
    }
    if (cache)
        env->SetFloatField(entity, cache, value);
    ClearJni(env);
}
}

void SilentRotationManager::SetActive(float yaw, float pitch, bool moveFix, bool visualHead) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_yaw = yaw;
        g_pitch = std::clamp(pitch, -90.0f, 90.0f);
        g_moveFix = moveFix;
        g_visualHead = visualHead;
        g_active = true;
        g_lastUpdate = GetTickCount();
    }
    if (!NettyPacketHook::EnsureInstalled() && !g_loggedInstallFailure) {
        Logger::Warn("SilentRotation: Netty hook is not installed yet");
        g_loggedInstallFailure = true;
    }
    JNIEnv* env = Java::GetEnv();
    if (g_moveFix && !EnsureMovementInputHookInstalled(env) && !g_loggedMovementHookFailure) {
        Logger::Warn("SilentRotation: movement input hook is not installed yet");
        g_loggedMovementHookFailure = true;
    }
}

void SilentRotationManager::Disable() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_active = false;
    g_lastMoveFixTick = -1;
}

bool SilentRotationManager::IsActive() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_active && GetTickCount() - g_lastUpdate > 350)
        g_active = false;
    return g_active;
}

float SilentRotationManager::ServerYaw() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_yaw;
}

float SilentRotationManager::ServerPitch() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_pitch;
}

bool SilentRotationManager::EnsureMovementInputHook() {
    return EnsureMovementInputHookInstalled(Java::GetEnv());
}

bool SilentRotationManager::OnPacketWrite(JNIEnv* env, jobject, jobject packet) {
    RotationState state = SnapshotState();
    if (!state.active || !env || !packet)
        return false;

    if (!IsC03Packet(env, packet))
        return false;

    jfieldID yawField = PacketField(env, packet, g_packetYaw, { "d", "field_149476_e", "yaw" }, "F");
    jfieldID pitchField = PacketField(env, packet, g_packetPitch, { "e", "field_149473_f", "pitch" }, "F");
    jfieldID rotatingField = PacketField(env, packet, g_packetRotating, { "h", "field_149481_i", "rotating" }, "Z");
    if (yawField)
        env->SetFloatField(packet, yawField, state.yaw);
    if (pitchField)
        env->SetFloatField(packet, pitchField, state.pitch);
    if (rotatingField)
        env->SetBooleanField(packet, rotatingField, JNI_TRUE);
    ClearJni(env);
    return yawField && pitchField;
}

void SilentRotationManager::ApplyMoveFix() {
    RotationState state = SnapshotState();
    if (!state.active || !state.moveFix)
        return;

    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    if (!env || !player)
        return;

    jobject input = GetMovementInput(env, player);
    if (!input) {
        env->DeleteLocalRef(player);
        return;
    }
    int tick = Entity::GetTicksExisted(player);
    if (tick > 0 && tick == g_lastMoveFixTick) {
        env->DeleteLocalRef(input);
        env->DeleteLocalRef(player);
        return;
    }
    g_lastMoveFixTick = tick;

    jfieldID forwardField = MovementFloatField(env, input, g_inputForward, { "b", "field_78900_b", "moveForward" });
    jfieldID strafeField = MovementFloatField(env, input, g_inputStrafe, { "a", "field_78902_a", "moveStrafe" });
    if (forwardField && strafeField) {
        float forward = env->GetFloatField(input, forwardField);
        float strafe = env->GetFloatField(input, strafeField);
        if (std::fabs(forward) > 0.001f || std::fabs(strafe) > 0.001f) {
            float clientYaw = Entity::GetRotationYaw(player);
            float delta = Wrap(clientYaw - state.yaw) * 3.14159265358979323846f / 180.0f;
            float cosD = std::cos(delta);
            float sinD = std::sin(delta);
            float fixedStrafe = strafe * cosD - forward * sinD;
            float fixedForward = forward * cosD + strafe * sinD;
            env->SetFloatField(input, forwardField, fixedForward);
            env->SetFloatField(input, strafeField, fixedStrafe);
        }
    }

    ClearJni(env);
    env->DeleteLocalRef(input);
    env->DeleteLocalRef(player);
}

void SilentRotationManager::ApplyVisualHead() {
    RotationState state = SnapshotState();
    if (!state.active || !state.visualHead)
        return;
    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    if (!env || !player)
        return;

    SetLivingFloat(env, player, g_headYaw, { "aK", "field_70759_as", "rotationYawHead" }, state.yaw);
    SetLivingFloat(env, player, g_prevHeadYaw, { "aL", "field_70758_at", "prevRotationYawHead" }, state.yaw);
    SetLivingFloat(env, player, g_renderYaw, { "aI", "field_70761_aq", "renderYawOffset" }, state.yaw);
    env->DeleteLocalRef(player);
}
