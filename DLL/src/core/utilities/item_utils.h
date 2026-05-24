#pragma once
#include "../java/java.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <array>
#include <Windows.h>

class ItemUtils {
public:
    static void Clear(JNIEnv* env) {
        if (env && env->ExceptionCheck()) env->ExceptionClear();
    }

    static std::string JavaToString(JNIEnv* env, jobject obj) {
        if (!env || !obj) return "";
        jclass cls = env->GetObjectClass(obj);
        jmethodID toString = MappingResolver::Method(env, cls, { "toString" }, "()Ljava/lang/String;");
        jstring raw = toString ? (jstring)env->CallObjectMethod(obj, toString) : nullptr;
        Clear(env);
        std::string out;
        if (raw) {
            const char* chars = env->GetStringUTFChars(raw, nullptr);
            out = chars ? chars : "";
            if (chars) env->ReleaseStringUTFChars(raw, chars);
            env->DeleteLocalRef(raw);
        }
        if (cls) env->DeleteLocalRef(cls);
        return out;
    }

    static std::string StackDisplayName(JNIEnv* env, jobject stack) {
        if (!env || !stack) return "";
        jclass cls = env->GetObjectClass(stack);
        const char* names[] = { "func_82833_r", "getDisplayName", "q" };
        jmethodID method = nullptr;
        for (const char* name : names) {
            method = MappingResolver::Method(env, cls, { name }, "()Ljava/lang/String;");
            if (method) break;
        }

        std::string out;
        jstring raw = method ? (jstring)env->CallObjectMethod(stack, method) : nullptr;
        Clear(env);
        if (raw) {
            const char* chars = env->GetStringUTFChars(raw, nullptr);
            out = chars ? chars : "";
            if (chars) env->ReleaseStringUTFChars(raw, chars);
            env->DeleteLocalRef(raw);
        }
        if (cls) env->DeleteLocalRef(cls);
        if (out.empty())
            out = JavaToString(env, stack);
        return out;
    }

    static jobject GetInventory(JNIEnv* env, jobject player) {
        if (!env || !player) return nullptr;
        const char* names[] = { "field_71071_by", "inventory", "bi", "bm" };
        for (const char* name : names) {
            jobject inv = MappingResolver::GetObjectFieldAny(env, player, { name }, McClassId::InventoryPlayer);
            if (inv)
                return inv;
        }
        jobject inv = MappingResolver::FindAssignableField(env, player, McClassId::InventoryPlayer);
        if (inv)
            return inv;
        return nullptr;
    }

    static int GetCurrentSlot() {
        JNIEnv* env = Java::GetEnv();
        jobject player = Minecraft::GetThePlayer();
        jobject inv = GetInventory(env, player);
        if (!env || !inv) {
            if (player && env) env->DeleteLocalRef(player);
            return 0;
        }
        jclass cls = env->GetObjectClass(inv);
        int slot = 0;
        const char* names[] = { "field_70461_c", "currentItem", "c" };
        for (const char* name : names) {
            jfieldID field = MappingResolver::Field(env, cls, { name }, "I");
            if (!field) {
                Clear(env);
                continue;
            }
            slot = env->GetIntField(inv, field);
            Clear(env);
            break;
        }
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(inv);
        env->DeleteLocalRef(player);
        if (slot < 0 || slot > 8) slot = 0;
        return slot;
    }

    static bool SetCurrentSlot(int slot) {
        if (slot < 0 || slot > 8) return false;
        JNIEnv* env = Java::GetEnv();
        jobject player = Minecraft::GetThePlayer();
        jobject inv = GetInventory(env, player);
        if (!env || !inv) {
            if (player && env) env->DeleteLocalRef(player);
            return false;
        }
        jclass cls = env->GetObjectClass(inv);
        bool ok = false;
        const char* names[] = { "field_70461_c", "currentItem", "c" };
        for (const char* name : names) {
            jfieldID field = MappingResolver::Field(env, cls, { name }, "I");
            if (!field) {
                Clear(env);
                continue;
            }
            env->SetIntField(inv, field, slot);
            ok = !env->ExceptionCheck();
            Clear(env);
            break;
        }
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(inv);
        env->DeleteLocalRef(player);
        return ok;
    }

