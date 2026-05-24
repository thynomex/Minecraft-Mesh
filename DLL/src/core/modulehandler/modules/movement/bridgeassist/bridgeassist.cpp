#include "bridgeassist.h"
#include "../../../../java/java.h"
#include "../../../../rendering/uirendering.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/client/settings/GameSettings.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <random>
#include <string>

namespace {
struct BridgeRuntime {
    bool attempted = false;
    jclass blockPosClass = nullptr;
    jmethodID blockPosCtor = nullptr;
    jmethodID isAirBlock = nullptr;
};

BridgeRuntime g_runtime;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck()) env->ExceptionClear();
}

jmethodID FindMethod(JNIEnv* env, jclass clazz, const char* const* names, int nameCount,
                     const char* const* sigs, int sigCount) {
    for (int i = 0; i < nameCount; ++i) {
        for (int s = 0; s < sigCount; ++s) {
            jmethodID method = env->GetMethodID(clazz, names[i], sigs[s]);
            if (method) return method;
            ClearJni(env);
        }
    }
    return nullptr;
}

bool EnsureRuntime(JNIEnv* env, jobject world) {
    if (!env || !world) return false;
    if (g_runtime.blockPosClass && g_runtime.blockPosCtor && g_runtime.isAirBlock)
        return true;
    if (g_runtime.attempted)
        return false;

    g_runtime.attempted = true;

    jclass blockPosLocal = StrayCache::FindClass(env, "cj");
    if (!blockPosLocal) blockPosLocal = StrayCache::FindClass(env, "net/minecraft/util/BlockPos");
    if (!blockPosLocal) {
        Logger::Error("BridgeAssist: failed to resolve BlockPos class");
        return false;
    }

    g_runtime.blockPosCtor = env->GetMethodID(blockPosLocal, "<init>", "(III)V");
    ClearJni(env);
    if (!g_runtime.blockPosCtor) {
        env->DeleteLocalRef(blockPosLocal);
        Logger::Error("BridgeAssist: failed to resolve BlockPos ctor");
        return false;
    }

    jclass worldClass = env->GetObjectClass(world);
    const char* names[] = { "d", "func_175623_d", "isAirBlock" };
    const char* sigs[] = { "(Lcj;)Z", "(Lnet/minecraft/util/BlockPos;)Z" };
    g_runtime.isAirBlock = FindMethod(env, worldClass, names, IM_ARRAYSIZE(names), sigs, IM_ARRAYSIZE(sigs));
    env->DeleteLocalRef(worldClass);

    if (!g_runtime.isAirBlock) {
        env->DeleteLocalRef(blockPosLocal);
        Logger::Error("BridgeAssist: failed to resolve isAirBlock");
        return false;
    }

    g_runtime.blockPosClass = (jclass)env->NewGlobalRef(blockPosLocal);
    env->DeleteLocalRef(blockPosLocal);
    Logger::Info("BridgeAssist: runtime mappings resolved");
    return g_runtime.blockPosClass != nullptr;
}

bool IsGameWindowFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;

    char className[256] = {};
    GetClassNameA(fg, className, sizeof(className));
    std::string cls(className);
    return cls.find("LWJGL") != std::string::npos ||
           cls.find("GLFW") != std::string::npos ||
           cls.find("SunAwtFrame") != std::string::npos;
}

double ForwardX(float yawDeg) {
    return -std::sin(yawDeg * 3.14159265358979323846 / 180.0);
}

double ForwardZ(float yawDeg) {
    return std::cos(yawDeg * 3.14159265358979323846 / 180.0);
}

bool IsKeyHeld(int vk) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool GetMovementVector(float yawDeg, double& x, double& z) {
    double fx = ForwardX(yawDeg);
    double fz = ForwardZ(yawDeg);
    x = 0.0;
    z = 0.0;

    if (IsKeyHeld('W')) {
        x += fx;
        z += fz;
    }
    if (IsKeyHeld('S')) {
        x -= fx;
        z -= fz;
    }
    if (IsKeyHeld('A')) {
        x += fz;
        z -= fx;
    }
    if (IsKeyHeld('D')) {
        x -= fz;
        z += fx;
    }

    double len = std::sqrt(x * x + z * z);
    if (len <= 0.001)
        return false;

    x /= len;
    z /= len;
    return true;
}
}

void BridgeAssist::OnEnable() {
    m_mcHwnd = UIRendering::g_gameHwnd;
    m_rng.seed((unsigned int)std::chrono::steady_clock::now().time_since_epoch().count());
    m_holdingShift = false;
    m_releaseCounter = 0;
    m_activationCounter = 0;
    m_placeReleaseCounter = 0;
    m_lastRightClick = false;
}

