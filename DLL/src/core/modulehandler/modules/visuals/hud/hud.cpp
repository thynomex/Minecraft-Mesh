#include "hud.h"
#include "../../../modulehandler.h"
#include "../gui/gui.h"
#include "../../../../rendering/menu/menu.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/keys.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace {
    ImU32 Col(int r, int g, int b, int a = 255) {
        return IM_COL32(r, g, b, a);
    }

    bool UseBetaArrayStyle() {
        for (auto& module : ModuleManager::GetModules()) {
            if (!module || module->GetName() != "GUI")
                continue;
            GuiModule* gui = dynamic_cast<GuiModule*>(module.get());
            return gui && gui->m_mode == GuiModule::Mode::BETA;
        }
        return false;
    }

    struct TabCategoryDef {
        const char* name;
        ModuleCategory category;
    };

    const TabCategoryDef kTabCategories[] = {
        { "COMBAT", ModuleCategory::COMBAT },
        { "RENDER", ModuleCategory::RENDER },
        { "MOVEMENT", ModuleCategory::MOVEMENT },
        { "PLAYER", ModuleCategory::UTILITY }
    };

    bool TabKeyPressed(int vk) {
        static bool last[256] = {};
        bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        bool pressed = down && !last[vk];
        last[vk] = down;
        return pressed;
    }

    std::vector<std::shared_ptr<ModuleBase>> TabModules(ModuleCategory category) {
        std::vector<std::shared_ptr<ModuleBase>> modules;
        for (auto& module : ModuleManager::GetModules()) {
            if (module && module->GetCategory() == category && module->IsToggleable())
                modules.push_back(module);
        }
        std::sort(modules.begin(), modules.end(), [](const std::shared_ptr<ModuleBase>& a, const std::shared_ptr<ModuleBase>& b) {
            return a->GetName() < b->GetName();
        });
        return modules;
    }

    ImU32 ArrayColor(size_t index, float alphaScale) {
        const ImU32 colors[] = {
            Col(87, 169, 255, (int)(255 * alphaScale)),
            Col(0, 218, 255, (int)(255 * alphaScale)),
            Col(210, 255, 45, (int)(255 * alphaScale)),
            Col(255, 171, 53, (int)(255 * alphaScale)),
            Col(255, 94, 94, (int)(255 * alphaScale)),
            Col(206, 109, 255, (int)(255 * alphaScale))
        };
        return colors[index % IM_ARRAYSIZE(colors)];
    }

}

void HUD::OnRender() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f)
        return;

    ClampPositions(io.DisplaySize);

    ImDrawList* draw = ImGui::GetForegroundDrawList();
    const bool editorVisible = m_editorEnabled && GetMeshMenu().IsVisible();

    HudRect watermarkRect = DrawWatermark(draw, editorVisible && !m_watermarkEnabled);
    auto arrayEntries = CollectArrayListEntries();
    HudRect arrayRect = DrawArrayList(draw, arrayEntries, editorVisible && !m_arrayListEnabled);
    if (UseBetaArrayStyle() && m_tabGuiEnabled)
        DrawBetaTabGui(draw);

    if (editorVisible)
        DrawEditor(draw, watermarkRect, arrayRect);
}

