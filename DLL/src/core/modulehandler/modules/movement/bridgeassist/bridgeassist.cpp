#include "bridgeassist.h"

#include "../../../../java/java.h"
#include "../../../../rendering/uirendering.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/client/entity/EntityPlayerSP.h"
#include "../../../../sdk/net/minecraft/client/settings/GameSettings.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cctype>
#include <string>

namespace {
constexpr double kPi = 3.14159265358979323846;

struct BridgeRuntime {
    jclass blockPosClass = nullptr;
    jmethodID blockPosCtor = nullptr;
    jmethodID isAirBlock = nullptr;
    bool loggedResolveFailure = false;
};

BridgeRuntime g_runtime;

template <typename T, size_t N>
constexpr int CountOf(T const (&)[N]) {
    return static_cast<int>(N);
}

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

jmethodID FindMethod(JNIEnv* env, jclass clazz, const char* const* names, int nameCount,
                     const char* const* sigs, int sigCount) {
    if (!env || !clazz)
        return nullptr;

    for (int i = 0; i < nameCount; ++i) {
        for (int s = 0; s < sigCount; ++s) {
            jmethodID method = MappingResolver::Method(env, clazz, { names[i] }, sigs[s]);
            if (method)
                return method;
            ClearJni(env);
        }
    }
    return nullptr;
}

bool EnsureRuntime(JNIEnv* env, jobject world) {
    if (!env || !world)
        return false;
    if (g_runtime.blockPosClass && g_runtime.blockPosCtor && g_runtime.isAirBlock)
        return true;

    jclass blockPosLocal = MappingResolver::ResolveClass(env, McClassId::BlockPos);
    if (!blockPosLocal) {
        if (!g_runtime.loggedResolveFailure) {
            Logger::Error("BridgeAssist: failed to resolve BlockPos class");
            g_runtime.loggedResolveFailure = true;
        }
        return false;
    }

    jmethodID ctor = env->GetMethodID(blockPosLocal, "<init>", "(III)V");
    ClearJni(env);
    if (!ctor) {
        if (!g_runtime.loggedResolveFailure) {
            Logger::Error("BridgeAssist: failed to resolve BlockPos ctor");
            g_runtime.loggedResolveFailure = true;
        }
        env->DeleteLocalRef(blockPosLocal);
        return false;
    }

    jclass worldClass = env->GetObjectClass(world);
    const char* names[] = { "d", "func_175623_d", "isAirBlock" };
    const char* sigs[] = { "(Lcj;)Z", "(Lnet/minecraft/util/BlockPos;)Z" };
    jmethodID isAirBlock = FindMethod(env, worldClass, names, CountOf(names), sigs, CountOf(sigs));
    if (worldClass)
        env->DeleteLocalRef(worldClass);

    if (!isAirBlock) {
        if (!g_runtime.loggedResolveFailure) {
            Logger::Error("BridgeAssist: failed to resolve World.isAirBlock");
            g_runtime.loggedResolveFailure = true;
        }
        env->DeleteLocalRef(blockPosLocal);
        return false;
    }

    if (!g_runtime.blockPosClass)
        g_runtime.blockPosClass = static_cast<jclass>(env->NewGlobalRef(blockPosLocal));
    env->DeleteLocalRef(blockPosLocal);

    g_runtime.blockPosCtor = ctor;
    g_runtime.isAirBlock = isAirBlock;
    g_runtime.loggedResolveFailure = false;
    Logger::Info("BridgeAssist: runtime mappings resolved");
    return g_runtime.blockPosClass != nullptr;
}

bool IsGameWindowFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg)
        return false;

    char className[256] = {};
    GetClassNameA(fg, className, sizeof(className));
    std::string cls(className);
    return cls.find("LWJGL") != std::string::npos ||
           cls.find("GLFW") != std::string::npos ||
           cls.find("SunAwtFrame") != std::string::npos;
}

bool IsKeyHeld(int vk) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool IsBlockItemName(const std::string& raw) {
    std::string name = raw;
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (name.empty())
        return false;

    if (name.find("sword") != std::string::npos ||
        name.find("pickaxe") != std::string::npos ||
        name.find(" axe") != std::string::npos ||
        name.find("shovel") != std::string::npos ||
        name.find("spade") != std::string::npos ||
        name.find("bow") != std::string::npos ||
        name.find("rod") != std::string::npos ||
        name.find("pearl") != std::string::npos ||
        name.find("potion") != std::string::npos ||
        name.find("bucket") != std::string::npos)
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
    if (!env || !stack)
        return 0;

    jclass cls = env->GetObjectClass(stack);
    int size = 1;
    const char* names[] = { "field_77994_a", "stackSize", "b" };
    for (const char* name : names) {
        jfieldID field = MappingResolver::Field(env, cls, { name }, "I");
        if (!field) {
            ClearJni(env);
            continue;
        }
        size = env->GetIntField(stack, field);
        ClearJni(env);
        break;
    }
    if (cls)
        env->DeleteLocalRef(cls);
    return size < 0 ? 0 : size;
}

