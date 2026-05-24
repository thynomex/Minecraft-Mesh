#include "Entity.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include <cctype>
#include <cmath>
#include <string>

// MCP 1.8.9 SRG mappings for net.minecraft.entity.Entity (obfuscated class: pk)
// FD: pk/s -> field_70165_t (posX) D
// FD: pk/t -> field_70163_u (posY) D
// FD: pk/u -> field_70161_v (posZ) D
// FD: pk/P -> field_70142_S (prevPosX) D
// FD: pk/Q -> field_70137_T (prevPosY) D
// FD: pk/R -> field_70136_U (prevPosZ) D
// FD: pk/y -> field_70177_z (rotationYaw) F
// FD: pk/z -> field_70125_A (rotationPitch) F
// FD: pk/C -> field_70122_E (onGround) Z
// FD: pk/I -> field_70128_L (isDead) Z
// FD: pk/J -> field_70130_N (width) F
// FD: pk/K -> field_70131_O (height) F

static jclass GetEntityClass(JNIEnv* env) {
    // Use the cached Entity class from StrayCache
    return StrayCache::entityClass;
}

static jfieldID FindField(JNIEnv* env, jclass clazz, const char* const* names, int count, const char* sig) {
    if (!env || !clazz)
        return nullptr;

    for (int i = 0; i < count; i++) {
        jfieldID field = env->GetFieldID(clazz, names[i], sig);
        if (field) return field;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    return nullptr;
}

static jfieldID FindField(JNIEnv* env, const char* const* names, int count, const char* sig) {
    return FindField(env, GetEntityClass(env), names, count, sig);
}

static jfieldID FindRuntimeField(JNIEnv* env, jobject entity, const char* const* names, int count, const char* sig) {
    if (!env || !entity)
        return nullptr;

    jclass runtimeClass = env->GetObjectClass(entity);
    jfieldID field = FindField(env, runtimeClass, names, count, sig);
    if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    if (field)
        return field;

    return FindField(env, names, count, sig);
}

double Entity::GetPosX(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "s", "field_70165_t", "posX" };
        field = FindRuntimeField(env, entity, names, 3, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetPosY(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "t", "field_70163_u", "posY" };
        field = FindRuntimeField(env, entity, names, 3, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetPosZ(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "u", "field_70161_v", "posZ" };
        field = FindRuntimeField(env, entity, names, 3, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetLastTickPosX(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "P", "field_70142_S", "lastTickPosX", "prevPosX" };
        field = FindRuntimeField(env, entity, names, 4, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetLastTickPosY(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "Q", "field_70137_T", "lastTickPosY", "prevPosY" };
        field = FindRuntimeField(env, entity, names, 4, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetLastTickPosZ(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "R", "field_70136_U", "lastTickPosZ", "prevPosZ" };
        field = FindRuntimeField(env, entity, names, 4, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetMotionX(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "v", "field_70159_w", "motionX" };
        field = FindRuntimeField(env, entity, names, 3, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetMotionY(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "w", "field_70181_x", "motionY" };
        field = FindRuntimeField(env, entity, names, 3, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

double Entity::GetMotionZ(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "x", "field_70179_y", "motionZ" };
        field = FindRuntimeField(env, entity, names, 3, "D");
        if (!field) { env->ExceptionClear(); return 0.0; }
    }
    return env->GetDoubleField(entity, field);
}

int Entity::GetTicksExisted(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "W", "field_70173_aa", "ticksExisted" };
        field = FindRuntimeField(env, entity, names, 3, "I");
        if (!field) { env->ExceptionClear(); return 0; }
    }
    return env->GetIntField(entity, field);
}

int Entity::GetEntityId(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0;
    static jmethodID method = nullptr;
    if (!method) {
        jclass runtimeClass = env->GetObjectClass(entity);
        const char* names[] = { "func_145782_y", "getEntityId", "F" };
        for (const char* name : names) {
            method = runtimeClass ? env->GetMethodID(runtimeClass, name, "()I") : nullptr;
            if (!method && StrayCache::entityClass)
                method = env->GetMethodID(StrayCache::entityClass, name, "()I");
            if (method) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    }
    if (method) {
        jint id = env->CallIntMethod(entity, method);
        if (!env->ExceptionCheck())
            return (int)id;
        env->ExceptionClear();
    }

    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "field_145783_c", "entityId", "c" };
        field = FindRuntimeField(env, entity, names, 3, "I");
        if (!field) {
            env->ExceptionClear();
            return 0;
        }
    }
    return env->GetIntField(entity, field);
}

std::string Entity::GetUniqueId(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return "";
    jclass runtimeClass = env->GetObjectClass(entity);
    const char* names[] = { "func_110124_au", "getUniqueID", "aG" };
    jobject uuid = nullptr;
    for (const char* name : names) {
        jmethodID method = runtimeClass ? env->GetMethodID(runtimeClass, name, "()Ljava/util/UUID;") : nullptr;
        if (!method && StrayCache::entityClass)
            method = env->GetMethodID(StrayCache::entityClass, name, "()Ljava/util/UUID;");
        if (!method) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            continue;
        }
        uuid = env->CallObjectMethod(entity, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            uuid = nullptr;
        }
        if (uuid) break;
    }
    if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    if (!uuid) return "";
    std::string out;
    jclass uuidClass = env->GetObjectClass(uuid);
    jmethodID toString = uuidClass ? env->GetMethodID(uuidClass, "toString", "()Ljava/lang/String;") : nullptr;
    jstring raw = toString ? (jstring)env->CallObjectMethod(uuid, toString) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        raw = nullptr;
    }
    if (raw) {
        const char* chars = env->GetStringUTFChars(raw, nullptr);
        out = chars ? chars : "";
        if (chars) env->ReleaseStringUTFChars(raw, chars);
    }
    if (raw) env->DeleteLocalRef(raw);
    if (uuidClass) env->DeleteLocalRef(uuidClass);
    env->DeleteLocalRef(uuid);
    return out;
}

float Entity::GetRotationYaw(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "y", "field_70177_z", "rotationYaw" };
        field = FindRuntimeField(env, entity, names, 3, "F");
        if (!field) { env->ExceptionClear(); return 0.0f; }
    }
    return env->GetFloatField(entity, field);
}