    static jobject GetHotbarStack(JNIEnv* env, jobject inv, int slot) {
        if (!env || !inv || slot < 0 || slot > 8) return nullptr;
        jclass cls = env->GetObjectClass(inv);
        const char* names[] = { "field_70462_a", "mainInventory", "a" };
        for (const char* name : names) {
            jfieldID field = MappingResolver::Field(env, cls, { name }, "[Lzx;");
            if (!field) field = MappingResolver::Field(env, cls, { name }, "[Lnet/minecraft/item/ItemStack;");
            if (!field) {
                Clear(env);
                continue;
            }
            jobjectArray arr = (jobjectArray)env->GetObjectField(inv, field);
            Clear(env);
            if (!arr) continue;
            jobject stack = env->GetObjectArrayElement(arr, slot);
            env->DeleteLocalRef(arr);
            env->DeleteLocalRef(cls);
            return stack;
        }
        env->DeleteLocalRef(cls);
        return nullptr;
    }

    static std::string GetHotbarItemName(int slot) {
        JNIEnv* env = Java::GetEnv();
        jobject player = Minecraft::GetThePlayer();
        jobject inv = GetInventory(env, player);
        jobject stack = GetHotbarStack(env, inv, slot);
        std::string out = StackDisplayName(env, stack);
        if (stack) env->DeleteLocalRef(stack);
        if (inv) env->DeleteLocalRef(inv);
        if (player) env->DeleteLocalRef(player);
        return out;
    }

    static int FindHotbarItem(const char* a, const char* b = nullptr, const char* c = nullptr) {
        for (int i = 0; i < 9; ++i) {
            std::string name = GetHotbarItemName(i);
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
            if ((a && name.find(a) != std::string::npos) ||
                (b && name.find(b) != std::string::npos) ||
                (c && name.find(c) != std::string::npos))
                return i;
        }
        return -1;
    }
};

struct HotbarSlotInfo {
    std::string displayName;
    std::string lowerName;
    bool sword = false;
    bool axe = false;
    bool pickaxe = false;
    bool shovel = false;
    bool bow = false;
    bool pearl = false;
    bool snowball = false;
    bool egg = false;
    bool potion = false;
    bool expBottle = false;
};

class HotbarCache {
public:
    static void Refresh(bool force = false) {
        DWORD now = GetTickCount();
        int slot = ItemUtils::GetCurrentSlot();
        if (!force && s_valid && slot == s_currentSlot && now - s_lastRefresh < 250)
            return;

        s_currentSlot = slot;
        s_lastRefresh = now;
        s_valid = true;
        for (int i = 0; i < 9; ++i) {
            HotbarSlotInfo info{};
            info.displayName = ItemUtils::GetHotbarItemName(i);
            info.lowerName = info.displayName;
            std::transform(info.lowerName.begin(), info.lowerName.end(), info.lowerName.begin(),
                [](unsigned char c) { return (char)std::tolower(c); });
            info.pickaxe = info.lowerName.find("pickaxe") != std::string::npos;
            info.axe = !info.pickaxe && info.lowerName.find("axe") != std::string::npos;
            info.shovel = info.lowerName.find("shovel") != std::string::npos || info.lowerName.find("spade") != std::string::npos;
            info.sword = info.lowerName.find("sword") != std::string::npos;
            info.bow = info.lowerName.find("bow") != std::string::npos;
            info.pearl = info.lowerName.find("ender pearl") != std::string::npos || info.lowerName.find("pearl") != std::string::npos;
            info.snowball = info.lowerName.find("snowball") != std::string::npos;
            info.egg = info.lowerName == "egg" || info.lowerName.find(" egg") != std::string::npos;
            info.potion = info.lowerName.find("potion") != std::string::npos;
            info.expBottle = info.lowerName.find("experience bottle") != std::string::npos ||
                info.lowerName.find("exp bottle") != std::string::npos ||
                info.lowerName.find("bottle o") != std::string::npos;
            s_slots[(size_t)i] = info;
        }
    }

    static int CurrentSlot() {
        Refresh(false);
        return s_currentSlot;
    }

    static const HotbarSlotInfo& Slot(int slot) {
        Refresh(false);
        if (slot < 0 || slot > 8)
            slot = 0;
        return s_slots[(size_t)slot];
    }

    static std::string ItemName(int slot) {
        return Slot(slot).displayName;
    }

private:
    inline static std::array<HotbarSlotInfo, 9> s_slots{};
    inline static DWORD s_lastRefresh = 0;
    inline static int s_currentSlot = 0;
    inline static bool s_valid = false;
};
