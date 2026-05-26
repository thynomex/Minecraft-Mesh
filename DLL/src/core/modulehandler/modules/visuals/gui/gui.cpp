#include "gui.h"
#include "imgui.h"
#include <algorithm>

void GuiModule::DrawSettings() {
    ImGui::TextColored(ImColor(155, 231, 183, 255), "LIVE GUI");
    ImGui::TextColored(ImColor(118, 128, 126, 255), "Changes apply instantly.");
    ImGui::Spacing();

    ImGui::TextColored(ImColor(205, 215, 211, 255), "GUI Mode");
    int currentMode = static_cast<int>(m_mode);
    if (ImGui::RadioButton("Default", currentMode == static_cast<int>(Mode::DEFAULT))) {
        m_mode = Mode::DEFAULT;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Beta", currentMode == static_cast<int>(Mode::BETA))) {
        m_mode = Mode::BETA;
    }

    if (m_mode == Mode::BETA) {
        ImGui::Spacing();
        ImGui::TextDisabled("Beta mode is saved, but the beta GUI is not active yet.");
    }

    ImGui::Separator();
    ImGui::Spacing();
    ImGui::Checkbox("Blur Background", &m_blurBackground);
    ImGui::Checkbox("Dim Tint", &m_dimTint);

    ImGui::Text("Scale");
    ImGui::SetNextItemWidth((std::max)(160.0f, ImGui::GetContentRegionAvail().x));
    ImGui::SliderFloat("##gui_scale", &m_scale, 0.85f, 1.15f, "%.2f");
}

nlohmann::json GuiModule::SaveSettings() const {
    return {
        {"mode", static_cast<int>(m_mode)},
        {"blurBackground", m_blurBackground},
        {"dimTint", m_dimTint},
        {"scale", m_scale}
    };
}

void GuiModule::LoadSettings(const nlohmann::json& settings) {
    int mode = settings.value("mode", static_cast<int>(m_mode));
    m_mode = static_cast<Mode>(std::clamp(mode, 0, 1));
    m_blurBackground = settings.value("blurBackground", m_blurBackground);
    m_dimTint = settings.value("dimTint", settings.value("dimBackground", m_dimTint));
    m_scale = std::clamp(settings.value("scale", m_scale), 0.85f, 1.15f);
}