float Entity::GetRotationPitch(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.0f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "z", "field_70125_A", "rotationPitch" };
        field = FindRuntimeField(env, entity, names, 3, "F");
        if (!field) { env->ExceptionClear(); return 0.0f; }
    }
    return env->GetFloatField(entity, field);
}

void Entity::SetRotationYaw(jobject entity, float yaw) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "y", "field_70177_z", "rotationYaw" };
        field = FindRuntimeField(env, entity, names, 3, "F");
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetFloatField(entity, field, yaw);
}

void Entity::SetRotationPitch(jobject entity, float pitch) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "z", "field_70125_A", "rotationPitch" };
        field = FindRuntimeField(env, entity, names, 3, "F");
        if (!field) { env->ExceptionClear(); return; }
    }
    env->SetFloatField(entity, field, pitch);
}

bool Entity::IsOnGround(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return false;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "C", "field_70122_E", "onGround" };
        field = FindRuntimeField(env, entity, names, 3, "Z");
        if (!field) { env->ExceptionClear(); return false; }
    }
    return env->GetBooleanField(entity, field);
}

bool Entity::IsDead(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return true;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "I", "field_70128_L", "isDead" };
        field = FindRuntimeField(env, entity, names, 3, "Z");
        if (!field) { env->ExceptionClear(); return true; }
    }
    return env->GetBooleanField(entity, field);
}

bool Entity::IsInvisible(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return false;
    static jmethodID method = nullptr;
    if (!method)
        method = env->GetMethodID(StrayCache::entityClass, "isInvisible", "()Z");
    if (method) return env->CallBooleanMethod(entity, method);
    env->ExceptionClear();
    static jmethodID obfMethod = nullptr;
    if (!obfMethod)
        obfMethod = env->GetMethodID(StrayCache::entityClass, "func_82150_aj", "()Z");
    if (obfMethod) return env->CallBooleanMethod(entity, obfMethod);
    env->ExceptionClear();
    return false;
}

bool Entity::IsSneaking(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return false;
    static jmethodID method = nullptr;
    if (!method)
        method = env->GetMethodID(StrayCache::entityClass, "isSneaking", "()Z");
    if (method) return env->CallBooleanMethod(entity, method);
    env->ExceptionClear();
    static jmethodID obfMethod = nullptr;
    if (!obfMethod)
        obfMethod = env->GetMethodID(StrayCache::entityClass, "func_70093_af", "()Z");
    if (obfMethod) return env->CallBooleanMethod(entity, obfMethod);
    env->ExceptionClear();
    return false;
}

float Entity::GetHeight(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 1.8f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "K", "field_70131_O", "height" };
        field = FindRuntimeField(env, entity, names, 3, "F");
        if (!field) { env->ExceptionClear(); return 1.8f; }
    }
    return env->GetFloatField(entity, field);
}

