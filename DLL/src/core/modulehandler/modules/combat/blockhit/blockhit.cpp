#include "blockhit.h"
#include "../../../../java/java.h"
#include "../../../../managers/target_snapshot_manager.h"
#include "../../../../rendering/uirendering.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/item_utils.h"
#include "imgui.h"

#include <Windows.h>
#include <algorithm>

namespace {
BlockHit* g_instance = nullptr;

bool MinecraftFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    char className[256] = {};
    GetClassNameA(fg, className, sizeof(className));
    std::string cls(className);
    return cls.find("LWJGL") != std::string::npos ||
        cls.find("GLFW") != std::string::npos ||
        cls.find("SunAwtFrame") != std::string::npos;
}

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    return value;
}
}

void BlockHit::NotifyAttack(std::chrono::steady_clock::time_point now) {
    if (g_instance && g_instance->IsEnabled())
        g_instance->TryTrigger(now, true);
}

void BlockHit::OnEnable() {
    g_instance = this;
    m_rng.seed((unsigned int)std::chrono::steady_clock::now().time_since_epoch().count());
    m_leftWasDown = false;
    m_blockActive = false;
    m_releaseWhenDone = false;
    m_pendingStart = false;
    m_lastBlockTime = std::chrono::steady_clock::now() - std::chrono::milliseconds(m_cooldownMs);
    m_lastPredictCheck = {};
}

void BlockHit::OnDisable() {
    EndBlock();
    m_pendingStart = false;
    if (g_instance == this)
        g_instance = nullptr;
}

bool BlockHit::ChancePassed() {
    int chance = std::clamp(m_chance, 0, 100);
    if (chance >= 100) return true;
    if (chance <= 0) return false;
    std::uniform_int_distribution<int> dist(1, 100);
    return dist(m_rng) <= chance;
}

bool BlockHit::IsRightMouseDown() const {
    return (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
}

void BlockHit::SendRightMouseDown() {
    HWND hwnd = UIRendering::g_gameHwnd;
    if (!hwnd) return;
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(hwnd, &pt);
    PostMessage(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(pt.x, pt.y));
}

void BlockHit::SendRightMouseUp() {
    HWND hwnd = UIRendering::g_gameHwnd;
    if (!hwnd) return;
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(hwnd, &pt);
    PostMessage(hwnd, WM_RBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
}

bool BlockHit::IsHoldingWeapon() {
    JNIEnv* env = Java::GetEnv();
    jobject player = Minecraft::GetThePlayer();
    if (!env || !player)
        return false;

    jobject inv = ItemUtils::GetInventory(env, player);
    int slot = ItemUtils::GetCurrentSlot();
    jobject stack = ItemUtils::GetHotbarStack(env, inv, slot);
    std::string name = Lower(ItemUtils::StackDisplayName(env, stack));
    if (stack) env->DeleteLocalRef(stack);
    if (inv) env->DeleteLocalRef(inv);
    if (player) env->DeleteLocalRef(player);

    return name.find("sword") != std::string::npos ||
        (name.find("axe") != std::string::npos && name.find("pickaxe") == std::string::npos);
}

bool BlockHit::ShouldPredict(std::chrono::steady_clock::time_point now) {
    if (m_mode != 2)
        return false;
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastPredictCheck).count() < 35)
        return false;
    m_lastPredictCheck = now;

    TargetQuery query{};
    query.range = m_predictRange;
    query.fov = m_predictFov;
    query.ignoreFriends = m_ignoreFriends;
    query.ignoreTeams = m_ignoreTeams;
    query.ignoreInvisible = m_ignoreInvisible;
    query.sortMode = 0;
    TargetCandidate target{};
    return TargetSnapshotManager::FindBest(query, target);
}

void BlockHit::TryTrigger(std::chrono::steady_clock::time_point now, bool fromAutoClicker) {
    if (!MinecraftFocused() || Minecraft::HasCurrentScreen())
        return;
    if (m_requireMouseDown && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000))
        return;
    if (m_weaponsOnly && !IsHoldingWeapon())
        return;
    if (m_mode == 0 && fromAutoClicker)
        return;
    if (m_mode == 1 && !fromAutoClicker)
        return;
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastBlockTime).count() < m_cooldownMs)
        return;
    if (!ChancePassed())
        return;

    if (m_delayMs > 0) {
        m_pendingStart = true;
        m_pendingStartTime = now + std::chrono::milliseconds(m_delayMs);
    } else {
        BeginBlock(now);
    }
}

void BlockHit::BeginBlock(std::chrono::steady_clock::time_point now) {
    if (m_blockActive)
        return;

    m_releaseWhenDone = !IsRightMouseDown();
    if (m_releaseWhenDone)
        SendRightMouseDown();

    m_blockActive = true;
    m_pendingStart = false;
    m_releaseTime = now + std::chrono::milliseconds(m_holdMs);
    m_lastBlockTime = now;
}

