#include "autotool.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../java/java.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

static std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });
    return value;
}

static jmethodID FindMethod(JNIEnv* env, jclass cls, const char* const* names, int count, const char* sig) {
    if (!env || !cls) return nullptr;
    for (int i = 0; i < count; ++i) {
        jmethodID method = env->GetMethodID(cls, names[i], sig);
        if (method) return method;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    return nullptr;
}

static jobject CallObjectAny(JNIEnv* env, jobject obj, const char* const* names, int count, const char* sig) {
    if (!env || !obj) return nullptr;
    jclass cls = env->GetObjectClass(obj);
    jmethodID method = FindMethod(env, cls, names, count, sig);
    jobject result = method ? env->CallObjectMethod(obj, method) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result = nullptr;
    }
    if (cls) env->DeleteLocalRef(cls);
    return result;
}

static jobject CallObjectAnyArg(JNIEnv* env, jobject obj, const char* const* names, int count, const char* sig, jobject arg) {
    if (!env || !obj || !arg) return nullptr;
    jclass cls = env->GetObjectClass(obj);
    jmethodID method = FindMethod(env, cls, names, count, sig);
    jobject result = method ? env->CallObjectMethod(obj, method, arg) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result = nullptr;
    }
    if (cls) env->DeleteLocalRef(cls);
    return result;
}

static std::string TargetBlockName() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return "";

    jobject mouseOver = Minecraft::GetObjectMouseOver();
    jobject world = Minecraft::GetTheWorld();
    if (!mouseOver || !world) {
        if (mouseOver) env->DeleteLocalRef(mouseOver);
        if (world) env->DeleteLocalRef(world);
        return "";
    }

    const char* posMethods[] = { "func_178782_a", "getBlockPos", "a" };
    jobject blockPos = CallObjectAny(env, mouseOver, posMethods, 3, "()Lcj;");
    if (!blockPos)
        blockPos = CallObjectAny(env, mouseOver, posMethods, 3, "()Lnet/minecraft/util/BlockPos;");

    std::string result;
    if (blockPos) {
        const char* stateMethods[] = { "func_180495_p", "getBlockState", "p" };
        jobject state = CallObjectAnyArg(env, world, stateMethods, 3, "(Lcj;)Lalz;", blockPos);
        if (!state)
            state = CallObjectAnyArg(env, world, stateMethods, 3, "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", blockPos);
        if (state) {
            const char* blockMethods[] = { "func_177230_c", "getBlock", "c" };
            jobject block = CallObjectAny(env, state, blockMethods, 3, "()Lafh;");
            if (!block)
                block = CallObjectAny(env, state, blockMethods, 3, "()Lnet/minecraft/block/Block;");
            result = Lower(ItemUtils::JavaToString(env, block ? block : state));
            if (block) env->DeleteLocalRef(block);
            env->DeleteLocalRef(state);
        }
        env->DeleteLocalRef(blockPos);
    }

    env->DeleteLocalRef(mouseOver);
    env->DeleteLocalRef(world);
    return result;
}

static bool ContainsAny(const std::string& value, std::initializer_list<const char*> needles) {
    for (const char* needle : needles)
        if (value.find(needle) != std::string::npos)
            return true;
    return false;
}

static const char* PreferredToolForBlock(const std::string& block) {
    if (block.empty()) return nullptr;
    if (ContainsAny(block, { "log", "wood", "plank", "chest", "fence", "door", "ladder", "crafting", "bookshelf", "melon", "pumpkin" }))
        return "axe";
    if (ContainsAny(block, { "stone", "ore", "cobble", "brick", "obsidian", "netherrack", "sandstone", "quartz", "prismarine", "anvil", "furnace" }))
        return "pickaxe";
    if (ContainsAny(block, { "dirt", "grass", "sand", "gravel", "clay", "snow", "soul_sand", "farmland", "mycelium" }))
        return "shovel";
    return nullptr;
}