float Entity::GetWidth(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 0.6f;
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "J", "field_70130_N", "width" };
        field = FindRuntimeField(env, entity, names, 3, "F");
        if (!field) { env->ExceptionClear(); return 0.6f; }
    }
    return env->GetFloatField(entity, field);
}

float Entity::GetEyeHeight(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return 1.62f;
    static jmethodID method = nullptr;
    if (!method)
        method = env->GetMethodID(StrayCache::entityClass, "getEyeHeight", "()F");
    if (method) return env->CallFloatMethod(entity, method);
    env->ExceptionClear();
    static jmethodID srgMethod = nullptr;
    if (!srgMethod)
        srgMethod = env->GetMethodID(StrayCache::entityClass, "func_70047_e", "()F");
    if (srgMethod) return env->CallFloatMethod(entity, srgMethod);
    env->ExceptionClear();
    return 1.62f;
}

static std::string JStringToStd(JNIEnv* env, jstring value) {
    if (!env || !value) return "";
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string result = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return result;
}

static std::string StripFormatting(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = (unsigned char)text[i];
        if ((c == 0xC2 && i + 2 < text.size() && (unsigned char)text[i + 1] == 0xA7) ||
            (text[i] == '&' && i + 1 < text.size())) {
            if (c == 0xC2) i += 2;
            else i += 1;
            continue;
        }
        if ((unsigned char)text[i] == 0xA7 && i + 1 < text.size()) {
            ++i;
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

std::string Entity::GetName(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return "";

    static jmethodID cachedMethod = nullptr;
    if (!cachedMethod && StrayCache::entityClass) {
        const char* cachedNames[] = { "getName", "func_70005_c_", "e_" };
        for (const char* name : cachedNames) {
            cachedMethod = env->GetMethodID(StrayCache::entityClass, name, "()Ljava/lang/String;");
            if (cachedMethod) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    if (cachedMethod) {
        jstring raw = (jstring)env->CallObjectMethod(entity, cachedMethod);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            raw = nullptr;
        }
        std::string result = StripFormatting(JStringToStd(env, raw));
        if (raw) env->DeleteLocalRef(raw);
        return result;
    }

    jclass runtimeClass = env->GetObjectClass(entity);
    const char* names[] = { "getName", "func_70005_c_", "e_" };
    for (const char* name : names) {
        jmethodID method = env->GetMethodID(runtimeClass, name, "()Ljava/lang/String;");
        if (!method && StrayCache::entityClass)
            method = env->GetMethodID(StrayCache::entityClass, name, "()Ljava/lang/String;");
        if (!method) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            continue;
        }
        jstring raw = (jstring)env->CallObjectMethod(entity, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            raw = nullptr;
        }
        std::string result = StripFormatting(JStringToStd(env, raw));
        if (raw) env->DeleteLocalRef(raw);
        env->DeleteLocalRef(runtimeClass);
        return result;
    }

    if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    return "";
}

std::string Entity::GetDisplayNameText(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return GetName(entity);

    static jmethodID displayMethod = nullptr;
    if (!displayMethod) {
        jclass runtimeClass = env->GetObjectClass(entity);
        const char* names[] = { "func_145748_c_", "getDisplayName" };
        const char* sigs[] = { "()Leu;", "()Lnet/minecraft/util/IChatComponent;" };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                displayMethod = runtimeClass ? env->GetMethodID(runtimeClass, name, sig) : nullptr;
                if (displayMethod) break;
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
            if (displayMethod) break;
        }
        if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    }
    if (displayMethod) {
        jobject component = env->CallObjectMethod(entity, displayMethod);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            component = nullptr;
        }
        if (component) {
            jclass compClass = env->GetObjectClass(component);
            static jmethodID formattedText = nullptr;
            static jmethodID unformattedText = nullptr;
            if (!formattedText && compClass) {
                const char* textMethods[] = { "getFormattedText", "func_150254_d" };
                for (const char* name : textMethods) {
                    formattedText = env->GetMethodID(compClass, name, "()Ljava/lang/String;");
                    if (formattedText) break;
                    if (env->ExceptionCheck()) env->ExceptionClear();
                }
            }
            if (!unformattedText && compClass) {
                const char* textMethods[] = { "getUnformattedText", "func_150260_c" };
                for (const char* name : textMethods) {
                    unformattedText = env->GetMethodID(compClass, name, "()Ljava/lang/String;");
                    if (unformattedText) break;
                    if (env->ExceptionCheck()) env->ExceptionClear();
                }
            }
            jstring raw = formattedText ? (jstring)env->CallObjectMethod(component, formattedText) : nullptr;
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                raw = nullptr;
            }
            if (!raw && unformattedText)
                raw = (jstring)env->CallObjectMethod(component, unformattedText);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                raw = nullptr;
            }
            std::string result = JStringToStd(env, raw);
            if (raw) env->DeleteLocalRef(raw);
            if (compClass) env->DeleteLocalRef(compClass);
            env->DeleteLocalRef(component);
            if (!result.empty())
                return result;
        }
    }

    jclass runtimeClass = env->GetObjectClass(entity);
    const char* names[] = { "func_145748_c_", "getDisplayName" };
    jobject component = nullptr;
    for (const char* name : names) {
        jmethodID method = env->GetMethodID(runtimeClass, name, "()Leu;");
        if (!method) method = env->GetMethodID(runtimeClass, name, "()Lnet/minecraft/util/IChatComponent;");
        if (!method && env->ExceptionCheck()) env->ExceptionClear();
        if (!method) continue;
        component = env->CallObjectMethod(entity, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            component = nullptr;
        }
        if (component) break;
    }
    if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    if (!component) return GetName(entity);

    jclass compClass = env->GetObjectClass(component);
    const char* textMethods[] = { "getFormattedText", "func_150254_d", "getUnformattedText", "func_150260_c" };
    std::string result;
    for (const char* name : textMethods) {
        jmethodID method = env->GetMethodID(compClass, name, "()Ljava/lang/String;");
        if (!method) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            continue;
        }
        jstring raw = (jstring)env->CallObjectMethod(component, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            raw = nullptr;
        }
        result = JStringToStd(env, raw);
        if (raw) env->DeleteLocalRef(raw);
        if (!result.empty()) break;
    }

    if (compClass) env->DeleteLocalRef(compClass);
    env->DeleteLocalRef(component);
    return result.empty() ? GetName(entity) : result;
}

