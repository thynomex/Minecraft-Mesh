#include "nametags.h"
#include "../../../../java/java.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../utilities/math/math.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

static jmethodID FindNameMethod(JNIEnv* env, jclass runtimeClass, jclass fallbackClass) {
    const char* names[] = { "getName", "func_70005_c_" };
    for (const char* name : names) {
        jmethodID method = env->GetMethodID(runtimeClass, name, "()Ljava/lang/String;");
        if (method) return method;
        if (env->ExceptionCheck()) env->ExceptionClear();

        if (fallbackClass) {
            method = env->GetMethodID(fallbackClass, name, "()Ljava/lang/String;");
            if (method) return method;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    return nullptr;
}

static std::string StripMinecraftFormatting(const char* text) {
    std::string out;
    if (!text) return out;

    for (const char* p = text; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == 0xC2 && (unsigned char)*(p + 1) == 0xA7) {
            p += (*(p + 2) ? 2 : 1);
            continue;
        }

        if ((*p == '&' || (unsigned char)*p == 0xA7) && *(p + 1)) {
            char code = *(p + 1);
            bool isCode = (code >= '0' && code <= '9') ||
                          (code >= 'a' && code <= 'f') ||
                          (code >= 'A' && code <= 'F') ||
                          code == 'k' || code == 'K' || code == 'l' || code == 'L' ||
                          code == 'm' || code == 'M' || code == 'n' || code == 'N' ||
                          code == 'o' || code == 'O' || code == 'r' || code == 'R';
            if (isCode) {
                ++p;
                continue;
            }
        }

        out.push_back(*p);
    }

    return out;
}

static float ClampFloat(float value, float minValue, float maxValue) {
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

static ImU32 HealthTextColor(float health, float maxHealth) {
    if (maxHealth <= 0.0f) maxHealth = 20.0f;
    float ratio = ClampFloat(health / maxHealth, 0.0f, 1.0f);
    if (ratio > 0.55f) return IM_COL32(235, 255, 244, 245);
    if (ratio > 0.25f) return IM_COL32(255, 215, 95, 245);
    return IM_COL32(255, 90, 95, 245);
}

void Nametags::OnRender() {
    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::entityPlayerClass)
        return;

    jobject world = Minecraft::GetTheWorld();
    jobject localPlayer = Minecraft::GetThePlayer();
    if (!world || !localPlayer) {
        if (world) env->DeleteLocalRef(world);
        if (localPlayer) env->DeleteLocalRef(localPlayer);
        return;
    }

    jobject entityList = World::GetLoadedEntityList(world);
    if (!entityList) {
        env->DeleteLocalRef(localPlayer);
        env->DeleteLocalRef(world);
        return;
    }

    jclass listClass = env->FindClass("java/util/List");
    jmethodID sizeMethod = listClass ? env->GetMethodID(listClass, "size", "()I") : nullptr;
    jmethodID getMethod = listClass ? env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;") : nullptr;
    if (!sizeMethod || !getMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (listClass) env->DeleteLocalRef(listClass);
        env->DeleteLocalRef(entityList);
        env->DeleteLocalRef(localPlayer);
        env->DeleteLocalRef(world);
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImFont* font = ImGui::GetFont();
    float fontSize = ImGui::GetFontSize() * ClampFloat(m_scale, 0.7f, 1.8f);
    jint count = env->CallIntMethod(entityList, sizeMethod);

    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(entityList, getMethod, i);
        if (!entity)
            continue;

        if (env->IsSameObject(entity, localPlayer) ||
            !env->IsInstanceOf(entity, StrayCache::entityPlayerClass)) {
            env->DeleteLocalRef(entity);
            continue;
        }

        double posX = Entity::GetPosX(entity);
        double posY = Entity::GetPosY(entity);
        double posZ = Entity::GetPosZ(entity);
        double dist = Entity::GetDistanceTo(localPlayer, posX, posY, posZ);
        if (m_maxDistance > 0.0f && dist > (double)m_maxDistance) {
            env->DeleteLocalRef(entity);
            continue;
        }

        float height = Entity::GetHeight(entity);
        if (height <= 0.01f) height = 1.8f;

        float screenX, screenY;
        if (!Math::WorldToScreen(posX, posY + height + m_yOffset, posZ, screenX, screenY)) {
            env->DeleteLocalRef(entity);
            continue;
        }

        std::string name = "Unknown";
        jclass runtimeClass = env->GetObjectClass(entity);
        jmethodID nameMethod = FindNameMethod(env, runtimeClass, StrayCache::entityPlayerClass);
        if (nameMethod) {
            jstring rawName = (jstring)env->CallObjectMethod(entity, nameMethod);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                rawName = nullptr;
            }
            if (rawName) {
                const char* chars = env->GetStringUTFChars(rawName, nullptr);
                name = StripMinecraftFormatting(chars);
                env->ReleaseStringUTFChars(rawName, chars);
                env->DeleteLocalRef(rawName);
            }
        }
        if (runtimeClass) env->DeleteLocalRef(runtimeClass);
        if (name.empty()) name = "Unknown";

        float health = EntityLivingBase::GetHealth(entity);
        float maxHealth = EntityLivingBase::GetMaxHealth(entity);
        char label[160];
        if (m_showHealth && m_showDistance) {
            snprintf(label, sizeof(label), "%s  %.0f HP  %.0fm", name.c_str(), health, dist);
        } else if (m_showHealth) {
            snprintf(label, sizeof(label), "%s  %.0f HP", name.c_str(), health);
        } else if (m_showDistance) {
            snprintf(label, sizeof(label), "%s  %.0fm", name.c_str(), dist);
        } else {
            snprintf(label, sizeof(label), "%s", name.c_str());
        }

        ImVec2 baseSize = ImGui::CalcTextSize(label);
        ImVec2 textSize(baseSize.x * (fontSize / ImGui::GetFontSize()), baseSize.y * (fontSize / ImGui::GetFontSize()));
        ImVec2 pos(screenX - textSize.x * 0.5f, screenY - textSize.y);
        if (m_background) {
            draw->AddRectFilled(ImVec2(pos.x - 5.0f, pos.y - 3.0f),
                ImVec2(pos.x + textSize.x + 5.0f, pos.y + textSize.y + 3.0f),
                IM_COL32(5, 8, 8, 170), 4.0f);
            draw->AddRect(ImVec2(pos.x - 5.0f, pos.y - 3.0f),
                ImVec2(pos.x + textSize.x + 5.0f, pos.y + textSize.y + 3.0f),
                IM_COL32(155, 231, 183, 80), 4.0f, 0, 1.0f);
        }

        draw->AddText(font, fontSize, ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 180), label);
        draw->AddText(font, fontSize, pos, m_showHealth ? HealthTextColor(health, maxHealth) : IM_COL32(235, 255, 244, 245), label);

        env->DeleteLocalRef(entity);
    }

    env->DeleteLocalRef(listClass);
    env->DeleteLocalRef(entityList);
    env->DeleteLocalRef(localPlayer);
    env->DeleteLocalRef(world);
}

