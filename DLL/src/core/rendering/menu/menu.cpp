#include "menu.h"
#include "../../modulehandler/modulehandler.h"
#include "../../utilities/keys.h"
#include "../../utilities/logger.h"
#include "../../utilities/config.h"
#include "imgui_internal.h"
#include "regular.h"
#include "Icons.h"
#include "MeshLogo.h"
#include <gl/GL.h>
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

static ImU32 Col(int r, int g, int b, int a = 255) {
    return IM_COL32(r, g, b, a);
}

static bool PremiumToggle(const char* id, bool* value, float scale = 1.0f) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 size(38.0f * scale, 20.0f * scale);
    ImGui::InvisibleButton(id, size);
    bool clicked = ImGui::IsItemClicked();
    if (clicked) *value = !*value;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    float t = *value ? 1.0f : 0.0f;
    ImU32 bg = *value ? Col(35, 92, 69) : Col(25, 27, 31);
    ImU32 border = *value ? Col(127, 238, 178, 170) : Col(65, 70, 78, 170);
    ImU32 knob = *value ? Col(218, 255, 233) : Col(112, 119, 128);
    if (ImGui::IsItemHovered()) {
        border = *value ? Col(155, 231, 183, 235) : Col(100, 108, 118, 220);
    }

    dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), bg, size.y * 0.5f);
    dl->AddRect(p, ImVec2(p.x + size.x, p.y + size.y), border, size.y * 0.5f, 0, 1.2f);
    float knobR = 7.0f * scale;
    float knobX = p.x + 10.0f * scale + (size.x - 20.0f * scale) * t;
    float knobY = p.y + size.y * 0.5f;
    dl->AddCircleFilled(ImVec2(knobX, knobY + 1.0f), knobR + 2.0f, Col(0, 0, 0, 55), 24);
    dl->AddCircleFilled(ImVec2(knobX, knobY), knobR, knob, 24);
    return clicked;
}

static void SectionLabel(const char* text) {
    ImGui::PushFont(GetMeshMenu().smallFont);
    ImGui::TextColored(ImColor(118, 128, 126, 255), "%s", text);
    ImGui::PopFont();
}

static const char* KeyName(int vk) {
    static char name[32];
    if (vk <= 0) return "[]";
    LONG scan = (LONG)(MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC) << 16);
    if (GetKeyNameTextA(scan, name, sizeof(name)) > 0) return name;
    snprintf(name, sizeof(name), "[%02X]", vk);
    return name;
}

static int ReadPressedKey() {
    for (int vk = 1; vk < 255; ++vk) {
        if (GetAsyncKeyState(vk) & 1) return vk;
    }
    return 0;
}

