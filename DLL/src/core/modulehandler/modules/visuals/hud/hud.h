#pragma once
#include "../../../modulebase.h"
#include "imgui.h"
#include <string>
#include <vector>

class HUD : public ModuleBase {
public:
    HUD() : ModuleBase("HUD", "Watermark, array list, and HUD editor", ModuleCategory::RENDER, 0) {}

    void OnRender() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

private:
    enum class SortMode {
        LENGTH = 0,
        ALPHABETICAL = 1
    };

    struct HudRect {
        ImVec2 min;
        ImVec2 max;
    };

    struct ModuleEntry {
        std::string name;
        ImVec2 textSize;
    };

    bool m_watermarkEnabled = true;
    bool m_arrayListEnabled = true;
    bool m_tabGuiEnabled = true;
    bool m_editorEnabled = false;
    SortMode m_sortMode = SortMode::LENGTH;

    float m_watermarkX = 10.0f;
    float m_watermarkY = 10.0f;
    float m_arrayListX = -1.0f;
    float m_arrayListY = 10.0f;

    int m_draggingElement = 0;
    ImVec2 m_dragOffset = ImVec2(0.0f, 0.0f);
    int m_tabCategory = 0;
    int m_tabModule = 0;
    bool m_tabExpanded = false;

    HudRect DrawWatermark(ImDrawList* draw, bool preview);
    HudRect DrawArrayList(ImDrawList* draw, const std::vector<ModuleEntry>& entries, bool preview);
    void DrawBetaTabGui(ImDrawList* draw);
    std::vector<ModuleEntry> CollectArrayListEntries() const;
    void DrawEditor(ImDrawList* draw, const HudRect& watermarkRect, const HudRect& arrayRect);
    void DrawEditorBox(ImDrawList* draw, const HudRect& rect, const char* label, bool active) const;
    void ResetPositions();
    void ClampPositions(const ImVec2& displaySize);
    static bool Contains(const HudRect& rect, const ImVec2& point);
    static float RectWidth(const HudRect& rect);
    static float RectHeight(const HudRect& rect);
};
