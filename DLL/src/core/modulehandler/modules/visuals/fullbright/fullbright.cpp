#include "fullbright.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../java/java.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"

// MCP 1.8.9 SRG: avh/aJ -> field_74333_Y (gammaSetting), type F (float)
static jfieldID s_gammaField = nullptr;

static jfieldID GetGammaField(JNIEnv* env) {
    if (s_gammaField) return s_gammaField;
    if (!StrayCache::gameSettingsClass) return nullptr;
    
    jclass settingsClass = MappingResolver::ResolveClass(env, McClassId::GameSettings);
    if (!settingsClass) settingsClass = StrayCache::gameSettingsClass;
    s_gammaField = MappingResolver::Field(env, settingsClass, { "aJ" }, "F");
    if (s_gammaField) {
        Logger::Info("Cached gamma field: avh/aJ (field_74333_Y)");
        return s_gammaField;
    }
    env->ExceptionClear();
    
    // Fallback: try other candidates
    const char* candidates[] = { "field_74333_Y", "aJ", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S",
                                  "T", "U", "V", "W", "X", "Y", "Z", "a", "b", "c",
                                  "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
                                  "n", "o", "p", "q", "r", "s", "t", "u", "v", "w",
                                  "x", "y", "z", "gammaSetting", "gamma" };
    for (const char* name : candidates) {
        s_gammaField = MappingResolver::Field(env, settingsClass, { name }, "F");
        if (s_gammaField) {
            Logger::Info(("Found gamma field via fallback: '" + std::string(name) + "'").c_str());
            return s_gammaField;
        }
        env->ExceptionClear();
    }
    
    Logger::Error("FullBright: Could not find gamma field in GameSettings");
    return nullptr;
}

void FullBright::OnEnable() {
    Logger::Info("FullBright enabled");
    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::gameSettingsClass) {
        Logger::Error("FullBright: env or gameSettingsClass is null");
        return;
    }
    
    jobject gameSettings = Minecraft::GetGameSettings();
    if (!gameSettings) {
        Logger::Error("FullBright: Could not get GameSettings");
        return;
    }
    
    jfieldID gammaField = GetGammaField(env);
    if (!gammaField) {
        env->DeleteLocalRef(gameSettings);
        return;
    }
    
    m_originalGamma = env->GetFloatField(gameSettings, gammaField);
    Logger::Info(("FullBright: Original gamma = " + std::to_string(m_originalGamma)).c_str());
    env->SetFloatField(gameSettings, gammaField, m_gammaValue);
    env->DeleteLocalRef(gameSettings);
}

void FullBright::OnDisable() {
    Logger::Info("FullBright disabled");
    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::gameSettingsClass) return;
    
    jobject gameSettings = Minecraft::GetGameSettings();
    if (!gameSettings) return;
    
    jfieldID gammaField = GetGammaField(env);
    if (gammaField) {
        env->SetFloatField(gameSettings, gammaField, m_originalGamma);
    }
    env->DeleteLocalRef(gameSettings);
}

void FullBright::OnUpdate() {
    // Only check every 60 frames (~1 second)
    static int frameCounter = 0;
    if (frameCounter++ % 60 != 0) return;
    
    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::gameSettingsClass) return;
    
    jobject gameSettings = Minecraft::GetGameSettings();
    if (!gameSettings) return;
    
    jfieldID gammaField = GetGammaField(env);
    if (gammaField) {
        float currentGamma = env->GetFloatField(gameSettings, gammaField);
        if (currentGamma < m_gammaValue * 0.9f) {
            env->SetFloatField(gameSettings, gammaField, m_gammaValue);
        }
    }
    env->DeleteLocalRef(gameSettings);
}

void FullBright::DrawSettings() {
    char gammaBuf[32];
    snprintf(gammaBuf, sizeof(gammaBuf), "Gamma: %.0f", m_gammaValue);
    ImGui::SliderFloat("##fb_gamma", &m_gammaValue, 1.0f, 1000.0f, gammaBuf);
    
    ImGui::Spacing();
    ImGui::TextWrapped("Higher values = brighter. 1000 = full bright.");
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Presets
    ImGui::TextWrapped("Presets:");
    if (ImGui::Button("Normal", ImVec2(80, 0))) {
        m_gammaValue = 1.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Bright", ImVec2(80, 0))) {
        m_gammaValue = 100.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Max", ImVec2(80, 0))) {
        m_gammaValue = 1000.0f;
    }
}

nlohmann::json FullBright::SaveSettings() const {
    return {{"gammaValue", m_gammaValue}};
}

void FullBright::LoadSettings(const nlohmann::json& settings) {
    m_gammaValue = settings.value("gammaValue", m_gammaValue);
}