static void DrawCategoryIcon(ImDrawList* dl, ImVec2 c, int id, ImU32 color) {
    constexpr float PI = 3.14159265358979323846f;
    const float s = 15.0f;
    const float t = 1.7f;

    switch (id) {
        case 0: { // Combat: crosshair
            dl->AddCircle(c, 8.0f, color, 36, t);
            dl->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x - 6.0f, c.y), color, t);
            dl->AddLine(ImVec2(c.x + 6.0f, c.y), ImVec2(c.x + s, c.y), color, t);
            dl->AddLine(ImVec2(c.x, c.y - s), ImVec2(c.x, c.y - 6.0f), color, t);
            dl->AddLine(ImVec2(c.x, c.y + 6.0f), ImVec2(c.x, c.y + s), color, t);
            dl->AddCircleFilled(c, 2.2f, color, 18);
            break;
        }
        case 1: { // Movement: directional arrow
            dl->AddLine(ImVec2(c.x - 11.0f, c.y + 8.0f), ImVec2(c.x + 8.0f, c.y - 11.0f), color, t + 0.2f);
            dl->AddLine(ImVec2(c.x + 8.0f, c.y - 11.0f), ImVec2(c.x + 7.0f, c.y + 2.0f), color, t + 0.2f);
            dl->AddLine(ImVec2(c.x + 8.0f, c.y - 11.0f), ImVec2(c.x - 5.0f, c.y - 10.0f), color, t + 0.2f);
            dl->AddLine(ImVec2(c.x - 8.0f, c.y + 11.0f), ImVec2(c.x + 10.0f, c.y + 11.0f), Col(255, 255, 255, 42), 1.0f);
            break;
        }
        case 2: { // Visuals: eye with shine
            dl->AddBezierCubic(ImVec2(c.x - 14.0f, c.y), ImVec2(c.x - 7.0f, c.y - 9.0f),
                               ImVec2(c.x + 7.0f, c.y - 9.0f), ImVec2(c.x + 14.0f, c.y), color, t, 20);
            dl->AddBezierCubic(ImVec2(c.x - 14.0f, c.y), ImVec2(c.x - 7.0f, c.y + 9.0f),
                               ImVec2(c.x + 7.0f, c.y + 9.0f), ImVec2(c.x + 14.0f, c.y), color, t, 20);
            dl->AddCircle(c, 5.0f, color, 24, t);
            dl->AddCircleFilled(ImVec2(c.x + 2.0f, c.y - 2.0f), 1.8f, Col(255, 255, 255, 220), 12);
            break;
        }
        case 3: { // Misc: gear
            for (int i = 0; i < 8; ++i) {
                float a = (float)i * (PI * 0.25f);
                ImVec2 p1(c.x + cosf(a) * 9.0f, c.y + sinf(a) * 9.0f);
                ImVec2 p2(c.x + cosf(a) * 13.0f, c.y + sinf(a) * 13.0f);
                dl->AddLine(p1, p2, color, t);
            }
            dl->AddCircle(c, 9.0f, color, 32, t);
            dl->AddCircle(c, 3.2f, color, 20, t);
            break;
        }
        case 4: { // Config: sliders/document
            dl->AddRect(ImVec2(c.x - 10.0f, c.y - 12.0f), ImVec2(c.x + 10.0f, c.y + 12.0f), color, 3.0f, 0, t);
            dl->AddLine(ImVec2(c.x - 5.0f, c.y - 4.0f), ImVec2(c.x + 5.0f, c.y - 4.0f), color, t);
            dl->AddCircleFilled(ImVec2(c.x - 2.0f, c.y - 4.0f), 2.0f, color, 12);
            dl->AddLine(ImVec2(c.x - 5.0f, c.y + 5.0f), ImVec2(c.x + 5.0f, c.y + 5.0f), color, t);
            dl->AddCircleFilled(ImVec2(c.x + 3.0f, c.y + 5.0f), 2.0f, color, 12);
            break;
        }
        default:
            dl->AddCircle(c, 5.0f, color, 20, t);
            break;
    }
}

