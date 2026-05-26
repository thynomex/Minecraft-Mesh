#include "gui.h"
#include "../../../../utilities/config.h"
#include "imgui.h"
#include <algorithm>

void GuiModule::DrawSettings() {
    bool saveNow = false;
    bool scaleEdited = false;

    ImGui::TextColored(ImColor(155, 231, 183, 255), "LIVE GUI");
    ImGui::TextColored(ImColor(118, 128, 126, 255), "Changes apply instantly.");
    ImGui::Spacing();

    ImGui::TextColored(ImColor(205, 215, 211, 255), "GUI Mode");
    int currentMode = static_cast<int>(m_mode);
    if (ImGui::RadioButton("Default", currentMode == static_cast<int>(Mode::DEFAULT))) {
        m_mode = Mode::DEFAULT;
        saveNow = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Beta", currentMode == static_cast<int>(Mode::BETA))) {
        m_mode = Mode::BETA;
        saveNow = true;
    }

    if (m_mode == Mode::BETA) {
        ImGui::Spacing();
        ImGui::TextDisabled("Beta uses compact floating category panels.");
        ImGui::TextDisabled("Right-click modules for settings.");
    }

    ImGui::Separator();
    ImGui::Spacing();
    saveNow |= ImGui::Checkbox("Blur Background", &m_blurBackground);
    saveNow |= ImGui::Checkbox("Dim Tint", &m_dimTint);

    float& activeScale = m_mode == Mode::BETA ? m_betaScale : m_defaultScale;
    const float minScale = m_mode == Mode::BETA ? 0.90f : 0.85f;
    const float maxScale = m_mode == Mode::BETA ? 1.75f : 1.25f;

    ImGui::Text(m_mode == Mode::BETA ? "Beta Scale" : "Default Scale");
    ImGui::SetNextItemWidth((std::max)(160.0f, ImGui::GetContentRegionAvail().x));
    scaleEdited = ImGui::SliderFloat("##gui_scale", &activeScale, minScale, maxScale, "%.2f");
    if (scaleEdited && ImGui::IsItemDeactivatedAfterEdit())
        saveNow = true;

    if (saveNow)
        Config::SaveClient();
}

nlohmann::json GuiModule::SaveSettings() const {
    return {
        {"mode", static_cast<int>(m_mode)},
        {"blurBackground", m_blurBackground},
        {"dimTint", m_dimTint},
        {"defaultScale", m_defaultScale},
        {"betaScale", m_betaScale},
        {"scale", m_mode == Mode::BETA ? m_betaScale : m_defaultScale}
    };
}

void GuiModule::LoadSettings(const nlohmann::json& settings) {
    int mode = settings.value("mode", static_cast<int>(m_mode));
    m_mode = static_cast<Mode>(std::clamp(mode, 0, 1));
    m_blurBackground = settings.value("blurBackground", m_blurBackground);
    m_dimTint = settings.value("dimTint", settings.value("dimBackground", m_dimTint));
    float legacyScale = std::clamp(settings.value("scale", 1.0f), 0.85f, 1.75f);
    m_defaultScale = std::clamp(settings.value("defaultScale", legacyScale), 0.85f, 1.25f);
    m_betaScale = std::clamp(settings.value("betaScale", legacyScale), 0.90f, 1.75f);
}