void BlockHit::EndBlock() {
    if (m_blockActive && m_releaseWhenDone)
        SendRightMouseUp();
    m_blockActive = false;
    m_releaseWhenDone = false;
}

void BlockHit::ProcessTimers(std::chrono::steady_clock::time_point now) {
    if (m_pendingStart && now >= m_pendingStartTime)
        BeginBlock(now);
    if (m_blockActive && now >= m_releaseTime)
        EndBlock();
}

void BlockHit::OnUpdate() {
    auto now = std::chrono::steady_clock::now();
    ProcessTimers(now);

    bool leftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool leftPressed = leftDown && !m_leftWasDown;
    m_leftWasDown = leftDown;

    if (m_mode == 0 && leftPressed)
        TryTrigger(now, false);
    else if (m_mode == 2 && ShouldPredict(now))
        TryTrigger(now, false);
}

void BlockHit::DrawSettings() {
    const char* modes[] = { "Manual", "Auto", "Predict" };
    ImGui::TextWrapped("Briefly blocks after attacks. Lag mode is intentionally not implemented.");
    ImGui::Spacing();

    ImGui::Text("Mode");
    ImGui::SetNextItemWidth(190);
    ImGui::Combo("##blockhit_mode", &m_mode, modes, IM_ARRAYSIZE(modes));
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Manual reacts to physical clicks. Auto reacts to AutoClicker hits. Predict blocks when a target is in range.");

    ImGui::SetNextItemWidth(190);
    ImGui::SliderInt("Chance", &m_chance, 0, 100, "%d%%");
    ImGui::Checkbox("Require Mouse Down", &m_requireMouseDown);
    ImGui::Checkbox("Weapons Only", &m_weaponsOnly);

    ImGui::Spacing();
    ImGui::SetNextItemWidth(190);
    ImGui::SliderInt("Delay", &m_delayMs, 0, 120, "%d ms");
    ImGui::SetNextItemWidth(190);
    ImGui::SliderInt("Hold", &m_holdMs, 20, 180, "%d ms");
    ImGui::SetNextItemWidth(190);
    ImGui::SliderInt("Cooldown", &m_cooldownMs, 40, 350, "%d ms");

    if (m_mode == 2) {
        ImGui::Spacing();
        ImGui::SetNextItemWidth(190);
        ImGui::SliderFloat("Range", &m_predictRange, 2.5f, 6.0f, "%.1f");
        ImGui::SetNextItemWidth(190);
        ImGui::SliderFloat("FOV", &m_predictFov, 20.0f, 180.0f, "%.0f");
        ImGui::Checkbox("Ignore Friends", &m_ignoreFriends);
        ImGui::Checkbox("Ignore Teams", &m_ignoreTeams);
        ImGui::Checkbox("Ignore Invisible", &m_ignoreInvisible);
    }
}

nlohmann::json BlockHit::SaveSettings() const {
    return {
        {"mode", m_mode},
        {"chance", m_chance},
        {"requireMouseDown", m_requireMouseDown},
        {"weaponsOnly", m_weaponsOnly},
        {"ignoreFriends", m_ignoreFriends},
        {"ignoreTeams", m_ignoreTeams},
        {"ignoreInvisible", m_ignoreInvisible},
        {"delayMs", m_delayMs},
        {"holdMs", m_holdMs},
        {"cooldownMs", m_cooldownMs},
        {"predictRange", m_predictRange},
        {"predictFov", m_predictFov}
    };
}

void BlockHit::LoadSettings(const nlohmann::json& settings) {
    m_mode = std::clamp(settings.value("mode", m_mode), 0, 2);
    m_chance = std::clamp(settings.value("chance", m_chance), 0, 100);
    m_requireMouseDown = settings.value("requireMouseDown", m_requireMouseDown);
    m_weaponsOnly = settings.value("weaponsOnly", m_weaponsOnly);
    m_ignoreFriends = settings.value("ignoreFriends", m_ignoreFriends);
    m_ignoreTeams = settings.value("ignoreTeams", m_ignoreTeams);
    m_ignoreInvisible = settings.value("ignoreInvisible", m_ignoreInvisible);
    m_delayMs = std::clamp(settings.value("delayMs", m_delayMs), 0, 120);
    m_holdMs = std::clamp(settings.value("holdMs", m_holdMs), 20, 180);
    m_cooldownMs = std::clamp(settings.value("cooldownMs", m_cooldownMs), 40, 350);
    m_predictRange = std::clamp(settings.value("predictRange", m_predictRange), 2.5f, 6.0f);
    m_predictFov = std::clamp(settings.value("predictFov", m_predictFov), 20.0f, 180.0f);
}