static void DrawConfigManagerPanel() {
    static char configName[64] = "default";
    static bool serverFiltered = false;
    static int selectedConfig = -1;
    static std::string pendingOverwrite;
    static std::string status = "Ready";

    std::vector<ConfigInfo> configs = Config::ListModuleConfigs(serverFiltered);
    if (selectedConfig >= (int)configs.size()) selectedConfig = -1;
    std::string currentServer = Config::GetCurrentServerBase();

    ImGui::PushFont(GetMeshMenu().nameCheat2);
    ImGui::TextColored(ImColor(155, 231, 183, 255), "Config");
    ImGui::PopFont();
    ImGui::PushFont(GetMeshMenu().smallFont);
    ImGui::TextColored(ImColor(205, 215, 211, 255), "Module states and values. Keybinds stay global.");
    ImGui::PopFont();

    ImGui::Spacing();
    bool filterValue = serverFiltered;
    if (PremiumToggle("##server_filter", &filterValue, 0.82f)) {
        serverFiltered = filterValue;
        selectedConfig = -1;
    }
    ImGui::SameLine();
    ImGui::TextColored(ImColor(176, 190, 185, 255), "Server filtered configs");

    ImGui::PushFont(GetMeshMenu().smallFont);
    ImGui::TextColored(ImColor(105, 118, 114, 255), "Server: %s",
        currentServer.empty() ? "singleplayer / unknown" : currentServer.c_str());
    ImGui::PopFont();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(ImColor(118, 128, 126, 255), "CONFIGS");
    ImGui::BeginChild("##config_list", ImVec2(0, 150), true);
    if (configs.empty()) {
        ImGui::PushFont(GetMeshMenu().smallFont);
        ImGui::TextColored(ImColor(100, 110, 107, 255), "No configs found");
        ImGui::PopFont();
    } else {
        for (int i = 0; i < (int)configs.size(); ++i) {
            const ConfigInfo& info = configs[i];
            std::string label = info.name;
            if (!info.serverBase.empty())
                label += "  [" + info.serverBase + "]";
            if (ImGui::Selectable(label.c_str(), selectedConfig == i)) {
                selectedConfig = i;
                strncpy_s(configName, info.name.c_str(), sizeof(configName) - 1);
            }
        }
    }
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##config_name", configName, sizeof(configName));

    ImGui::Spacing();
    if (ImGui::Button("Save", ImVec2(86, 30))) {
        std::string name = configName;
        if (Config::ModuleConfigExists(name)) {
            pendingOverwrite = name;
            ImGui::OpenPopup("Overwrite config?");
        } else if (Config::SaveModuleConfig(name)) {
            status = "Saved " + name;
        } else {
            status = "Save failed";
        }
    }
    ImGui::SameLine();
    bool canLoad = selectedConfig >= 0 && selectedConfig < (int)configs.size();
    ImGui::BeginDisabled(!canLoad);
    if (ImGui::Button("Load", ImVec2(86, 30))) {
        std::string name = configs[selectedConfig].name;
        status = Config::LoadModuleConfig(name) ? "Loaded " + name : "Load failed";
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("New Name", ImVec2(96, 30))) {
        strcpy_s(configName, "new-config");
        selectedConfig = -1;
    }

    if (ImGui::BeginPopupModal("Overwrite config?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Overwrite '%s'?", pendingOverwrite.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Overwrite", ImVec2(100, 28))) {
            status = Config::SaveModuleConfig(pendingOverwrite) ? "Overwritten " + pendingOverwrite : "Save failed";
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(86, 28))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::Spacing();
    ImGui::PushFont(GetMeshMenu().smallFont);
    ImGui::TextColored(ImColor(110, 122, 118, 255), "%s", status.c_str());
    ImGui::TextColored(ImColor(80, 92, 88, 255), "%s", Config::GetConfigDirPath());
    ImGui::PopFont();
}

// ─── Upload logo texture to OpenGL ───────────────────────────────────────────
void Menu::InitTextures() {
    if (m_texturesInitialized) return;
    
    GLuint texId;
    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_2D, texId);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F); // GL_CLAMP_TO_EDGE
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F); // GL_CLAMP_TO_EDGE
    
    // Upload RGBA pixels (MeshLogo.h stores as 0xAABBGGRR, need to convert to RGBA)
    static unsigned char rgbaPixels[MESH_LOGO_WIDTH * MESH_LOGO_HEIGHT * 4];
    for (int i = 0; i < MESH_LOGO_WIDTH * MESH_LOGO_HEIGHT; i++) {
        unsigned int px = MESH_LOGO_PIXELS[i];
        rgbaPixels[i * 4 + 0] = (px >> 0) & 0xFF;   // R
        rgbaPixels[i * 4 + 1] = (px >> 8) & 0xFF;   // G
        rgbaPixels[i * 4 + 2] = (px >> 16) & 0xFF;  // B
        rgbaPixels[i * 4 + 3] = (px >> 24) & 0xFF;  // A
    }
    
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, MESH_LOGO_WIDTH, MESH_LOGO_HEIGHT, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, rgbaPixels);
    
    m_logoTexture = (ImTextureID)(intptr_t)texId;
    m_texturesInitialized = true;
    Logger::Info("Mesh logo texture uploaded to GPU");
}

static Menu g_menu;