void HUD::DrawBetaTabGui(ImDrawList* draw) {
    if (!draw || GetMeshMenu().IsVisible() || Minecraft::HasCurrentScreen())
        return;

    constexpr int categoryCount = IM_ARRAYSIZE(kTabCategories);
    m_tabCategory = std::clamp(m_tabCategory, 0, categoryCount - 1);
    std::vector<std::shared_ptr<ModuleBase>> modules = TabModules(kTabCategories[m_tabCategory].category);
    if (modules.empty())
        m_tabModule = 0;
    else
        m_tabModule = std::clamp(m_tabModule, 0, (int)modules.size() - 1);

    if (TabKeyPressed(VK_UP)) {
        if (m_tabExpanded && !modules.empty())
            m_tabModule = (m_tabModule - 1 + (int)modules.size()) % (int)modules.size();
        else
            m_tabCategory = (m_tabCategory - 1 + categoryCount) % categoryCount;
    }
    if (TabKeyPressed(VK_DOWN)) {
        if (m_tabExpanded && !modules.empty())
            m_tabModule = (m_tabModule + 1) % (int)modules.size();
        else
            m_tabCategory = (m_tabCategory + 1) % categoryCount;
    }
    if (TabKeyPressed(VK_RIGHT)) {
        if (m_tabExpanded && !modules.empty()) {
            modules[m_tabModule]->Toggle();
        } else {
            m_tabExpanded = true;
            m_tabModule = 0;
        }
    }
    if (TabKeyPressed(VK_LEFT)) {
        m_tabExpanded = false;
    }
    modules = TabModules(kTabCategories[m_tabCategory].category);
    if (!modules.empty())
        m_tabModule = std::clamp(m_tabModule, 0, (int)modules.size() - 1);

    const float x = 14.0f;
    const float y = 8.0f;
    const float w = 146.0f;
    const float header = 44.0f;
    const float rowH = 23.0f;
    const float h = header + rowH * categoryCount + 7.0f;
    ImVec2 panelMin(x, y);
    ImVec2 panelMax(x + w, y + h);

    draw->AddRectFilled(ImVec2(panelMin.x + 4.0f, panelMin.y + 4.0f), ImVec2(panelMax.x + 5.0f, panelMax.y + 5.0f), Col(0, 0, 0, 95));
    draw->AddRectFilled(panelMin, panelMax, Col(5, 6, 7, 226));
    draw->AddRect(panelMin, panelMax, Col(245, 245, 245, 245), 0.0f, 0, 2.0f);
    draw->AddRectFilled(ImVec2(x + 2.0f, y + header - 1.0f), ImVec2(x + w - 2.0f, y + header + 1.0f), Col(245, 245, 245, 230));

    Menu& menu = GetMeshMenu();
    ImFont* headerFont = menu.betaHeaderFont ? menu.betaHeaderFont : menu.leftTable;
    ImVec2 meshSize = headerFont->CalcTextSizeA(25.0f, FLT_MAX, 0.0f, "MESH");
    draw->AddText(headerFont, 25.0f, ImVec2(x + (w - meshSize.x) * 0.5f, y + 8.0f),
        Col(255, 255, 255, 255), "MESH");

    for (int i = 0; i < categoryCount; ++i) {
        float rowY = y + header + i * rowH;
        bool active = i == m_tabCategory;
        if (active)
            draw->AddRectFilled(ImVec2(x + 2.0f, rowY), ImVec2(x + w - 2.0f, rowY + rowH), Col(16, 132, 64, 235));
        std::string label = kTabCategories[i].name;
        ImFont* font = menu.betaModuleFont ? menu.betaModuleFont : menu.generalTable;
        ImVec2 size = font->CalcTextSizeA(18.0f, FLT_MAX, 0.0f, label.c_str());
        draw->AddText(font, 18.0f, ImVec2(x + (w - size.x) * 0.5f, rowY + 1.0f), Col(255, 255, 255, 255), label.c_str());
    }

    if (!m_tabExpanded || modules.empty())
        return;

    float moduleW = 140.0f;
    float moduleH = rowH * modules.size() + 5.0f;
    ImVec2 mMin(x + w + 2.0f, y + header + m_tabCategory * rowH);
    ImVec2 mMax(mMin.x + moduleW, mMin.y + moduleH);
    draw->AddRectFilled(ImVec2(mMin.x + 3.0f, mMin.y + 3.0f), ImVec2(mMax.x + 4.0f, mMax.y + 4.0f), Col(0, 0, 0, 92));
    draw->AddRectFilled(mMin, mMax, Col(8, 9, 10, 232));
    draw->AddRect(mMin, mMax, Col(0, 0, 0, 210), 0.0f, 0, 1.0f);
    draw->AddLine(ImVec2(mMax.x - 1.0f, mMin.y), ImVec2(mMax.x - 1.0f, mMax.y), Col(8, 94, 45, 210), 1.0f);
    for (int i = 0; i < (int)modules.size(); ++i) {
        float rowY = mMin.y + 3.0f + i * rowH;
        bool active = i == m_tabModule;
        if (active)
            draw->AddRectFilled(ImVec2(mMin.x, rowY), ImVec2(mMax.x, rowY + rowH), Col(18, 132, 64, 235));
        std::string label = modules[i]->GetName();
        for (char& c : label)
            c = (char)toupper((unsigned char)c);
        ImFont* font = menu.betaModuleFont ? menu.betaModuleFont : menu.generalTable;
        ImU32 color = modules[i]->IsEnabled() ? Col(42, 235, 92) : Col(255, 255, 255);
        draw->AddText(font, 18.0f, ImVec2(mMin.x + 7.0f, rowY + 1.0f), color, label.c_str());
    }
}

