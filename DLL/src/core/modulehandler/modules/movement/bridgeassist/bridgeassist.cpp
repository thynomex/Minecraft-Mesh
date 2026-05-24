#include "bridgeassist.h"
#include "../../../../java/java.h"
#include "../../../../rendering/uirendering.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/client/entity/EntityPlayerSP.h"
#include "../../../../sdk/net/minecraft/client/settings/GameSettings.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../utilities/item_utils.h"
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

bool IsBlockItemName(const std::string& raw) {
    std::string name = raw;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (name.empty()) return false;
    if (name.find("sword") != std::string::npos || name.find("pickaxe") != std::string::npos ||
        name.find(" axe") != std::string::npos || name.find("shovel") != std::string::npos ||
        name.find("spade") != std::string::npos || name.find("bow") != std::string::npos ||
        name.find("rod") != std::string::npos || name.find("pearl") != std::string::npos ||
        name.find("potion") != std::string::npos || name.find("bucket") != std::string::npos)
        return false;

    return name.find("wool") != std::string::npos ||
           name.find("planks") != std::string::npos ||
           name.find("wood") != std::string::npos ||
           name.find("stone") != std::string::npos ||
           name.find("dirt") != std::string::npos ||
           name.find("sandstone") != std::string::npos ||
           name.find("clay") != std::string::npos ||
           name.find("brick") != std::string::npos ||
           name.find("glass") != std::string::npos ||
           name.find("block") != std::string::npos;
}

int StackSize(JNIEnv* env, jobject stack) {
    if (!env || !stack) return 0;
    jclass cls = env->GetObjectClass(stack);
    int size = 1;
    const char* names[] = { "field_77994_a", "stackSize", "b" };
    for (const char* name : names) {
        jfieldID field = cls ? env->GetFieldID(cls, name, "I") : nullptr;
        if (!field) {
            ClearJni(env);
            continue;
        }
        size = env->GetIntField(stack, field);
        ClearJni(env);
        break;
    }
    if (cls) env->DeleteLocalRef(cls);
    return size < 0 ? 0 : size;
}

bool GetMovementVectorFromInput(float yawDeg, float forwardInput, float strafeInput, double& x, double& z) {
    float forward = forwardInput;
    float strafe = strafeInput;
    float magnitude = std::sqrt(forward * forward + strafe * strafe);
    if (magnitude <= 0.001f)
        return false;

    forward /= magnitude;
    strafe /= magnitude;

    double yawRadians = yawDeg * 3.14159265358979323846 / 180.0;
    double sin = std::sin(yawRadians);
    double cos = std::cos(yawRadians);
    x = strafe * cos - forward * sin;
    z = forward * cos + strafe * sin;
    return true;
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
    m_placeDelayCounter = 0;
    m_lastRightClick = false;
    m_wasHoldingBlocks = false;
    m_lastBlockSlot = -1;
    m_lastStackSize = 0;
}

float BridgeAssist::GetEffectiveEdgeOffset() {
    if (!m_randomize)
        return m_edgeOffset;
    std::uniform_real_distribution<float> dist(-0.018f, 0.018f);
    return std::clamp(m_edgeOffset + dist(m_rng), 0.00f, 0.30f);
}

