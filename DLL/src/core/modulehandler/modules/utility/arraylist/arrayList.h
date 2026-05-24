#pragma once
#include "../../../modulebase.h"

class ArrayList : public ModuleBase {
public:
    ArrayList() : ModuleBase("ArrayList", "Shows enabled modules", ModuleCategory::RENDER, 0) {}
    
    void OnRender() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    enum class SortMode {
        LENGTH = 0,      // Longest at top (default)
        ALPHABETICAL = 1 // A-Z from top
    };
    
    SortMode m_sortMode = SortMode::LENGTH;
};