static bool IsToolKind(const std::string& itemName, const char* kind) {
    if (!kind || itemName.empty()) return false;
    std::string name = Lower(itemName);
    if (strcmp(kind, "axe") == 0)
        return name.find("axe") != std::string::npos && name.find("pickaxe") == std::string::npos;
    if (strcmp(kind, "pickaxe") == 0)
        return name.find("pickaxe") != std::string::npos;
    if (strcmp(kind, "shovel") == 0)
        return name.find("shovel") != std::string::npos || name.find("spade") != std::string::npos;
    if (strcmp(kind, "sword") == 0)
        return name.find("sword") != std::string::npos;
    return name.find(kind) != std::string::npos;
}

static int FindHotbarToolKind(const char* kind) {
    for (int i = 0; i < 9; ++i) {
        if (IsToolKind(ItemUtils::GetHotbarItemName(i), kind))
            return i;
    }
    return -1;
}

static int FindBestTool(const std::string& blockName) {
    const char* preferred = PreferredToolForBlock(blockName);
    if (preferred) {
        int slot = FindHotbarToolKind(preferred);
        if (slot >= 0) return slot;
    }
    int current = ItemUtils::GetCurrentSlot();
    std::string currentName = Lower(ItemUtils::GetHotbarItemName(current));
    if (IsToolKind(currentName, "axe") || IsToolKind(currentName, "pickaxe") || IsToolKind(currentName, "shovel"))
        return current;
    int pickaxe = FindHotbarToolKind("pickaxe");
    if (pickaxe >= 0) return pickaxe;
    int axe = FindHotbarToolKind("axe");
    if (axe >= 0) return axe;
    return FindHotbarToolKind("shovel");
}

void AutoTool::OnEnable() {
    m_previousSlot = -1;
    m_holdStart = 0;
    m_wasHolding = false;
}

void AutoTool::OnDisable() {
    if (m_switchBack && m_previousSlot >= 0)
        ItemUtils::SetCurrentSlot(m_previousSlot);
    m_previousSlot = -1;
}

void AutoTool::OnUpdate() {
    if (Minecraft::HasCurrentScreen()) return;
    bool holding = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (holding && !m_wasHolding) {
        m_holdStart = GetTickCount();
        m_previousSlot = ItemUtils::GetCurrentSlot();
    }
    if (!holding && m_wasHolding && m_switchBack && m_previousSlot >= 0) {
        ItemUtils::SetCurrentSlot(m_previousSlot);
        m_previousSlot = -1;
    }
    m_wasHolding = holding;
    if (!holding) return;
    if (m_onlySneaking && !(GetAsyncKeyState(VK_LSHIFT) & 0x8000)) return;
    if (GetTickCount() - m_holdStart < (DWORD)m_delayMs) return;

    int slot = -1;
    if (m_allowTool)
        slot = FindBestTool(TargetBlockName());
    if (slot < 0 && m_allowSword)
        slot = FindHotbarToolKind("sword");
    if (slot >= 0)
        ItemUtils::SetCurrentSlot(slot);
}

void AutoTool::DrawSettings() {
    ImGui::SliderInt("Activation Time", &m_delayMs, 0, 300, "%d ms");
    ImGui::Checkbox("Switch Back", &m_switchBack);
    ImGui::Checkbox("Allow Tools", &m_allowTool);
    ImGui::Checkbox("Allow Sword", &m_allowSword);
    ImGui::Checkbox("Only While Sneaking", &m_onlySneaking);
}

nlohmann::json AutoTool::SaveSettings() const {
    return {
        {"delayMs", m_delayMs},
        {"switchBack", m_switchBack},
        {"allowSword", m_allowSword},
        {"allowTool", m_allowTool},
        {"onlySneaking", m_onlySneaking}
    };
}

void AutoTool::LoadSettings(const nlohmann::json& settings) {
    m_delayMs = std::clamp(settings.value("delayMs", m_delayMs), 0, 300);
    m_switchBack = settings.value("switchBack", m_switchBack);
    m_allowSword = settings.value("allowSword", m_allowSword);
    m_allowTool = settings.value("allowTool", m_allowTool);
    m_onlySneaking = settings.value("onlySneaking", m_onlySneaking);
}