HUD::HudRect HUD::DrawWatermark(ImDrawList* draw, bool preview) {
    ImGuiIO& io = ImGui::GetIO();

    std::string title = "Mesh";
    std::string fps = std::to_string((int)io.Framerate) + " FPS";
    ImVec2 titleSize = ImGui::CalcTextSize(title.c_str());
    ImVec2 fpsSize = ImGui::CalcTextSize(fps.c_str());

    float width = titleSize.x + fpsSize.x + 28.0f;
    float height = 26.0f;
    float x = m_watermarkX;
    float y = m_watermarkY;

    HudRect rect{ ImVec2(x, y), ImVec2(x + width, y + height) };
    if (!m_watermarkEnabled && !preview)
        return rect;

    int alpha = preview ? 105 : 210;
    draw->AddRectFilled(ImVec2(x + 2, y + 3), ImVec2(x + width + 2, y + height + 3),
        Col(0, 0, 0, preview ? 55 : 105), 6.0f);
    draw->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + height),
        Col(9, 12, 12, alpha), 6.0f);
    draw->AddRect(ImVec2(x, y), ImVec2(x + width, y + height),
        Col(155, 231, 183, preview ? 65 : 85), 6.0f, 0, 1.0f);

    draw->AddText(ImVec2(x + 9.0f, y + 5.0f), Col(235, 255, 244, preview ? 130 : 255), title.c_str());
    draw->AddText(ImVec2(x + 15.0f + titleSize.x, y + 5.0f), Col(155, 231, 183, preview ? 115 : 230), fps.c_str());
    return rect;
}

std::vector<HUD::ModuleEntry> HUD::CollectArrayListEntries() const {
    std::vector<ModuleEntry> entries;
    for (auto& mod : ModuleManager::GetModules()) {
        if (!mod || !mod->IsEnabled() || mod.get() == this)
            continue;
        std::string name = mod->GetName();
        entries.push_back({ name, ImGui::CalcTextSize(name.c_str()) });
    }

    if (m_sortMode == SortMode::LENGTH) {
        std::sort(entries.begin(), entries.end(), [](const ModuleEntry& a, const ModuleEntry& b) {
            if (a.name.length() == b.name.length())
                return a.name < b.name;
            return a.name.length() > b.name.length();
        });
    } else {
        std::sort(entries.begin(), entries.end(), [](const ModuleEntry& a, const ModuleEntry& b) {
            return a.name < b.name;
        });
    }
    return entries;
}

