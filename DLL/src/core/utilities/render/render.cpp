#include "render.h"
#include "imgui.h"

void Render::DrawRect(float x, float y, float w, float h, unsigned int color) {
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    ImVec2 p_min(x, y);
    ImVec2 p_max(x + w, y + h);
    drawList->AddRectFilled(p_min, p_max, color);
}

void Render::DrawString(float x, float y, unsigned int color, const char* text) {
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->AddText(ImVec2(x, y), color, text);
}
