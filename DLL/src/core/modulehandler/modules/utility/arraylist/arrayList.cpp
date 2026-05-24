#include "arrayList.h"
#include "../../../modulehandler.h"
#include "imgui.h"
#include <algorithm>

void ArrayList::OnRender() {
    auto& modules = ModuleManager::GetModules();
    
    // Collect enabled modules
    std::vector<std::shared_ptr<ModuleBase>> enabledModules;
    for (auto& mod : modules) {
        if (mod->IsEnabled() && mod.get() != this) {
            enabledModules.push_back(mod);
        }
    }
    
    if (enabledModules.empty()) return;
    
    // Sort based on selected mode
    if (m_sortMode == SortMode::LENGTH) {
        std::sort(enabledModules.begin(), enabledModules.end(),
            [](const auto& a, const auto& b) {
                return a->GetName().length() > b->GetName().length();
            });
    } else {
        std::sort(enabledModules.begin(), enabledModules.end(),
            [](const auto& a, const auto& b) {
                return a->GetName() < b->GetName();
            });
    }
    
    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    
    // Render from top-right corner
    float y = 10.0f;
    float screenW = ImGui::GetIO().DisplaySize.x;
    
    for (auto& mod : enabledModules) {
        std::string text = mod->GetName();
        ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
        
        float rectX = screenW - textSize.x - 14.0f;
        float rectY = y;
        float rectW = textSize.x + 10.0f;
        float rectH = textSize.y + 4.0f;
        
        // Background
        drawList->AddRectFilled(
            ImVec2(rectX, rectY),
            ImVec2(rectX + rectW, rectY + rectH),
            IM_COL32(20, 20, 25, 200)
        );
        
        // Left accent bar (Mesh green)
        drawList->AddRectFilled(
            ImVec2(rectX, rectY),
            ImVec2(rectX + 2, rectY + rectH),
            IM_COL32(155, 231, 183, 255)
        );
        
        // Text
        drawList->AddText(
            ImVec2(rectX + 5.0f, rectY + 2.0f),
            IM_COL32(255, 255, 255, 255),
            text.c_str()
        );
        
        y += rectH + 2.0f;
    }
}

void ArrayList::DrawSettings() {
    ImGui::TextWrapped("Choose how modules are sorted in the list.");
    ImGui::Spacing();
    
    const char* modes[] = { "Length (longest first)", "Alphabetical (A-Z)" };
    int currentMode = (int)m_sortMode;
    ImGui::Text("Sort Mode:");
    ImGui::SetNextItemWidth(200);
    if (ImGui::Combo("##sort_mode", &currentMode, modes, IM_ARRAYSIZE(modes))) {
        m_sortMode = (SortMode)currentMode;
    }
}

nlohmann::json ArrayList::SaveSettings() const {
    return {{"sortMode", (int)m_sortMode}};
}

void ArrayList::LoadSettings(const nlohmann::json& settings) {
    m_sortMode = (SortMode)settings.value("sortMode", (int)m_sortMode);
}