std::string Entity::GetTeamName(jobject entity) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity) return "";

    static jmethodID getTeamMethod = nullptr;
    if (!getTeamMethod) {
        jclass runtimeClass = env->GetObjectClass(entity);
        const char* names[] = { "func_96124_cp", "getTeam" };
        const char* sigs[] = { "()Lauk;", "()Lnet/minecraft/scoreboard/Team;" };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                getTeamMethod = runtimeClass ? env->GetMethodID(runtimeClass, name, sig) : nullptr;
                if (getTeamMethod) break;
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
            if (getTeamMethod) break;
        }
        if (runtimeClass) env->DeleteLocalRef(runtimeClass);
    }
    jobject team = getTeamMethod ? env->CallObjectMethod(entity, getTeamMethod) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        team = nullptr;
    }
    if (!team) return "";

    jclass teamClass = env->GetObjectClass(team);
    static jmethodID teamNameMethod = nullptr;
    if (!teamNameMethod && teamClass) {
        const char* teamNames[] = { "func_96661_b", "getRegisteredName", "getName" };
        for (const char* name : teamNames) {
            teamNameMethod = env->GetMethodID(teamClass, name, "()Ljava/lang/String;");
            if (teamNameMethod) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    std::string result;
    if (teamNameMethod) {
        jstring raw = (jstring)env->CallObjectMethod(team, teamNameMethod);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            raw = nullptr;
        }
        result = JStringToStd(env, raw);
        if (raw) env->DeleteLocalRef(raw);
    }

    if (teamClass) env->DeleteLocalRef(teamClass);
    env->DeleteLocalRef(team);
    return result;
}

char Entity::GetNameColorCode(jobject entity) {
    std::string display = GetDisplayNameText(entity);
    for (size_t i = 0; i + 1 < display.size(); ++i) {
        if ((unsigned char)display[i] == 0xC2 && i + 2 < display.size() && (unsigned char)display[i + 1] == 0xA7)
            return (char)std::tolower((unsigned char)display[i + 2]);
        if ((display[i] == '&' || (unsigned char)display[i] == 0xA7) && i + 1 < display.size())
            return (char)std::tolower((unsigned char)display[i + 1]);
    }
    return 0;
}

bool Entity::IsInstanceOf(jobject entity, jclass clazz) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !entity || !clazz) return false;
    return env->IsInstanceOf(entity, clazz);
}

double Entity::GetDistanceTo(jobject entity, double x, double y, double z) {
    double dx = GetPosX(entity) - x;
    double dy = GetPosY(entity) - y;
    double dz = GetPosZ(entity) - z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
