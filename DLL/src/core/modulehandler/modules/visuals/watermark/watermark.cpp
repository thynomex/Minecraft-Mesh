#include "watermark.h"
#include "imgui.h"
#include "../../../../rendering/menu/menu.h"

void Watermark::OnRender() {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    Menu& menu = GetMeshMenu();
    if (!menu.m_texturesInitialized)
        menu.InitTextures();
    
    std::string title = "MESH";
    std::string fps = std::to_string((int)io.Framerate) + " FPS";
    ImVec2 titleSize = ImGui::CalcTextSize(title.c_str());
    ImVec2 fpsSize = ImGui::CalcTextSize(fps.c_str());
    
    float x = 10.0f;
    float y = 10.0f;
    float logoSize = 38.0f;
    float width = logoSize + 16.0f + (titleSize.x > fpsSize.x ? titleSize.x : fpsSize.x) + 12.0f;
    float height = 48.0f;

    draw->AddRectFilled(ImVec2(x + 2, y + 3), ImVec2(x + width + 2, y + height + 3),
        IM_COL32(0, 0, 0, 105), 6.0f);
    draw->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + height),
        IM_COL32(9, 12, 12, 210), 6.0f);
    draw->AddRect(ImVec2(x, y), ImVec2(x + width, y + height),
        IM_COL32(155, 231, 183, 85), 6.0f, 0, 1.0f);
    
    if (menu.m_logoTexture) {
        draw->AddImage(menu.m_logoTexture,
            ImVec2(x + 6, y + 5), ImVec2(x + 6 + logoSize, y + 5 + logoSize),
            ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255));
    }
    
    float textX = x + logoSize + 16.0f;
    draw->AddText(ImVec2(textX + 1, y + 11), IM_COL32(0, 0, 0, 180), title.c_str());
    draw->AddText(ImVec2(textX, y + 10), IM_COL32(235, 255, 244, 255), title.c_str());
    draw->AddText(ImVec2(textX, y + 26), IM_COL32(155, 231, 183, 230), fps.c_str());
}
