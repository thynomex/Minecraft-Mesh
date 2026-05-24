#include "GameSettings.h"
#include "../../../../../java/java.h"
#include "../../../../strayCache.h"
#include "../../../../mapping_resolver.h"
#include "../../../../../utilities/logger.h"
#include <cstddef>
#include <string>

namespace {
struct KeyBindingRuntime {
    jclass keyBindingClass = nullptr;
    jmethodID getKeyCode = nullptr;
    jmethodID getDescription = nullptr;
    jmethodID isKeyDown = nullptr;
    jmethodID setKeyBindState = nullptr;
    jfieldID pressedField = nullptr;
    bool attempted = false;
};

KeyBindingRuntime g_keys;

template <typename T, size_t N>
constexpr int CountOf(T const (&)[N]) {
    return (int)N;
}

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck()) env->ExceptionClear();
}

std::string JStringToString(JNIEnv* env, jstring value) {
    if (!env || !value) return "";
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string result = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return result;
}

bool EnsureKeyBindingRuntime(JNIEnv* env, jobject sampleBinding = nullptr) {
    if (!env) return false;
    if (g_keys.keyBindingClass)
        return true;
    if (g_keys.attempted && !sampleBinding)
        return false;

    g_keys.attempted = true;

    jclass local = nullptr;
    bool deleteLocal = false;
    if (sampleBinding) {
        local = env->GetObjectClass(sampleBinding);
        deleteLocal = local != nullptr;
    }
    if (!local) {
        local = MappingResolver::ResolveClass(env, McClassId::KeyBinding);
        deleteLocal = false;
    }
    if (!local) {
        Logger::Error("GameSettings: failed to resolve KeyBinding class");
        return false;
    }

    g_keys.keyBindingClass = (jclass)env->NewGlobalRef(local);
    if (deleteLocal) env->DeleteLocalRef(local);

    const char* keyCodeMethods[] = { "h", "func_151463_i", "func_151469_h", "getKeyCode" };
    for (const char* name : keyCodeMethods) {
        g_keys.getKeyCode = MappingResolver::Method(env, g_keys.keyBindingClass, { name }, "()I");
        if (g_keys.getKeyCode) break;
    }

    const char* descMethods[] = { "e", "func_151464_g", "getKeyDescription" };
    for (const char* name : descMethods) {
        g_keys.getDescription = MappingResolver::Method(env, g_keys.keyBindingClass, { name }, "()Ljava/lang/String;");
        if (g_keys.getDescription) break;
    }

    const char* downMethods[] = { "f", "func_151470_d", "isKeyDown" };
    for (const char* name : downMethods) {
        g_keys.isKeyDown = MappingResolver::Method(env, g_keys.keyBindingClass, { name }, "()Z");
        if (g_keys.isKeyDown) break;
    }

    const char* setMethods[] = { "a", "func_74510_a", "setKeyBindState" };
    for (const char* name : setMethods) {
        g_keys.setKeyBindState = MappingResolver::StaticMethod(env, g_keys.keyBindingClass, { name }, "(IZ)V");
        if (g_keys.setKeyBindState) break;
    }

    const char* pressedFields[] = { "h", "field_74513_e", "pressed" };
    for (const char* name : pressedFields) {
        g_keys.pressedField = MappingResolver::Field(env, g_keys.keyBindingClass, { name }, "Z");
        if (g_keys.pressedField) break;
    }

    if (!g_keys.getKeyCode && !g_keys.pressedField) {
        Logger::Error("GameSettings: KeyBinding methods/fields unresolved");
        return false;
    }

    Logger::Info("GameSettings: KeyBinding runtime resolved");
    return true;
}

jobject GetNamedBinding(JNIEnv* env, jobject settings, const char* const* names, int count) {
    if (!env || !settings)
        return nullptr;

    jclass settingsClass = MappingResolver::ResolveClass(env, McClassId::GameSettings);
    if (!settingsClass) settingsClass = StrayCache::gameSettingsClass;
    if (!settingsClass) return nullptr;

    for (int i = 0; i < count; ++i) {
        jobject binding = MappingResolver::GetObjectFieldAny(env, settings, { names[i] }, McClassId::KeyBinding);
        if (binding)
            return binding;

        jfieldID field = MappingResolver::Field(env, settingsClass, { names[i] }, "Ljava/lang/Object;");
        if (!field)
            continue;
        binding = env->GetObjectField(settings, field);
        if (binding && !env->ExceptionCheck())
            return binding;
        ClearJni(env);
        if (binding) env->DeleteLocalRef(binding);
    }

    return nullptr;
}

std::string GetBindingDescription(JNIEnv* env, jobject binding) {
    if (!EnsureKeyBindingRuntime(env, binding) || !g_keys.getDescription)
        return "";
    jstring raw = (jstring)env->CallObjectMethod(binding, g_keys.getDescription);
    if (!raw || env->ExceptionCheck()) {
        ClearJni(env);
        return "";
    }
    std::string result = JStringToString(env, raw);
    env->DeleteLocalRef(raw);
    return result;
}