bool MovementVectorFromInput(float yawDeg, float forwardInput, float strafeInput, double& x, double& z) {
    float forward = forwardInput;
    float strafe = strafeInput;
    float magnitude = std::sqrt(forward * forward + strafe * strafe);
    if (magnitude <= 0.001f)
        return false;

    forward /= magnitude;
    strafe /= magnitude;

    double yaw = yawDeg * kPi / 180.0;
    double sinYaw = std::sin(yaw);
    double cosYaw = std::cos(yaw);
    x = strafe * cosYaw - forward * sinYaw;
    z = forward * cosYaw + strafe * sinYaw;
    return true;
}

bool MovementVectorFromKeys(float yawDeg, double& x, double& z) {
    double yaw = yawDeg * kPi / 180.0;
    double forwardX = -std::sin(yaw);
    double forwardZ = std::cos(yaw);
    x = 0.0;
    z = 0.0;

    if (IsKeyHeld('W')) {
        x += forwardX;
        z += forwardZ;
    }
    if (IsKeyHeld('S')) {
        x -= forwardX;
        z -= forwardZ;
    }
    if (IsKeyHeld('A')) {
        x += forwardZ;
        z -= forwardX;
    }
    if (IsKeyHeld('D')) {
        x -= forwardZ;
        z += forwardX;
    }

    double length = std::sqrt(x * x + z * z);
    if (length <= 0.001)
        return false;

    x /= length;
    z /= length;
    return true;
}
}

void BridgeAssist::OnEnable() {
    m_mcHwnd = UIRendering::g_gameHwnd;
    m_rng.seed(static_cast<unsigned int>(std::chrono::steady_clock::now().time_since_epoch().count()));
    m_holdingShift = false;
    m_wasHoldingBlocks = false;
    m_lastBlockSlot = -1;
    m_lastStackSize = 0;
    m_postPlaceCounter = 0;
}

void BridgeAssist::OnDisable() {
    ReleaseSneak();
    m_postPlaceCounter = 0;
    m_wasHoldingBlocks = false;
    m_lastBlockSlot = -1;
    m_lastStackSize = 0;
}

bool BridgeAssist::IsMinecraftFocused() {
    return IsGameWindowFocused();
}

void BridgeAssist::SendKeyDown(int vk) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = static_cast<WORD>(vk);
    SendInput(1, &input, sizeof(INPUT));
}

void BridgeAssist::SendKeyUp(int vk) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = static_cast<WORD>(vk);
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(INPUT));
}

void BridgeAssist::PressSneak() {
    if (m_holdingShift)
        return;

    JNIEnv* env = Java::GetEnv();
    jobject settings = Minecraft::GetGameSettings();
    bool ok = GameSettings::SetSneakKeyState(settings, true);
    if (settings && env)
        env->DeleteLocalRef(settings);

    if (!ok)
        SendKeyDown(VK_LSHIFT);

    m_holdingShift = true;
}

void BridgeAssist::ReleaseSneak() {
    if (!m_holdingShift)
        return;

    JNIEnv* env = Java::GetEnv();
    jobject settings = Minecraft::GetGameSettings();
    bool ok = GameSettings::SetSneakKeyState(settings, false);
    if (settings && env)
        env->DeleteLocalRef(settings);

    if (!ok)
        SendKeyUp(VK_LSHIFT);

    m_holdingShift = false;
}

