#pragma once
#include "../../../modulebase.h"

class FriendsModule : public ModuleBase {
public:
    FriendsModule() : ModuleBase("Friends", "Middle-click friend manager", ModuleCategory::UTILITY, 0) {}
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    float m_range = 6.0f;
    bool m_requireCrosshair = true;
    bool m_showNotifications = true;
private:
    bool m_lastMiddle = false;
};
