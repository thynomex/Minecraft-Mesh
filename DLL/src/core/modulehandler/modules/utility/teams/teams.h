#pragma once
#include "../../../modulebase.h"

class TeamsModule : public ModuleBase {
public:
    TeamsModule() : ModuleBase("Teams", "Detect same-team players", ModuleCategory::UTILITY, 0) {}
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
};
