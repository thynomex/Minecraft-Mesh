#include "autotool.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/util/Vec3.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../java/java.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cmath>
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
        jmethodID method = MappingResolver::Method(env, cls, { names[i] }, sig);
        if (method) return method;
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

static int CallIntAny(JNIEnv* env, jobject obj, const char* const* names, int count) {
    if (!env || !obj) return 0;
    jclass cls = env->GetObjectClass(obj);
    jmethodID method = FindMethod(env, cls, names, count, "()I");
    int result = method ? env->CallIntMethod(obj, method) : 0;
    if (env->ExceptionCheck())
        env->ExceptionClear();
    if (cls) env->DeleteLocalRef(cls);
    return result;
}

static jobject GetObjectFieldAny(JNIEnv* env, jobject obj, const char* const* names, int nameCount,
                                 const char* const* sigs, int sigCount) {
    if (!env || !obj) return nullptr;
    jclass cls = env->GetObjectClass(obj);
    if (!cls) return nullptr;

    jobject result = nullptr;
    for (int i = 0; i < nameCount && !result; ++i) {
        for (int s = 0; s < sigCount && !result; ++s) {
            jfieldID field = MappingResolver::Field(env, cls, { names[i] }, sigs[s]);
            if (!field) {
                if (env->ExceptionCheck()) env->ExceptionClear();
                continue;
            }
            result = env->GetObjectField(obj, field);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                result = nullptr;
            }
        }
    }

    env->DeleteLocalRef(cls);
    return result;
}

static bool MouseOverHitIsBlock(JNIEnv* env, jobject mouseOver) {
    if (!env || !mouseOver)
        return false;

    const char* typeNames[] = { "field_72313_a", "typeOfHit", "a" };
    const char* typeSigs[] = {
        "Lauh$a;",
        "Laui$a;",
        "Lnet/minecraft/util/MovingObjectPosition$MovingObjectType;"
    };
    jobject type = GetObjectFieldAny(env, mouseOver, typeNames, 3, typeSigs, 3);
    if (!type)
        return false;

    bool isBlock = false;
    jclass enumClass = env->GetObjectClass(type);
    jmethodID ordinalMethod = enumClass ? env->GetMethodID(enumClass, "ordinal", "()I") : nullptr;
    if (ordinalMethod) {
        jint ordinal = env->CallIntMethod(type, ordinalMethod);
        if (!env->ExceptionCheck())
            isBlock = (ordinal == 1);
        else
            env->ExceptionClear();
    } else if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }

    if (enumClass) env->DeleteLocalRef(enumClass);
    env->DeleteLocalRef(type);
    return isBlock;
}

static float CallFloatAny(JNIEnv* env, jobject obj, const char* const* names, int nameCount,
                          const char* const* sigs, int sigCount, jobject arg) {
    if (!env || !obj || !arg) return -1.0f;
    jclass cls = env->GetObjectClass(obj);
    if (!cls) return -1.0f;

    for (int i = 0; i < nameCount; ++i) {
        for (int s = 0; s < sigCount; ++s) {
            jmethodID method = MappingResolver::Method(env, cls, { names[i] }, sigs[s]);
            if (!method) {
                if (env->ExceptionCheck()) env->ExceptionClear();
                continue;
            }

            float result = env->CallFloatMethod(obj, method, arg);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                continue;
            }
            env->DeleteLocalRef(cls);
            return result;
        }
    }

    env->DeleteLocalRef(cls);
    return -1.0f;
}

static jobject CallItemGetter(JNIEnv* env, jobject stack) {
    if (!env || !stack) return nullptr;
    const char* names[] = { "func_77973_b", "getItem", "b" };
    const char* sigs[] = { "()Lzw;", "()Lnet/minecraft/item/Item;", "()Ljava/lang/Object;" };
    jclass cls = env->GetObjectClass(stack);
    if (!cls) return nullptr;

    jobject item = nullptr;
    for (const char* name : names) {
        for (const char* sig : sigs) {
            jmethodID method = MappingResolver::Method(env, cls, { name }, sig);
            if (!method) {
                if (env->ExceptionCheck()) env->ExceptionClear();
                continue;
            }
            item = env->CallObjectMethod(stack, method);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                item = nullptr;
            }
            break;
        }
        if (item) break;
    }

    env->DeleteLocalRef(cls);
    return item;
}