void Menu::LoadFonts()
{
    ImGuiIO& io = ImGui::GetIO();
    
    nameCheat    = io.Fonts->AddFontFromMemoryTTF(&lexend_bold, sizeof lexend_bold, 18.f);
    nameCheat2   = io.Fonts->AddFontFromMemoryTTF(&lexend_bold, sizeof lexend_bold, 19.f);
    nameTable    = io.Fonts->AddFontFromMemoryTTF(&lexend_bold, sizeof lexend_bold, 15.f);
    generalTable = io.Fonts->AddFontFromMemoryTTF(&lexend_bold, sizeof lexend_bold, 14.f);
    leftTable    = io.Fonts->AddFontFromMemoryTTF(&lexend_bold, sizeof lexend_bold, 16.f);
    smallFont    = io.Fonts->AddFontFromMemoryTTF(&lexend_bold, sizeof lexend_bold, 12.f);
    Icons        = io.Fonts->AddFontFromMemoryTTF(&IconFont, sizeof IconFont, 19, nullptr, io.Fonts->GetGlyphRangesCyrillic());
}

// ─── Animated Tab Button ──────────────────────────────────────────────────────
void Menu::Tab(const char* icon, const char* label, int _id)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImVec2 local = ImGui::GetCursorPos();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 size(48.0f, 48.0f);
    ImGui::InvisibleButton(label, size);
    if (ImGui::IsItemClicked())
        m_activeTab = _id;

    bool active = m_activeTab == _id;
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = window->DrawList;
    ImU32 bg = active ? Col(19, 39, 31, 220) : hovered ? Col(18, 22, 23, 190) : Col(0, 0, 0, 0);
    ImU32 border = active ? Col(155, 231, 183, 70) : Col(255, 255, 255, hovered ? 16 : 0);
    ImU32 text = active ? Col(240, 255, 247) : hovered ? Col(214, 222, 219) : Col(128, 138, 136);
    ImU32 accent = active ? Col(155, 231, 183, 255) : Col(92, 104, 101, hovered ? 180 : 120);

    ImVec2 tabMin(pos.x + 4.0f, pos.y + 3.0f);
    ImVec2 tabMax(pos.x + size.x - 4.0f, pos.y + size.y - 3.0f);
    dl->AddRectFilled(tabMin, tabMax, bg, 6.0f);
    if (active || hovered)
        dl->AddRect(tabMin, tabMax, border, 6.0f, 0, 1.0f);

    ImVec2 iconCenter(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
    if (active)
        dl->AddRectFilled(ImVec2(tabMin.x, tabMin.y + 10.0f), ImVec2(tabMin.x + 2.0f, tabMax.y - 10.0f), accent, 2.0f);
    DrawCategoryIcon(dl, iconCenter, _id, text);
    ImGui::SetCursorPos(ImVec2(local.x, local.y + size.y + 10.0f));
}

// ─── Left Sidebar Tabs (Categories) ───────────────────────────────────────────
void Menu::DrawTabs()
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();

    ImGui::SetCursorPos(ImVec2(10, 62));
    ImGui::BeginGroup();
    {
        Tab("1", "Combat", 0);
        Tab("2", "Movement", 1);
        Tab("3", "Visuals", 2);
        Tab("4", "Misc", 3);
        Tab("5", "Config", 4);
    }
    ImGui::EndGroup();
}

