#pragma once
#include "../../../modulebase.h"

class GuiModule : public ModuleBase {
public:
    GuiModule() : ModuleBase("GUI", "Controls menu style and GUI mode", ModuleCategory::RENDER, 0) {}

    enum class Mode {
        DEFAULT = 0,
        BETA = 1
    };

    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    bool IsToggleable() const override { return false; }

    Mode m_mode = Mode::DEFAULT;
    bool m_blurBackground = false;
    bool m_dimTint = false;
    float m_defaultScale = 1.0f;
    float m_betaScale = 1.20f;
};
