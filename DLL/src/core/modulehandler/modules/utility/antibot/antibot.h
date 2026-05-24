#pragma once
#include "../../../modulebase.h"

class AntiBot : public ModuleBase {
public:
    AntiBot() : ModuleBase("Anti Bot", "Filters invalid server bots", ModuleCategory::UTILITY, 0) {}

    void OnEnable() override;
    void OnDisable() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
};