HUD::HudRect HUD::DrawArrayList(ImDrawList* draw, const std::vector<ModuleEntry>& entries, bool preview) {
    std::vector<ModuleEntry> rows = entries;
    if (rows.empty() && preview)
        rows.push_back({ "ArrayList", ImGui::CalcTextSize("ArrayList") });

    float width = 74.0f;
    for (const auto& row : rows)
        width = (std::max)(width, row.textSize.x + 14.0f);
    float lineH = ImGui::GetTextLineHeight() + 4.0f;
    float height = rows.empty() ? lineH : (lineH * rows.size()) + (2.0f * (rows.size() - 1));
    if (m_arrayListX < 0.0f)
        m_arrayListX = (std::max)(10.0f, ImGui::GetIO().DisplaySize.x - width - 10.0f);
    if (m_arrayListX + width > ImGui::GetIO().DisplaySize.x)
        m_arrayListX = (std::max)(0.0f, ImGui::GetIO().DisplaySize.x - width);

    HudRect rect{ ImVec2(m_arrayListX, m_arrayListY), ImVec2(m_arrayListX + width, m_arrayListY + height) };
    if ((!m_arrayListEnabled && !preview) || rows.empty())
        return rect;

    const bool betaStyle = UseBetaArrayStyle();
    float y = m_arrayListY;
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        float rectW = (std::max)(width, row.textSize.x + 14.0f);
        float alphaScale = preview ? 0.55f : 1.0f;
        if (betaStyle) {
            rectW = row.textSize.x + 7.0f;
            float right = m_arrayListX + width;
            float left = right - rectW;
            draw->AddRectFilled(ImVec2(left, y), ImVec2(right, y + lineH),
                Col(7, 7, 9, (int)(230 * alphaScale)), 0.0f);
            draw->AddText(ImVec2(left + 3.0f, y + 2.0f), ArrayColor(i, alphaScale), row.name.c_str());
        } else {
            draw->AddRectFilled(ImVec2(m_arrayListX, y), ImVec2(m_arrayListX + rectW, y + lineH),
                Col(20, 20, 25, (int)(200 * alphaScale)), 3.0f);
            draw->AddRectFilled(ImVec2(m_arrayListX, y), ImVec2(m_arrayListX + 2.0f, y + lineH),
                Col(155, 231, 183, (int)(255 * alphaScale)), 3.0f);
            draw->AddText(ImVec2(m_arrayListX + 7.0f, y + 2.0f),
                Col(255, 255, 255, (int)(255 * alphaScale)), row.name.c_str());
        }
        y += lineH + 2.0f;
    }
    return rect;
}

void HUD::DrawEditor(ImDrawList* draw, const HudRect& watermarkRect, const HudRect& arrayRect) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 mouse = io.MousePos;

    DrawEditorBox(draw, watermarkRect, "Watermark", m_watermarkEnabled);
    DrawEditorBox(draw, arrayRect, "Array List", m_arrayListEnabled);

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered()) {
        if (Contains(arrayRect, mouse)) {
            m_draggingElement = 2;
            m_dragOffset = ImVec2(mouse.x - m_arrayListX, mouse.y - m_arrayListY);
        } else if (Contains(watermarkRect, mouse)) {
            m_draggingElement = 1;
            m_dragOffset = ImVec2(mouse.x - m_watermarkX, mouse.y - m_watermarkY);
        }
    }

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        m_draggingElement = 0;

    if (m_draggingElement == 1) {
        m_watermarkX = mouse.x - m_dragOffset.x;
        m_watermarkY = mouse.y - m_dragOffset.y;
    } else if (m_draggingElement == 2) {
        m_arrayListX = mouse.x - m_dragOffset.x;
        m_arrayListY = mouse.y - m_dragOffset.y;
    }

    ClampPositions(io.DisplaySize);
}

void HUD::DrawEditorBox(ImDrawList* draw, const HudRect& rect, const char* label, bool active) const {
    ImU32 border = active ? Col(155, 231, 183, 220) : Col(120, 128, 126, 170);
    ImU32 fill = active ? Col(155, 231, 183, 26) : Col(100, 105, 104, 22);
    draw->AddRectFilled(rect.min, rect.max, fill, 6.0f);
    draw->AddRect(rect.min, rect.max, border, 6.0f, 0, 1.5f);

    ImVec2 tagSize = ImGui::CalcTextSize(label);
    ImVec2 tagMin(rect.min.x, rect.min.y - tagSize.y - 8.0f);
    if (tagMin.y < 4.0f)
        tagMin.y = rect.max.y + 4.0f;
    ImVec2 tagMax(tagMin.x + tagSize.x + 14.0f, tagMin.y + tagSize.y + 6.0f);
    draw->AddRectFilled(tagMin, tagMax, Col(9, 12, 12, 225), 4.0f);
    draw->AddText(ImVec2(tagMin.x + 7.0f, tagMin.y + 3.0f), border, label);
}

