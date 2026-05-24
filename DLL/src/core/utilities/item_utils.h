#pragma once
#include "../java/java.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include <algorithm>
#include <cctype>
#include <string>

class ItemUtils {
public:
    static void Clear(JNIEnv* env) {
        if (env && env->ExceptionCheck()) env->ExceptionClear();
    }

    static std::string JavaToString(JNIEnv* env, jobject obj) {
        if (!env || !obj) return "";
        jclass cls = env->GetObjectClass(obj);
        jmethodID toString = cls ? env->GetMethodID(cls, "toString", "()Ljava/lang/String;") : nullptr;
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
            method = cls ? env->GetMethodID(cls, name, "()Ljava/lang/String;") : nullptr;
            if (method) break;
            Clear(env);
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
        jclass cls = env->GetObjectClass(player);
        const char* names[] = { "field_71071_by", "inventory", "bi", "bm" };
        const char* sigs[] = { "Lwm;", "Lnet/minecraft/entity/player/InventoryPlayer;", "Ljava/lang/Object;" };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                jfieldID field = env->GetFieldID(cls, name, sig);
                if (!field) {
                    Clear(env);
                    continue;
                }
                jobject inv = env->GetObjectField(player, field);
                Clear(env);
                env->DeleteLocalRef(cls);
                return inv;
            }
        }
        env->DeleteLocalRef(cls);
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
            jfieldID field = env->GetFieldID(cls, name, "I");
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
            jfieldID field = env->GetFieldID(cls, name, "I");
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
            jfieldID field = env->GetFieldID(cls, name, "[Lzx;");
            if (!field) field = env->GetFieldID(cls, name, "[Lnet/minecraft/item/ItemStack;");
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