float BridgeAssist::GetEffectiveEdgeOffset() {
    if (!m_randomizeOffset)
        return m_edgeOffset;
    std::uniform_real_distribution<float> dist(-0.01f, 0.01f);
    return std::clamp(m_edgeOffset + dist(m_rng), 0.01f, 0.16f);
}

void BridgeAssist::OnDisable() {
    ReleaseSneak();
}

bool BridgeAssist::IsMinecraftFocused() {
    return IsGameWindowFocused();
}

void BridgeAssist::SendKeyDown(int vk) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = (WORD)vk;
    SendInput(1, &input, sizeof(INPUT));
}

void BridgeAssist::SendKeyUp(int vk) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = (WORD)vk;
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(INPUT));
}

void BridgeAssist::PressSneak() {
    if (m_holdingShift) return;

    JNIEnv* env = Java::GetEnv();
    jobject settings = Minecraft::GetGameSettings();
    bool ok = GameSettings::SetSneakKeyState(settings, true);
    if (settings && env) env->DeleteLocalRef(settings);

    if (!ok)
        SendKeyDown(VK_LSHIFT);

    m_holdingShift = true;
}

void BridgeAssist::ReleaseSneak() {
    if (!m_holdingShift) return;

    JNIEnv* env = Java::GetEnv();
    jobject settings = Minecraft::GetGameSettings();
    bool ok = GameSettings::SetSneakKeyState(settings, false);
    if (settings && env) env->DeleteLocalRef(settings);

    if (!ok)
        SendKeyUp(VK_LSHIFT);

    m_holdingShift = false;
}