bool BridgeAssist::IsManualSneakDown() {
    return (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0 ||
           (GetAsyncKeyState(VK_RSHIFT) & 0x8000) != 0;
}

bool BridgeAssist::ReadPlayerState(PlayerState& state) {
    JNIEnv* env = Java::GetEnv();
    if (!env)
        return false;

    jobject player = Minecraft::GetThePlayer();
    if (!player)
        return false;

    state.x = Entity::GetPosX(player);
    state.y = Entity::GetPosY(player);
    state.z = Entity::GetPosZ(player);
    state.motionX = Entity::GetMotionX(player);
    state.motionY = Entity::GetMotionY(player);
    state.motionZ = Entity::GetMotionZ(player);
    state.yaw = Entity::GetRotationYaw(player);
    state.pitch = Entity::GetRotationPitch(player);
    state.width = (std::max)(0.1f, Entity::GetWidth(player));
    state.onGround = Entity::IsOnGround(player);
    state.moveForward = EntityPlayerSP::GetMoveForward(player);
    state.moveStrafing = EntityPlayerSP::GetMoveStrafing(player);

    env->DeleteLocalRef(player);
    ClearJni(env);
    return true;
}

bool BridgeAssist::GetMoveDirection(const PlayerState& state, double& x, double& z) const {
    return MovementVectorFromInput(state.yaw, state.moveForward, state.moveStrafing, x, z) ||
           MovementVectorFromKeys(state.yaw, x, z);
}

float BridgeAssist::GetEffectiveEdgeDistance() {
    float edgeDistance = std::clamp(m_edgeDistance, 0.01f, 0.20f);
    if (m_randomize) {
        std::uniform_real_distribution<float> dist(-0.006f, 0.006f);
        edgeDistance = std::clamp(edgeDistance + dist(m_rng), 0.01f, 0.20f);
    }
    return edgeDistance;
}

bool BridgeAssist::IsAirBlockAt(JNIEnv* env, jobject world, int x, int y, int z) {
    if (!EnsureRuntime(env, world))
        return false;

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

bool BridgeAssist::HasFootprintSupport(JNIEnv* env, jobject world, const PlayerState& state, double x, double z) {
    if (!env || !world)
        return true;

    const int y = static_cast<int>(std::floor(state.y - 0.01));
    const double half = std::clamp(static_cast<double>(state.width) * 0.5 - 0.05, 0.20, 0.28);
    const std::array<std::array<double, 2>, 5> samples = {{
        {{0.0, 0.0}},
        {{ half,  half}},
        {{ half, -half}},
        {{-half,  half}},
        {{-half, -half}}
    }};

    for (const auto& sample : samples) {
        int bx = static_cast<int>(std::floor(x + sample[0]));
        int bz = static_cast<int>(std::floor(z + sample[1]));
        if (!IsAirBlockAt(env, world, bx, y, bz))
            return true;
    }
    return false;
}

bool BridgeAssist::IsCloseToEdge(const PlayerState& state) {
    JNIEnv* env = Java::GetEnv();
    if (!env)
        return false;

    jobject world = Minecraft::GetTheWorld();
    if (!world)
        return false;

    double moveX = 0.0;
    double moveZ = 0.0;
    if (!GetMoveDirection(state, moveX, moveZ)) {
        env->DeleteLocalRef(world);
        ClearJni(env);
        return false;
    }

    bool currentSupported = HasFootprintSupport(env, world, state, state.x, state.z);
    if (!currentSupported) {
        env->DeleteLocalRef(world);
        ClearJni(env);
        return true;
    }

    double speed = std::sqrt(state.motionX * state.motionX + state.motionZ * state.motionZ);
    double edgeDistance = static_cast<double>(GetEffectiveEdgeDistance());
    double lookAhead = std::clamp((std::max)(speed + edgeDistance, edgeDistance), 0.03, 0.35);
    bool futureSupported = HasFootprintSupport(env, world, state, state.x + moveX * lookAhead, state.z + moveZ * lookAhead);

    env->DeleteLocalRef(world);
    ClearJni(env);
    return !futureSupported;
}

bool BridgeAssist::IsHoldingBlocks(int* slot, int* stackSize) {
    JNIEnv* env = Java::GetEnv();
    int current = ItemUtils::GetCurrentSlot();
    if (slot)
        *slot = current;
    if (stackSize)
        *stackSize = 0;
    if (!env)
        return false;

    jobject player = Minecraft::GetThePlayer();
    jobject inv = ItemUtils::GetInventory(env, player);
    jobject stack = ItemUtils::GetHotbarStack(env, inv, current);

    int size = stack ? StackSize(env, stack) : 0;
    bool holding = stack && size > 0 && IsBlockItemName(ItemUtils::StackDisplayName(env, stack));
    if (stackSize)
        *stackSize = holding ? size : 0;

    if (stack)
        env->DeleteLocalRef(stack);
    if (inv)
        env->DeleteLocalRef(inv);
    if (player)
        env->DeleteLocalRef(player);
    ClearJni(env);
    return holding;
}

void BridgeAssist::OnUpdate() {
    if (!m_data.enabled)
        return;

    m_mcHwnd = UIRendering::g_gameHwnd;
    if (!m_mcHwnd || !IsMinecraftFocused() || Minecraft::HasCurrentScreen()) {
        ReleaseSneak();
        m_postPlaceCounter = 0;
        m_wasHoldingBlocks = false;
        m_lastBlockSlot = -1;
        m_lastStackSize = 0;
        return;
    }

    int blockSlot = -1;
    int stackSize = 0;
    bool holdingBlocks = IsHoldingBlocks(&blockSlot, &stackSize);
    bool blockPlaced = m_wasHoldingBlocks &&
                       blockSlot == m_lastBlockSlot &&
                       m_lastStackSize > 0 &&
                       stackSize < m_lastStackSize;

    if (blockPlaced && m_releaseAfterPlace) {
        m_postPlaceCounter = std::clamp(m_postPlaceSneakTicks, 0, 3);
        if (m_postPlaceCounter <= 0)
            ReleaseSneak();

        m_wasHoldingBlocks = holdingBlocks;
        m_lastBlockSlot = blockSlot;
        m_lastStackSize = stackSize;
        return;
    }

    if (m_postPlaceCounter > 0) {
        --m_postPlaceCounter;
        PressSneak();
        m_wasHoldingBlocks = holdingBlocks;
        m_lastBlockSlot = blockSlot;
        m_lastStackSize = stackSize;
        return;
    }

    PlayerState state{};
    if (!ReadPlayerState(state)) {
        ReleaseSneak();
        return;
    }

    double moveX = 0.0;
    double moveZ = 0.0;
    bool moving = GetMoveDirection(state, moveX, moveZ);
    bool manualSneak = IsManualSneakDown() && !m_holdingShift;
    bool conditionsMet = moving && !manualSneak;
    conditionsMet = conditionsMet && (!m_onlyOnGround || (state.onGround && std::abs(state.motionY) < 0.35));
    conditionsMet = conditionsMet && (!m_conditionHoldingBlocks || holdingBlocks);
    conditionsMet = conditionsMet && (!m_conditionLookingDown || state.pitch >= m_pitchThreshold);

    bool shouldSneak = conditionsMet && IsCloseToEdge(state);
    if (shouldSneak)
        PressSneak();
    else
        ReleaseSneak();

    m_wasHoldingBlocks = holdingBlocks;
    m_lastBlockSlot = blockSlot;
    m_lastStackSize = stackSize;
}

void BridgeAssist::DrawSettings() {
    ImGui::TextWrapped("Eagle only: sneaks when the next step would leave the block edge, then releases after a block place.");
    ImGui::Spacing();

    ImGui::SetNextItemWidth(220);
    ImGui::SliderFloat("Edge Distance", &m_edgeDistance, 0.01f, 0.20f, "%.3f blocks");

    ImGui::SetNextItemWidth(220);
    ImGui::SliderInt("Post-place Sneak", &m_postPlaceSneakTicks, 0, 3, "%d ticks");

    ImGui::Checkbox("Only On Ground", &m_onlyOnGround);
    ImGui::Checkbox("Holding Blocks", &m_conditionHoldingBlocks);
    ImGui::Checkbox("Looking Down", &m_conditionLookingDown);
    if (m_conditionLookingDown) {
        ImGui::SetNextItemWidth(220);
        ImGui::SliderFloat("Pitch", &m_pitchThreshold, 30.0f, 89.0f, "%.0f deg");
    }
    ImGui::Checkbox("Release After Place", &m_releaseAfterPlace);
    ImGui::Checkbox("Randomize", &m_randomize);
}

nlohmann::json BridgeAssist::SaveSettings() const {
    return {
        { "pitchThreshold", m_pitchThreshold },
        { "edgeDistance", m_edgeDistance },
        { "postPlaceSneakTicks", m_postPlaceSneakTicks },
        { "randomize", m_randomize },
        { "onlyOnGround", m_onlyOnGround },
        { "conditionHoldingBlocks", m_conditionHoldingBlocks },
        { "conditionLookingDown", m_conditionLookingDown },
        { "releaseAfterPlace", m_releaseAfterPlace }
    };
}

void BridgeAssist::LoadSettings(const nlohmann::json& settings) {
    m_pitchThreshold = settings.value("pitchThreshold", m_pitchThreshold);
    m_edgeDistance = settings.value("edgeDistance", settings.value("edgeOffset", m_edgeDistance));
    m_postPlaceSneakTicks = settings.value("postPlaceSneakTicks",
                                           settings.value("unsneakDelayTicks",
                                                          settings.value("releaseDelayTicks", m_postPlaceSneakTicks)));
    m_randomize = settings.value("randomize", settings.value("randomizeOffset", m_randomize));
    m_onlyOnGround = settings.value("onlyOnGround", m_onlyOnGround);
    m_conditionHoldingBlocks = settings.value("conditionHoldingBlocks", m_conditionHoldingBlocks);
    m_conditionLookingDown = settings.value("conditionLookingDown", m_conditionLookingDown);
    m_releaseAfterPlace = settings.value("releaseAfterPlace", m_releaseAfterPlace);

    m_pitchThreshold = std::clamp(m_pitchThreshold, 30.0f, 89.0f);
    m_edgeDistance = std::clamp(m_edgeDistance, 0.01f, 0.20f);
    m_postPlaceSneakTicks = std::clamp(m_postPlaceSneakTicks, 0, 3);
}