void Nametags::DrawSettings() {
    ImGui::Checkbox("Show Health", &m_showHealth);
    ImGui::Checkbox("Show Distance", &m_showDistance);
    ImGui::Checkbox("Background", &m_background);
    ImGui::SliderFloat("Scale", &m_scale, 0.7f, 1.8f, "%.2f");
    ImGui::SliderFloat("Y Offset", &m_yOffset, 0.15f, 1.2f, "%.2f");
    ImGui::SliderFloat("Max Distance", &m_maxDistance, 24.0f, 192.0f, "%.0f blocks");
}

nlohmann::json Nametags::SaveSettings() const {
    return {
        {"showHealth", m_showHealth},
        {"showDistance", m_showDistance},
        {"background", m_background},
        {"scale", m_scale},
        {"yOffset", m_yOffset},
        {"maxDistance", m_maxDistance}
    };
}

void Nametags::LoadSettings(const nlohmann::json& settings) {
    m_showHealth = settings.value("showHealth", m_showHealth);
    m_showDistance = settings.value("showDistance", m_showDistance);
    m_background = settings.value("background", m_background);
    m_scale = settings.value("scale", m_scale);
    m_yOffset = settings.value("yOffset", m_yOffset);
    m_maxDistance = settings.value("maxDistance", m_maxDistance);
}