bool BridgeAssist::IsHoldingRightClick() {
    return (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
}

bool BridgeAssist::IsManualSneakDown() {
    return (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0 ||
           (GetAsyncKeyState(VK_RSHIFT) & 0x8000) != 0;
}

bool BridgeAssist::IsAirBlockAt(JNIEnv* env, jobject world, int x, int y, int z) {
    if (!EnsureRuntime(env, world)) return false;

    jobject pos = env->NewObject(g_runtime.blockPosClass, g_runtime.blockPosCtor, x, y, z);
    if (!pos || env->ExceptionCheck()) {
        ClearJni(env);
        return false;
    }

    jboolean result = env->CallBooleanMethod(world, g_runtime.isAirBlock, pos);
    env->DeleteLocalRef(pos);
    if (env->ExceptionCheck()) {
        ClearJni(env);
        return false;
    }
    return result == JNI_TRUE;
}

bool BridgeAssist::ReadPlayerState(PlayerState& state) {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;

    jobject player = Minecraft::GetThePlayer();
    if (!player) return false;

    state.x = Entity::GetPosX(player);
    state.y = Entity::GetPosY(player);
    state.z = Entity::GetPosZ(player);
    state.yaw = Entity::GetRotationYaw(player);
    state.pitch = Entity::GetRotationPitch(player);
    state.onGround = Entity::IsOnGround(player);
    state.motionY = EntityLivingBase::GetMotionY(player);

    env->DeleteLocalRef(player);
    ClearJni(env);
    return true;
}

bool BridgeAssist::IsAtEdge(const PlayerState& state) {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;

    jobject world = Minecraft::GetTheWorld();
    if (!world) return false;

    int y = (int)std::floor(state.y - 0.01);
    bool edge = false;

    double moveX = 0.0;
    double moveZ = 0.0;
    if (!GetMovementVector(state.yaw, moveX, moveZ)) {
        env->DeleteLocalRef(world);
        ClearJni(env);
        return false;
    }

    double sideX = -moveZ;
    double sideZ = moveX;
    const double playerHalf = 0.30;
    const double lateLead = GetEffectiveEdgeOffset();
    const double side = 0.26;
    const double probeLead = playerHalf + lateLead;

    const double probes[3][2] = {
        { moveX * probeLead, moveZ * probeLead },
        { moveX * probeLead + sideX * side, moveZ * probeLead + sideZ * side },
        { moveX * probeLead - sideX * side, moveZ * probeLead - sideZ * side }
    };

    int airProbes = 0;
    for (const auto& probe : probes) {
        int x = (int)std::floor(state.x + probe[0]);
        int z = (int)std::floor(state.z + probe[1]);
        if (IsAirBlockAt(env, world, x, y, z)) {
            ++airProbes;
        }
    }
    edge = airProbes > 0;

    env->DeleteLocalRef(world);
    ClearJni(env);
    return edge;
}

void BridgeAssist::OnUpdate() {
    if (!m_data.enabled) return;

    m_mcHwnd = UIRendering::g_gameHwnd;
    if (!m_mcHwnd || !IsMinecraftFocused() || Minecraft::HasCurrentScreen()) {
        ReleaseSneak();
        m_placeReleaseCounter = 0;
        m_lastRightClick = false;
        return;
    }

    bool rightClick = IsHoldingRightClick();
    bool rightClickPressed = rightClick && !m_lastRightClick;
    m_lastRightClick = rightClick;

    if (rightClickPressed && m_holdingShift) {
        ReleaseSneak();
        m_placeReleaseCounter = (std::max)(1, m_placeReleaseTicks);
        m_activationCounter = 0;
        return;
    }

    if (m_placeReleaseCounter > 0) {
        --m_placeReleaseCounter;
        ReleaseSneak();
        return;
    }

    if (m_onlyWhileHoldingRMB && !rightClick) {
        ReleaseSneak();
        m_activationCounter = 0;
        return;
    }

    PlayerState state{};
    if (!ReadPlayerState(state)) {
        ReleaseSneak();
        return;
    }

    bool manualSneak = IsManualSneakDown() && !m_holdingShift;
    bool stableGround = state.onGround && std::abs(state.motionY) < 0.35;
    bool movementValid = IsKeyHeld('W') || IsKeyHeld('A') || IsKeyHeld('S') || IsKeyHeld('D');
    bool edge = movementValid && IsAtEdge(state);

    bool shouldSneak = stableGround &&
                       !manualSneak &&
                       movementValid &&
                       state.pitch >= m_pitchThreshold &&
                       edge;

    if (shouldSneak) {
        m_releaseCounter = 0;
        if (m_activationCounter++ >= m_activationDelayTicks)
            PressSneak();
        return;
    }

    m_activationCounter = 0;
    if (m_holdingShift) {
        if (m_releaseCounter++ >= m_releaseDelayTicks) {
            ReleaseSneak();
            m_releaseCounter = 0;
        }
    }
}

void BridgeAssist::DrawSettings() {
    ImGui::TextWrapped("Eagle assist: sneaks only at the last safe edge, then releases after block place.");
    ImGui::Spacing();
    
    ImGui::Text("Pitch Threshold:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderFloat("##ba_pitch", &m_pitchThreshold, 30.0f, 89.0f, "%.0f degrees");

    ImGui::Text("Late Edge Offset:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderFloat("##ba_edge_offset", &m_edgeOffset, 0.01f, 0.16f, "%.3f blocks");
    ImGui::Checkbox("Randomize Offset", &m_randomizeOffset);
    
    ImGui::Spacing();
    ImGui::Checkbox("Only While Holding RMB", &m_onlyWhileHoldingRMB);

    ImGui::Spacing();
    ImGui::Text("Activation Delay:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderInt("##ba_activation", &m_activationDelayTicks, 0, 6, "%d ticks");

    ImGui::Spacing();
    ImGui::Text("Release Delay:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderInt("##ba_release", &m_releaseDelayTicks, 0, 10, "%d ticks");

    ImGui::Spacing();
    ImGui::Text("Place Release:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderInt("##ba_place_release", &m_placeReleaseTicks, 1, 8, "%d ticks");
}

nlohmann::json BridgeAssist::SaveSettings() const {
    return {
        {"pitchThreshold", m_pitchThreshold},
        {"onlyWhileHoldingRMB", m_onlyWhileHoldingRMB},
        {"activationDelayTicks", m_activationDelayTicks},
        {"releaseDelayTicks", m_releaseDelayTicks},
        {"edgeOffset", m_edgeOffset},
        {"randomizeOffset", m_randomizeOffset},
        {"placeReleaseTicks", m_placeReleaseTicks}
    };
}

void BridgeAssist::LoadSettings(const nlohmann::json& settings) {
    m_pitchThreshold = settings.value("pitchThreshold", m_pitchThreshold);
    m_onlyWhileHoldingRMB = settings.value("onlyWhileHoldingRMB", m_onlyWhileHoldingRMB);
    m_activationDelayTicks = settings.value("activationDelayTicks", m_activationDelayTicks);
    m_releaseDelayTicks = settings.value("releaseDelayTicks", m_releaseDelayTicks);
    m_edgeOffset = settings.value("edgeOffset", m_edgeOffset);
    m_randomizeOffset = settings.value("randomizeOffset", m_randomizeOffset);
    m_placeReleaseTicks = settings.value("placeReleaseTicks", m_placeReleaseTicks);

    m_pitchThreshold = std::clamp(m_pitchThreshold, 30.0f, 89.0f);
    m_activationDelayTicks = std::clamp(m_activationDelayTicks, 0, 6);
    m_releaseDelayTicks = std::clamp(m_releaseDelayTicks, 0, 10);
    m_edgeOffset = std::clamp(m_edgeOffset, 0.01f, 0.16f);
    m_placeReleaseTicks = std::clamp(m_placeReleaseTicks, 1, 8);
}