void HUD::DrawSettings() {
    ImGui::TextColored(ImColor(155, 231, 183, 255), "ELEMENTS");
    ImGui::Spacing();
    ImGui::Checkbox("Watermark", &m_watermarkEnabled);
    ImGui::Checkbox("Array List", &m_arrayListEnabled);
    ImGui::Checkbox("Tab GUI", &m_tabGuiEnabled);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(ImColor(155, 231, 183, 255), "HUD EDITOR");
    ImGui::Checkbox("Enable Editor", &m_editorEnabled);
    if (ImGui::Button("Reset Positions", ImVec2(ImGui::GetContentRegionAvail().x, 28.0f)))
        ResetPositions();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(ImColor(155, 231, 183, 255), "ARRAY LIST");
    const char* modes[] = { "Length", "Alphabetical" };
    int currentMode = static_cast<int>(m_sortMode);
    ImGui::TextColored(ImColor(205, 215, 211, 255), "Sort Mode");
    ImGui::SetNextItemWidth((std::max)(120.0f, ImGui::GetContentRegionAvail().x));
    if (ImGui::Combo("##hud_array_sort_mode", &currentMode, modes, IM_ARRAYSIZE(modes)))
        m_sortMode = static_cast<SortMode>(currentMode);
}

nlohmann::json HUD::SaveSettings() const {
    return {
        {"watermarkEnabled", m_watermarkEnabled},
        {"arrayListEnabled", m_arrayListEnabled},
        {"tabGuiEnabled", m_tabGuiEnabled},
        {"editorEnabled", m_editorEnabled},
        {"arrayListSortMode", static_cast<int>(m_sortMode)},
        {"watermarkX", m_watermarkX},
        {"watermarkY", m_watermarkY},
        {"arrayListX", m_arrayListX},
        {"arrayListY", m_arrayListY}
    };
}

void HUD::LoadSettings(const nlohmann::json& settings) {
    m_watermarkEnabled = settings.value("watermarkEnabled", m_watermarkEnabled);
    m_arrayListEnabled = settings.value("arrayListEnabled", m_arrayListEnabled);
    m_tabGuiEnabled = settings.value("tabGuiEnabled", m_tabGuiEnabled);
    m_editorEnabled = settings.value("editorEnabled", m_editorEnabled);
    int sortMode = settings.value("arrayListSortMode", static_cast<int>(m_sortMode));
    sortMode = std::clamp(sortMode, 0, 1);
    m_sortMode = static_cast<SortMode>(sortMode);
    m_watermarkX = settings.value("watermarkX", m_watermarkX);
    m_watermarkY = settings.value("watermarkY", m_watermarkY);
    m_arrayListX = settings.value("arrayListX", m_arrayListX);
    m_arrayListY = settings.value("arrayListY", m_arrayListY);
}

void HUD::ResetPositions() {
    m_watermarkX = 10.0f;
    m_watermarkY = 10.0f;
    ImVec2 display = ImGui::GetIO().DisplaySize;
    m_arrayListX = display.x > 0.0f ? display.x - 160.0f : -1.0f;
    m_arrayListY = 10.0f;
    ClampPositions(display);
}

void HUD::ClampPositions(const ImVec2& displaySize) {
    if (displaySize.x <= 0.0f || displaySize.y <= 0.0f)
        return;
    m_watermarkX = std::clamp(m_watermarkX, 0.0f, (std::max)(0.0f, displaySize.x - 90.0f));
    m_watermarkY = std::clamp(m_watermarkY, 0.0f, (std::max)(0.0f, displaySize.y - 34.0f));
    if (m_arrayListX >= 0.0f)
        m_arrayListX = std::clamp(m_arrayListX, 0.0f, (std::max)(0.0f, displaySize.x - 74.0f));
    m_arrayListY = std::clamp(m_arrayListY, 0.0f, (std::max)(0.0f, displaySize.y - 24.0f));
}

bool HUD::Contains(const HudRect& rect, const ImVec2& point) {
    return point.x >= rect.min.x && point.x <= rect.max.x &&
           point.y >= rect.min.y && point.y <= rect.max.y;
}

float HUD::RectWidth(const HudRect& rect) {
    return rect.max.x - rect.min.x;
}

float HUD::RectHeight(const HudRect& rect) {
    return rect.max.y - rect.min.y;
}