static float ToolSpeedAgainstBlock(JNIEnv* env, jobject stack, jobject block) {
    if (!env || !stack || !block) return -1.0f;

    const char* stackMethods[] = { "func_150997_a", "getStrVsBlock", "a" };
    const char* stackSigs[] = {
        "(Lafh;)F",
        "(Lnet/minecraft/block/Block;)F"
    };
    float speed = CallFloatAny(env, stack, stackMethods, 3, stackSigs, 2, block);
    if (speed >= 0.0f)
        return speed;

    jobject item = CallItemGetter(env, stack);
    if (!item)
        return -1.0f;

    jclass itemClass = env->GetObjectClass(item);
    const char* itemMethods[] = { "func_150893_a", "getStrVsBlock", "a" };
    const char* itemSigs[] = {
        "(Lzx;Lafh;)F",
        "(Lnet/minecraft/item/ItemStack;Lnet/minecraft/block/Block;)F"
    };

    for (const char* name : itemMethods) {
        for (const char* sig : itemSigs) {
            jmethodID method = MappingResolver::Method(env, itemClass, { name }, sig);
            if (!method) {
                if (env->ExceptionCheck()) env->ExceptionClear();
                continue;
            }
            speed = env->CallFloatMethod(item, method, stack, block);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                continue;
            }
            if (itemClass) env->DeleteLocalRef(itemClass);
            env->DeleteLocalRef(item);
            return speed;
        }
    }

    if (itemClass) env->DeleteLocalRef(itemClass);
    env->DeleteLocalRef(item);
    return -1.0f;
}

static float CurrentBlockReachDistance(JNIEnv* env) {
    constexpr float kSurvivalReach = 4.5f;
    if (!env) return kSurvivalReach;

    jobject mc = Minecraft::GetInstance();
    if (!mc) return kSurvivalReach;
    jobject controller = MappingResolver::GetObjectFieldAny(env, mc,
        { "field_71442_b", "playerController", "c" }, McClassId::PlayerControllerMP);
    if (!controller)
        controller = MappingResolver::FindAssignableField(env, mc, McClassId::PlayerControllerMP);

    if (!controller)
        return kSurvivalReach;

    float reach = kSurvivalReach;
    jclass controllerClass = env->GetObjectClass(controller);
    const char* methodNames[] = { "func_78757_d", "getBlockReachDistance", "d" };
    for (const char* name : methodNames) {
        jmethodID method = MappingResolver::Method(env, controllerClass, { name }, "()F");
        if (!method) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            continue;
        }
        reach = env->CallFloatMethod(controller, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            reach = kSurvivalReach;
            continue;
        }
        break;
    }

    if (controllerClass) env->DeleteLocalRef(controllerClass);
    env->DeleteLocalRef(controller);
    if (reach < 1.0f || reach > 6.0f)
        reach = kSurvivalReach;
    return reach;
}

static bool MouseHitWithinReach(JNIEnv* env, jobject mouseOver) {
    if (!env || !mouseOver)
        return false;

    if (!MouseOverHitIsBlock(env, mouseOver))
        return false;

    const char* hitNames[] = { "field_72307_f", "hitVec", "c", "f" };
    const char* hitSigs[] = { "Laui;", "Lnet/minecraft/util/Vec3;" };
    jobject hitVec = GetObjectFieldAny(env, mouseOver, hitNames, 4, hitSigs, 2);
    if (!hitVec)
        return false;

    jobject player = Minecraft::GetThePlayer();
    if (!player) {
        env->DeleteLocalRef(hitVec);
        return false;
    }

    double px = Entity::GetPosX(player);
    double py = Entity::GetPosY(player) + Entity::GetEyeHeight(player);
    double pz = Entity::GetPosZ(player);
    env->DeleteLocalRef(player);

    double dx = Vec3::GetX(hitVec) - px;
    double dy = Vec3::GetY(hitVec) - py;
    double dz = Vec3::GetZ(hitVec) - pz;
    env->DeleteLocalRef(hitVec);

    double reach = (double)CurrentBlockReachDistance(env) + 0.01;
    return dx * dx + dy * dy + dz * dz <= reach * reach;
}

struct TargetBlockInfo {
    jobject block = nullptr;
    std::string name;
};

static bool IsAirBlockName(const std::string& block);

static std::string BlockName(JNIEnv* env, jobject block, jobject state) {
    if (!env) return "";
    std::string name;
    if (block) {
        jclass blockClass = env->GetObjectClass(block);
        const char* stringMethods[] = {
            "func_149739_a", "getUnlocalizedName", "a",
            "func_149732_F", "getLocalizedName", "f"
        };
        for (const char* methodName : stringMethods) {
            jmethodID method = blockClass ? MappingResolver::Method(env, blockClass, { methodName }, "()Ljava/lang/String;") : nullptr;
            if (!method) {
                if (env->ExceptionCheck()) env->ExceptionClear();
                continue;
            }
            jstring raw = (jstring)env->CallObjectMethod(block, method);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                continue;
            }
            name = Lower(ItemUtils::JavaToString(env, raw));
            if (raw) env->DeleteLocalRef(raw);
            if (!name.empty())
                break;
        }
        if (blockClass) env->DeleteLocalRef(blockClass);
    }
    if (name.empty())
        name = Lower(ItemUtils::JavaToString(env, block ? block : state));
    return name;
}