// ─── Module Content Area ──────────────────────────────────────────────────────
void Menu::DrawContent()
{
    auto& modules = ModuleManager::GetModules();
    static ModuleBase* bindingModule = nullptr;
    
    // Map tab IDs to categories
    ModuleCategory cat = ModuleCategory::COMBAT;
    switch (m_activeTab)
    {
        case 0: cat = ModuleCategory::COMBAT; break;
        case 1: cat = ModuleCategory::MOVEMENT; break;
        case 2: cat = ModuleCategory::RENDER; break;
        case 3: cat = ModuleCategory::UTILITY; break;
        case 4: cat = ModuleCategory::CONFIG; break;
    }

    // Collect modules for this category
    std::vector<std::shared_ptr<ModuleBase>> catModules;
    for (auto& mod : modules) {
        if (mod->GetCategory() == cat)
            catModules.push_back(mod);
    }

    // Reset selected module when switching tabs if out of range
    if (m_selectedModule >= (int)catModules.size())
        m_selectedModule = -1;

    // ── LEFT PANEL: Module list ──
    ImVec2 winSize = ImGui::GetWindowSize();
    float contentTop = 56.0f;
    float contentBottomPad = 22.0f;
    float listX = 86.0f;
    float settingsX = winSize.x * 0.60f;
    float listW = settingsX - listX - 18.0f;
    float settingsW = winSize.x - settingsX - 18.0f;
    float panelH = winSize.y - contentTop - contentBottomPad;

    ImGui::SetCursorPos(ImVec2(listX, contentTop));
    ImGui::BeginChild("MODULE_LIST", ImVec2(listW, panelH), false, ImGuiWindowFlags_NoScrollbar);
    {
        ImGui::PushFont(generalTable);
        ImGui::SetCursorPosY(8.f);
        
        for (int i = 0; i < (int)catModules.size(); i++)
        {
            auto& mod = catModules[i];
            bool isSelected = (m_selectedModule == i);
            bool enabled = mod->IsEnabled();
            
            // Full-width selectable row using InvisibleButton BEFORE drawing visuals
            float rowHeight = 38.0f;
            ImVec2 rowStart = ImGui::GetCursorScreenPos();
            float rowWidth = ImGui::GetContentRegionAvail().x;
            
            std::string rowId = "##row_" + mod->GetName();
            ImGui::InvisibleButton(rowId.c_str(), ImVec2(rowWidth, rowHeight));
            bool rowClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
            bool rowRightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
            bool rowMiddleClicked = ImGui::IsItemClicked(ImGuiMouseButton_Middle);
            bool rowHovered = ImGui::IsItemHovered();
            
            // Draw background for hovered/selected rows
            ImDrawList* dl = ImGui::GetWindowDrawList();
            if (isSelected) {
                dl->AddRectFilled(rowStart, ImVec2(rowStart.x + rowWidth, rowStart.y + rowHeight),
                    Col(31, 48, 41, 235), 7.0f);
                dl->AddRect(rowStart, ImVec2(rowStart.x + rowWidth, rowStart.y + rowHeight),
                    Col(155, 231, 183, 55), 7.0f);
                dl->AddRectFilled(rowStart, ImVec2(rowStart.x + 2, rowStart.y + rowHeight),
                    Col(155, 231, 183, 200), 2.0f);
            } else if (rowHovered) {
                dl->AddRectFilled(rowStart, ImVec2(rowStart.x + rowWidth, rowStart.y + rowHeight),
                    Col(255, 255, 255, 10), 7.0f);
            }
            
            // Selection logic: left click selects, right click also selects
            bool keyClicked = false;
            ImVec2 keyMin(rowStart.x + rowWidth - 64.0f, rowStart.y + 8.0f);
            ImVec2 keyMax(rowStart.x + rowWidth - 25.0f, rowStart.y + 29.0f);
            keyClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(keyMin, keyMax);

            if ((rowClicked || rowRightClicked) && !keyClicked) {
                m_selectedModule = i;
                if (rowClicked) {
                    mod->Toggle();
                }
            }
            if (rowMiddleClicked) {
                bindingModule = mod.get();
                m_selectedModule = i;
            }
            
            ImGui::SetCursorScreenPos(ImVec2(rowStart.x + 10, rowStart.y + 9));
            if (PremiumToggle(("##mod_toggle_" + mod->GetName()).c_str(), &enabled, 0.82f)) {
                mod->SetEnabled(enabled);
                m_selectedModule = i;
            }

            dl->AddText(generalTable, 14.0f, ImVec2(rowStart.x + 52, rowStart.y + 7),
                enabled ? Col(242, 252, 246) : Col(180, 186, 185), mod->GetName().c_str());
            dl->AddText(smallFont, 12.0f, ImVec2(rowStart.x + 52, rowStart.y + 22),
                Col(105, 114, 112, isSelected ? 210 : 160), mod->GetDescription().c_str());

            bool bindingThis = bindingModule == mod.get();
            dl->AddRectFilled(keyMin, keyMax, bindingThis ? Col(73, 120, 93, 235) : Col(22, 25, 28, 235), 5.0f);
            dl->AddRect(keyMin, keyMax, bindingThis ? Col(155, 231, 183, 190) : Col(76, 84, 90, 160), 5.0f);
            const char* keyText = bindingThis ? "..." : KeyName(mod->GetKeybind());
            ImVec2 keyTextSize = ImGui::CalcTextSize(keyText);
            dl->AddText(ImVec2(keyMin.x + (keyMax.x - keyMin.x - keyTextSize.x) * 0.5f, keyMin.y + 3.0f),
                bindingThis ? Col(235, 255, 244) : Col(150, 160, 158), keyText);
            if (keyClicked) {
                bindingModule = mod.get();
                m_selectedModule = i;
            }
            
            // Draw settings indicator on the right side
            if (mod->HasSettings()) {
                ImVec2 arrowPos(rowStart.x + rowWidth - 16, rowStart.y + 10);
                dl->AddText(arrowPos,
                    Col(155, 231, 183, isSelected ? 210 : 70), ">");
            }
            
            // Move cursor to next row position
            ImGui::SetCursorScreenPos(ImVec2(rowStart.x, rowStart.y + rowHeight + 7));
        }
        
        ImGui::PopFont();
    }
    ImGui::EndChild();

    if (bindingModule) {
        int key = ReadPressedKey();
        if (key == VK_ESCAPE) {
            bindingModule = nullptr;
        } else if (key == VK_BACK) {
            bindingModule->SetKeybind(0);
            Config::SaveClient();
            bindingModule = nullptr;
        } else if (key && key != VK_LBUTTON && key != VK_RBUTTON && key != VK_MBUTTON) {
            bindingModule->SetKeybind(key);
            Config::SaveClient();
            bindingModule = nullptr;
        }
    }

    // ── Vertical divider ──
    auto draw_list = ImGui::GetWindowDrawList();
    ImVec2 xy = ImGui::GetWindowPos();
    draw_list->AddLine(ImVec2(xy.x + settingsX - 10.0f, xy.y + 50), ImVec2(xy.x + settingsX - 10.0f, xy.y + winSize.y - 18.0f),
        ImColor(35, 42, 40), 1.0f);

    // ── RIGHT PANEL: Settings for selected module ──
    ImGui::SetCursorPos(ImVec2(settingsX, contentTop));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
    ImGui::BeginChild("SETTINGS_PANEL", ImVec2(settingsW, panelH));
    {
        ImGui::PushFont(generalTable);
        ImGui::SetCursorPosY(8.f);
        
        if (m_activeTab == 4)
        {
            DrawConfigManagerPanel();
        }
        else if (m_selectedModule >= 0 && m_selectedModule < (int)catModules.size())
        {
            auto& mod = catModules[m_selectedModule];
            
            // Module name header
            ImGui::PushFont(nameCheat2);
            ImGui::TextColored(ImColor(155, 231, 183, 255), "%s", mod->GetName().c_str());
            ImGui::PopFont();
            
            // Description
            ImGui::PushFont(smallFont);
            ImGui::TextWrapped("%s", mod->GetDescription().c_str());
            ImGui::PopFont();
            
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            
            if (mod->HasSettings()) {
                ImGui::PushFont(smallFont);
                ImGui::TextColored(ImColor(133, 133, 133, 255), "SETTINGS");
                ImGui::PopFont();
                ImGui::Spacing();
                mod->DrawSettings();
            } else {
                ImGui::PushFont(smallFont);
                ImGui::TextColored(ImColor(80, 80, 80, 255), "No settings for this module");
                ImGui::PopFont();
            }
        }
        else
        {
            // No module selected
            ImGui::PushFont(smallFont);
            ImGui::SetCursorPosY(160.f);
            ImVec2 avail = ImGui::GetContentRegionAvail();
            const char* hint = "Click a module to\nview its settings";
            ImVec2 textSize = ImGui::CalcTextSize(hint);
            ImGui::SetCursorPosX((avail.x - textSize.x) * 0.5f + ImGui::GetCursorPosX());
            ImGui::TextColored(ImColor(60, 60, 65, 255), "%s", hint);
            ImGui::PopFont();
        }
        
        ImGui::PopFont();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

// ─── Main Render ──────────────────────────────────────────────────────────────
void Menu::Render()
{
    if (Keys::IsKeyJustPressed(VK_INSERT)) {
        m_visible = !m_visible;
        Logger::Info(("Menu toggled: " + std::string(m_visible ? "VISIBLE" : "HIDDEN")).c_str());
    }

    if (!m_visible)
        return;

    // Initialize textures on first visible frame
    if (!m_texturesInitialized)
        InitTextures();

    // Center menu on screen on first use
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    
    // Log display size for debugging
    static bool loggedOnce = false;
    if (!loggedOnce && io.DisplaySize.x > 0) {
        Logger::Info(("Display size: " + std::to_string((int)io.DisplaySize.x) + "x" + std::to_string((int)io.DisplaySize.y)).c_str());
        Logger::Info(("Menu center: " + std::to_string((int)center.x) + "," + std::to_string((int)center.y)).c_str());
        loggedOnce = true;
    }
    
    ImGui::SetNextWindowPos(center, ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(760, 560), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(700, 520), ImVec2(1100, 820));
    
    ImGui::Begin("###MeshClientMain", &m_visible,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse);
    {
        auto background_list = ImGui::GetBackgroundDrawList();
        auto draw_list = ImGui::GetWindowDrawList();
        ImVec2 xy = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();

        // Outer glow (simulated shadow via layered rects)
        for (int i = 5; i >= 1; i--)
        {
            int alpha = 10 - i;
            background_list->AddRectFilled(
                ImVec2(xy.x - i, xy.y - i), ImVec2(xy.x + ws.x + i, xy.y + ws.y + i),
                ImColor(92, 231, 171, alpha), 9, ImDrawFlags_RoundCornersAll);
        }

        // Main background
        draw_list->AddRectFilled(xy, ImVec2(xy.x + ws.x, xy.y + ws.y),
            ImColor(14, 16, 17), 8, ImDrawFlags_RoundCornersAll);
        draw_list->AddRect(xy, ImVec2(xy.x + ws.x, xy.y + ws.y),
            ImColor(155, 231, 183, 48), 8, ImDrawFlags_RoundCornersAll, 1.0f);

        // Left panel
        draw_list->AddRectFilled(xy, ImVec2(xy.x + 68, xy.y + ws.y),
            ImColor(8, 13, 12), 8, ImDrawFlags_RoundCornersLeft);

        // Left panel vertical divider
        draw_list->AddLine(ImVec2(xy.x + 68, xy.y), ImVec2(xy.x + 68, xy.y + ws.y),
            ImColor(31, 39, 36), 1.0f);

        // Top horizontal divider
        draw_list->AddLine(ImVec2(xy.x + 68, xy.y + 44), ImVec2(xy.x + ws.x, xy.y + 44),
            ImColor(31, 39, 36), 1.0f);

        // Draw sidebar tabs
        DrawTabs();

        // Logo + Title in top-right area
        if (m_logoTexture) {
            // Draw logo image next to title
            draw_list->AddImage(m_logoTexture,
                ImVec2(xy.x + 78, xy.y + 9), ImVec2(xy.x + 78 + 25, xy.y + 9 + 25),
                ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255));
        }
        draw_list->AddText(nameCheat, 18, ImVec2(xy.x + 112, xy.y + 13),
            ImColor(255, 255, 255, 255), "MESH");
        draw_list->AddText(nameCheat2, 19, ImVec2(xy.x + 162, xy.y + 12),
            ImColor(155, 231, 183, 255), "CLIENT v1.0");

        // Module content
        DrawContent();
    }
    ImGui::End();
}

// ─── Global access for UIRendering ────────────────────────────────────────────
Menu& GetMeshMenu() { return g_menu; }