int BridgeAssist::GetEffectiveUnsneakDelay() {
    if (!m_randomize)
        return m_unsneakDelayTicks;
    std::uniform_int_distribution<int> dist(-1, 2);
    return std::clamp(m_unsneakDelayTicks + dist(m_rng), 0, 8);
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

bool BridgeAssist::IsHoldingJump() {
    return (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
}

bool BridgeAssist::IsManualSneakDown() {
    return (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0 ||
           (GetAsyncKeyState(VK_RSHIFT) & 0x8000) != 0;
}

bool BridgeAssist::IsMovingForward() {
    return IsKeyHeld('W');
}

bool BridgeAssist::IsDiagonalMovement() {
    bool forwardBack = IsKeyHeld('W') || IsKeyHeld('S');
    bool side = IsKeyHeld('A') || IsKeyHeld('D');
    return forwardBack && side;
}

bool BridgeAssist::IsHoldingBlocks(int* slot, int* stackSize) {
    int current = ItemUtils::GetCurrentSlot();
    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    jobject inv = ItemUtils::GetInventory(env, player);
    jobject stack = ItemUtils::GetHotbarStack(env, inv, current);

    bool holding = stack && IsBlockItemName(ItemUtils::StackDisplayName(env, stack));
    int size = holding ? StackSize(env, stack) : 0;
    if (slot) *slot = holding ? current : -1;
    if (stackSize) *stackSize = size;

    if (stack) env->DeleteLocalRef(stack);
    if (inv) env->DeleteLocalRef(inv);
    if (player) env->DeleteLocalRef(player);
    return holding && size > 0;
}

bool BridgeAssist::SelectBlockSlot(bool force) {
    if (!force && m_selectBlocksMode == 0)
        return false;

    HotbarCache::Refresh(true);
    int current = ItemUtils::GetCurrentSlot();
    int bestSlot = -1;
    int bestSize = -1;
    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    jobject inv = ItemUtils::GetInventory(env, player);
    for (int i = 0; inv && i < 9; ++i) {
        jobject stack = ItemUtils::GetHotbarStack(env, inv, i);
        if (!stack)
            continue;
        std::string name = ItemUtils::StackDisplayName(env, stack);
        int size = StackSize(env, stack);
        if (size > 0 && IsBlockItemName(name)) {
            if (i == current) {
                bestSlot = i;
                bestSize = size;
            } else if (bestSlot < 0 || size > bestSize) {
                bestSlot = i;
                bestSize = size;
            }
        }
        env->DeleteLocalRef(stack);
    }
    if (inv) env->DeleteLocalRef(inv);
    if (player) env->DeleteLocalRef(player);

    if (bestSlot >= 0 && bestSlot != current)
        return ItemUtils::SetCurrentSlot(bestSlot);
    return bestSlot >= 0;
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
    state.motionX = Entity::GetMotionX(player);
    state.yaw = Entity::GetRotationYaw(player);
    state.pitch = Entity::GetRotationPitch(player);
    state.onGround = Entity::IsOnGround(player);
    state.motionY = EntityLivingBase::GetMotionY(player);
    state.motionZ = Entity::GetMotionZ(player);
    state.width = (std::max)(0.1f, Entity::GetWidth(player));
    state.moveForward = EntityPlayerSP::GetMoveForward(player);
    state.moveStrafing = EntityPlayerSP::GetMoveStrafing(player);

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
    if (!GetMovementVectorFromInput(state.yaw, state.moveForward, state.moveStrafing, moveX, moveZ) &&
        !GetMovementVector(state.yaw, moveX, moveZ)) {
        env->DeleteLocalRef(world);
        ClearJni(env);
        return false;
    }

    double sideX = -moveZ;
    double sideZ = moveX;
    const double playerHalf = std::clamp((double)state.width * 0.5, 0.24, 0.34);
    const double edgeOffset = std::clamp((double)GetEffectiveEdgeOffset(), 0.0, playerHalf - 0.03);
    const double probeLead = (std::max)(0.03, playerHalf - edgeOffset);
    const double side = (std::max)(0.18, playerHalf * 0.86);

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
        m_placeDelayCounter = 0;
        m_lastRightClick = false;
        return;
    }

    bool rightClick = IsHoldingRightClick();
    bool rightClickPressed = rightClick && !m_lastRightClick;
    m_lastRightClick = rightClick;

    int blockSlot = -1;
    int stackSize = 0;
    bool holdingBlocks = IsHoldingBlocks(&blockSlot, &stackSize);
    bool blockWasPlaced = false;

    if (m_selectBlocksMode == 2 && !holdingBlocks) {
        SelectBlockSlot(true);
        holdingBlocks = IsHoldingBlocks(&blockSlot, &stackSize);
    } else if (m_selectBlocksMode == 1 && m_wasHoldingBlocks && !holdingBlocks) {
        SelectBlockSlot(true);
        holdingBlocks = IsHoldingBlocks(&blockSlot, &stackSize);
    }

    if (m_wasHoldingBlocks && blockSlot == m_lastBlockSlot && stackSize > 0 && stackSize < m_lastStackSize)
        blockWasPlaced = true;

    if ((rightClickPressed || blockWasPlaced) && m_holdingShift) {
        m_placeDelayCounter = GetEffectiveUnsneakDelay();
        m_activationCounter = 0;
    }

    if (m_placeDelayCounter > 0) {
        --m_placeDelayCounter;
        PressSneak();
        m_wasHoldingBlocks = holdingBlocks;
        m_lastBlockSlot = blockSlot;
        m_lastStackSize = stackSize;
        return;
    }

    if (m_conditionSneakKey && !IsManualSneakDown()) {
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
    bool movementValid = std::abs(state.moveForward) > 0.001f ||
                         std::abs(state.moveStrafing) > 0.001f ||
                         IsKeyHeld('W') || IsKeyHeld('A') || IsKeyHeld('S') || IsKeyHeld('D');
    bool edge = movementValid && IsAtEdge(state);
    bool conditionsMet = true;
    conditionsMet = conditionsMet && (!m_conditionHoldingBlocks || holdingBlocks);
    conditionsMet = conditionsMet && (!m_conditionLookingDown || state.pitch >= m_pitchThreshold);
    conditionsMet = conditionsMet && (!m_conditionNotMovingForward ||
                                      (state.moveForward <= 0.001f && !IsMovingForward()));

    bool shouldSneak = stableGround &&
                       !manualSneak &&
                       movementValid &&
                       conditionsMet &&
                       edge;

    if (!shouldSneak && m_sneakOnJump && IsHoldingJump() && conditionsMet && movementValid) {
        shouldSneak = true;
    }

    if (m_avoidDoubleSneak && IsDiagonalMovement() && m_holdingShift && rightClick) {
        shouldSneak = shouldSneak || edge;
    }

    if (shouldSneak) {
        m_releaseCounter = 0;
        PressSneak();
        m_wasHoldingBlocks = holdingBlocks;
        m_lastBlockSlot = blockSlot;
        m_lastStackSize = stackSize;
        return;
    }

    m_activationCounter = 0;
    if (m_holdingShift) {
        if (m_releaseCounter++ >= GetEffectiveUnsneakDelay()) {
            ReleaseSneak();
            m_releaseCounter = 0;
        }
    }

    m_wasHoldingBlocks = holdingBlocks;
    m_lastBlockSlot = blockSlot;
    m_lastStackSize = stackSize;
}

void BridgeAssist::DrawSettings() {
    ImGui::TextWrapped("Sneaks near block edges and releases after placement using an unsneak delay.");
    ImGui::Spacing();

    ImGui::Text("Edge Offset:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderFloat("##ba_edge_offset", &m_edgeOffset, 0.00f, 0.30f, "%.2f blocks");

    ImGui::Text("Unsneak Delay:");
    ImGui::SetNextItemWidth(200);
    ImGui::SliderInt("##ba_unsneak", &m_unsneakDelayTicks, 0, 8, "%d ticks");

    const char* selectModes[] = { "No", "On depletion", "Always" };
    ImGui::SetNextItemWidth(200);
    ImGui::Combo("Select Blocks", &m_selectBlocksMode, selectModes, IM_ARRAYSIZE(selectModes));

    ImGui::Checkbox("Randomize", &m_randomize);
    ImGui::Checkbox("Sneak on Jump", &m_sneakOnJump);
    ImGui::Checkbox("Avoid Double-Sneaking", &m_avoidDoubleSneak);

    ImGui::Spacing();
    ImGui::Text("Conditions");
    ImGui::Checkbox("Sneak Key Pressed", &m_conditionSneakKey);
    ImGui::Checkbox("Holding Blocks", &m_conditionHoldingBlocks);
    ImGui::Checkbox("Looking Down", &m_conditionLookingDown);
    if (m_conditionLookingDown) {
        ImGui::SetNextItemWidth(200);
        ImGui::SliderFloat("Pitch", &m_pitchThreshold, 30.0f, 89.0f, "%.0f degrees");
    }
    ImGui::Checkbox("Not Moving Forward", &m_conditionNotMovingForward);
}

nlohmann::json BridgeAssist::SaveSettings() const {
    return {
        {"pitchThreshold", m_pitchThreshold},
        {"edgeOffset", m_edgeOffset},
        {"unsneakDelayTicks", m_unsneakDelayTicks},
        {"selectBlocksMode", m_selectBlocksMode},
        {"randomize", m_randomize},
        {"sneakOnJump", m_sneakOnJump},
        {"avoidDoubleSneak", m_avoidDoubleSneak},
        {"conditionSneakKey", m_conditionSneakKey},
        {"conditionHoldingBlocks", m_conditionHoldingBlocks},
        {"conditionLookingDown", m_conditionLookingDown},
        {"conditionNotMovingForward", m_conditionNotMovingForward}
    };
}

void BridgeAssist::LoadSettings(const nlohmann::json& settings) {
    m_pitchThreshold = settings.value("pitchThreshold", m_pitchThreshold);
    m_edgeOffset = settings.value("edgeOffset", m_edgeOffset);
    m_unsneakDelayTicks = settings.value("unsneakDelayTicks", settings.value("releaseDelayTicks", m_unsneakDelayTicks));
    m_selectBlocksMode = settings.value("selectBlocksMode", m_selectBlocksMode);
    m_randomize = settings.value("randomize", settings.value("randomizeOffset", m_randomize));
    m_sneakOnJump = settings.value("sneakOnJump", m_sneakOnJump);
    m_avoidDoubleSneak = settings.value("avoidDoubleSneak", m_avoidDoubleSneak);
    m_conditionSneakKey = settings.value("conditionSneakKey", m_conditionSneakKey);
    m_conditionHoldingBlocks = settings.value("conditionHoldingBlocks", m_conditionHoldingBlocks);
    m_conditionLookingDown = settings.value("conditionLookingDown", m_conditionLookingDown);
    m_conditionNotMovingForward = settings.value("conditionNotMovingForward", m_conditionNotMovingForward);

    m_pitchThreshold = std::clamp(m_pitchThreshold, 30.0f, 89.0f);
    m_edgeOffset = std::clamp(m_edgeOffset, 0.00f, 0.30f);
    m_unsneakDelayTicks = std::clamp(m_unsneakDelayTicks, 0, 8);
    m_selectBlocksMode = std::clamp(m_selectBlocksMode, 0, 2);
}