jobject FindBindingByDescription(JNIEnv* env, jobject settings, const char* needle) {
    if (!env || !settings || !needle)
        return nullptr;
    jclass settingsClass = MappingResolver::ResolveClass(env, McClassId::GameSettings);
    if (!settingsClass) settingsClass = StrayCache::gameSettingsClass;
    if (!settingsClass)
        return nullptr;

    jclass classClass = env->FindClass("java/lang/Class");
    jclass fieldClass = env->FindClass("java/lang/reflect/Field");
    if (!classClass || !fieldClass) {
        ClearJni(env);
        if (classClass) env->DeleteLocalRef(classClass);
        if (fieldClass) env->DeleteLocalRef(fieldClass);
        return nullptr;
    }

    jmethodID getDeclaredFields = env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
    jmethodID setAccessible = env->GetMethodID(fieldClass, "setAccessible", "(Z)V");
    jmethodID getField = env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
    jobjectArray fields = (jobjectArray)env->CallObjectMethod(settingsClass, getDeclaredFields);
    if (!fields || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(fieldClass);
        env->DeleteLocalRef(classClass);
        return nullptr;
    }

    jobject result = nullptr;
    jsize fieldCount = env->GetArrayLength(fields);
    for (jsize i = 0; i < fieldCount && !result; ++i) {
        jobject field = env->GetObjectArrayElement(fields, i);
        if (!field) continue;

        env->CallVoidMethod(field, setAccessible, JNI_TRUE);
        jobject value = env->CallObjectMethod(field, getField, settings);
        if (value && !env->ExceptionCheck() && EnsureKeyBindingRuntime(env, value) &&
            env->IsInstanceOf(value, g_keys.keyBindingClass)) {
            std::string desc = GetBindingDescription(env, value);
            if (desc == needle) {
                result = value;
                value = nullptr;
            }
        }
        ClearJni(env);
        if (value) env->DeleteLocalRef(value);
        env->DeleteLocalRef(field);
    }

    env->DeleteLocalRef(fields);
    env->DeleteLocalRef(fieldClass);
    env->DeleteLocalRef(classClass);
    return result;
}

jobject GetSneakBinding(JNIEnv* env, jobject settings) {
    const char* names[] = {
        "field_74311_E",
        "keyBindSneak",
        "C",
        "V"
    };
    jobject binding = GetNamedBinding(env, settings, names, CountOf(names));
    if (binding) return binding;
    return FindBindingByDescription(env, settings, "key.sneak");
}
}

bool GameSettings::IsKeyDown(jobject settings, int keyCode) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !settings || keyCode == 0)
        return false;

    if (!EnsureKeyBindingRuntime(env))
        return false;

    jobject binding = FindBindingByDescription(env, settings, "key.sneak");
    if (!binding)
        return false;

    bool down = false;
    if (g_keys.getKeyCode && env->CallIntMethod(binding, g_keys.getKeyCode) == keyCode) {
        if (g_keys.isKeyDown)
            down = env->CallBooleanMethod(binding, g_keys.isKeyDown) == JNI_TRUE;
        else if (g_keys.pressedField)
            down = env->GetBooleanField(binding, g_keys.pressedField) == JNI_TRUE;
    }
    ClearJni(env);
    env->DeleteLocalRef(binding);
    return down;
}

bool GameSettings::SetKeyBindState(jobject settings, int keyCode, bool pressed) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !settings || keyCode == 0)
        return false;
    if (!EnsureKeyBindingRuntime(env))
        return false;

    if (g_keys.setKeyBindState) {
        env->CallStaticVoidMethod(g_keys.keyBindingClass, g_keys.setKeyBindState, keyCode, pressed ? JNI_TRUE : JNI_FALSE);
        if (!env->ExceptionCheck())
            return true;
        ClearJni(env);
    }
    return false;
}

bool GameSettings::SetSneakKeyState(jobject settings, bool pressed) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !settings)
        return false;

    jobject binding = GetSneakBinding(env, settings);
    if (!binding)
        return false;

    bool ok = false;
    if (EnsureKeyBindingRuntime(env, binding)) {
        int keyCode = g_keys.getKeyCode ? env->CallIntMethod(binding, g_keys.getKeyCode) : 0;
        ClearJni(env);
        if (keyCode != 0 && g_keys.setKeyBindState) {
            env->CallStaticVoidMethod(g_keys.keyBindingClass, g_keys.setKeyBindState, keyCode, pressed ? JNI_TRUE : JNI_FALSE);
            ok = !env->ExceptionCheck();
            ClearJni(env);
        }
        if (g_keys.pressedField) {
            env->SetBooleanField(binding, g_keys.pressedField, pressed ? JNI_TRUE : JNI_FALSE);
            ok = ok || !env->ExceptionCheck();
            ClearJni(env);
        }
    }

    env->DeleteLocalRef(binding);
    return ok;
}

bool GameSettings::IsSneakKeyDown(jobject settings) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !settings)
        return false;

    jobject binding = GetSneakBinding(env, settings);
    if (!binding)
        return false;

    bool down = false;
    if (EnsureKeyBindingRuntime(env, binding)) {
        if (g_keys.isKeyDown)
            down = env->CallBooleanMethod(binding, g_keys.isKeyDown) == JNI_TRUE;
        else if (g_keys.pressedField)
            down = env->GetBooleanField(binding, g_keys.pressedField) == JNI_TRUE;
        ClearJni(env);
    }

    env->DeleteLocalRef(binding);
    return down;
}