static TargetBlockInfo TargetBlock() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return {};

    jobject mouseOver = Minecraft::GetObjectMouseOver();
    jobject world = Minecraft::GetTheWorld();
    if (!mouseOver || !world) {
        if (mouseOver) env->DeleteLocalRef(mouseOver);
        if (world) env->DeleteLocalRef(world);
        return {};
    }

    if (!MouseHitWithinReach(env, mouseOver)) {
        env->DeleteLocalRef(mouseOver);
        env->DeleteLocalRef(world);
        return {};
    }

    const char* posMethods[] = { "func_178782_a", "getBlockPos", "a" };
    jobject blockPos = CallObjectAny(env, mouseOver, posMethods, 3, "()Lcj;");
    if (!blockPos)
        blockPos = CallObjectAny(env, mouseOver, posMethods, 3, "()Lnet/minecraft/util/BlockPos;");

    TargetBlockInfo result;
    if (blockPos) {
        const char* stateMethods[] = { "func_180495_p", "getBlockState", "p" };
        jobject state = CallObjectAnyArg(env, world, stateMethods, 3, "(Lcj;)Lalz;", blockPos);
        if (!state)
            state = CallObjectAnyArg(env, world, stateMethods, 3, "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", blockPos);
        if (state) {
            const char* blockMethods[] = { "func_177230_c", "getBlock", "c" };
            result.block = CallObjectAny(env, state, blockMethods, 3, "()Lafh;");
            if (!result.block)
                result.block = CallObjectAny(env, state, blockMethods, 3, "()Lnet/minecraft/block/Block;");
            result.name = BlockName(env, result.block, state);
            if (IsAirBlockName(result.name)) {
                if (result.block) {
                    env->DeleteLocalRef(result.block);
                    result.block = nullptr;
                }
                result.name.clear();
            }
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

static bool IsAirBlockName(const std::string& block) {
    return block.empty() ||
           block == "air" ||
           block == "tile.air" ||
           block == "tile.air.name" ||
           block.find("tile.air") != std::string::npos ||
           block.find("minecraft:air") != std::string::npos ||
           block.find("block{minecraft:air}") != std::string::npos ||
           block.find("blockair") != std::string::npos;
}

static const char* PreferredToolForBlock(const std::string& block) {
    if (block.empty()) return nullptr;
    if (ContainsAny(block, { "log", "wood", "tree", "plank", "chest", "fence", "door", "ladder", "crafting", "workbench", "bookshelf", "melon", "pumpkin", "noteblock", "jukebox" }))
        return "axe";
    if (ContainsAny(block, { "stone", "ore", "cobble", "brick", "obsidian", "netherrack", "sandstone", "quartz", "prismarine", "anvil", "furnace", "hopper", "dispenser", "dropper", "rail", "iron", "gold", "diamond", "emerald", "lapis", "redstone", "coal" }))
        return "pickaxe";
    if (ContainsAny(block, { "dirt", "grass", "sand", "gravel", "clay", "snow", "soul_sand", "farmland", "mycelium", "podzol" }))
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
    HotbarCache::Refresh(false);
    for (int i = 0; i < 9; ++i) {
        if (IsToolKind(HotbarCache::Slot(i).displayName, kind))
            return i;
    }
    return -1;
}

static int FindBestTool(jobject block, const std::string& blockName) {
    if (!block && IsAirBlockName(blockName))
        return -1;

    const char* preferred = PreferredToolForBlock(blockName);
    HotbarCache::Refresh(true);

    JNIEnv* env = Java::GetEnv();
    if (env && block) {
        jobject player = Minecraft::GetThePlayer();
        jobject inv = ItemUtils::GetInventory(env, player);
        int current = ItemUtils::GetCurrentSlot();
        float currentSpeed = -1.0f;
        float bestSpeed = -1.0f;
        int bestSlot = -1;

        for (int i = 0; inv && i < 9; ++i) {
            jobject stack = ItemUtils::GetHotbarStack(env, inv, i);
            if (!stack)
                continue;

            float speed = ToolSpeedAgainstBlock(env, stack, block);
            if (i == current)
                currentSpeed = speed;
            if (speed > bestSpeed + 0.001f) {
                bestSpeed = speed;
                bestSlot = i;
            }
            env->DeleteLocalRef(stack);
        }

        if (inv) env->DeleteLocalRef(inv);
        if (player) env->DeleteLocalRef(player);

        if (bestSlot >= 0 && bestSpeed > 1.0f && bestSpeed > currentSpeed + 0.001f)
            return bestSlot;
        if (current >= 0 && current <= 8 && currentSpeed >= bestSpeed - 0.001f && currentSpeed > 1.0f)
            return current;
    }

    if (preferred) {
        int slot = FindHotbarToolKind(preferred);
        if (slot >= 0) return slot;
    }
    if (!block)
        return -1;
    int current = HotbarCache::CurrentSlot();
    std::string currentName = HotbarCache::Slot(current).lowerName;
    if (IsToolKind(currentName, "axe") || IsToolKind(currentName, "pickaxe") || IsToolKind(currentName, "shovel"))
        return current;
    return -1;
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
    TargetBlockInfo target{};
    if (m_allowTool) {
        target = TargetBlock();
        if (target.block || !target.name.empty())
            slot = FindBestTool(target.block, target.name);
    }
    if (target.block) {
        JNIEnv* env = Java::GetEnv();
        if (env) env->DeleteLocalRef(target.block);
    }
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
