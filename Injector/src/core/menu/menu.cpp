#include "menu.h"
#include "imgui.h"
#include "../minecraft/process.h"
#include "../folder/folder.h"
#include "../logger.h"
#include <string>
#include <vector>

static ImU32 Col(int r, int g, int b, int a = 255) {
    return IM_COL32(r, g, b, a);
}

static std::vector<ProcessInfo> g_processes;
static int g_selectedProcess = -1;
static std::string g_status = "Ready";
static float g_lastScanTime = 0.0f;
static bool g_injecting = false;

void Menu::DrawHeader(float width) {
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    
    // Header background
    drawList->AddRectFilled(
        ImVec2(p.x, p.y),
        ImVec2(p.x + width, p.y + 46),
        Col(12, 15, 15)
    );
    
    // Accent line at bottom of header
    drawList->AddRectFilled(
        ImVec2(p.x, p.y + 44),
        ImVec2(p.x + width, p.y + 46),
        Col(155, 231, 183)
    );
    
    // Make header draggable
    ImGui::InvisibleButton("##header_drag", ImVec2(width - 40, 46));
    // Dragging is handled natively via WM_NCHITTEST in WndProc — no per-frame polling needed

    const float headerH = 46.0f;
    ImVec2 logoCenter(p.x + 23, p.y + headerH * 0.5f);
    ImVec2 top(logoCenter.x, logoCenter.y - 12.0f);
    ImVec2 left(logoCenter.x - 13.0f, logoCenter.y + 10.0f);
    ImVec2 right(logoCenter.x + 13.0f, logoCenter.y + 10.0f);
    ImVec2 mid(logoCenter.x, logoCenter.y + 2.0f);
    drawList->AddCircleFilled(logoCenter, 15.0f, Col(155, 231, 183, 14), 36);
    drawList->AddTriangle(top, right, left, Col(155, 231, 183), 1.8f);
    drawList->AddLine(top, mid, Col(189, 241, 210, 190), 1.4f);
    drawList->AddLine(left, mid, Col(155, 231, 183, 170), 1.4f);
    drawList->AddLine(right, mid, Col(155, 231, 183, 170), 1.4f);
    drawList->AddCircleFilled(top, 2.1f, Col(189, 241, 210), 16);
    drawList->AddCircleFilled(left, 2.1f, Col(189, 241, 210), 16);
    drawList->AddCircleFilled(right, 2.1f, Col(189, 241, 210), 16);
    drawList->AddCircleFilled(mid, 1.7f, Col(155, 231, 183), 16);
    
    // Title text (drawn over the invisible button)
    float titleY = p.y + (headerH - ImGui::GetTextLineHeight()) * 0.5f - 1.0f;
    drawList->AddText(ImVec2(p.x + 44, titleY), Col(242, 248, 246), "MESH Injector");
    
    // Close button
    ImVec2 closeBtnMin(p.x + width - 34, p.y + 9);
    ImVec2 closeBtnMax(p.x + width - 10, p.y + 33);
    
    bool closeHovered = ImGui::IsMouseHoveringRect(closeBtnMin, closeBtnMax);
    drawList->AddRectFilled(closeBtnMin, closeBtnMax, 
        closeHovered ? Col(204, 70, 78) : Col(32, 37, 39), 5.0f);
    
    // X symbol
    float cx = (closeBtnMin.x + closeBtnMax.x) / 2;
    float cy = (closeBtnMin.y + closeBtnMax.y) / 2;
    drawList->AddLine(ImVec2(cx - 5, cy - 5), ImVec2(cx + 5, cy + 5), Col(255, 255, 255), 2.0f);
    drawList->AddLine(ImVec2(cx + 5, cy - 5), ImVec2(cx - 5, cy + 5), Col(255, 255, 255), 2.0f);
    
    if (closeHovered && ImGui::IsMouseClicked(0)) {
        PostQuitMessage(0);
    }
    
    ImGui::SetCursorPosY(46);
}

void Menu::DrawProcessList(float width) {
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::Indent(15);
    
    ImGui::TextColored(ImVec4(0.50f, 0.58f, 0.55f, 1.0f), "MINECRAFT PROCESSES");
    ImGui::Dummy(ImVec2(0, 5));
    
    // Process list
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.045f, 0.055f, 0.055f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.16f, 0.22f, 0.19f, 1.00f));
    ImGui::BeginChild("ProcessList", ImVec2(width - 30, 145), true);
    
    if (g_processes.empty()) {
        ImVec2 childSize = ImGui::GetContentRegionAvail();
        ImGui::Dummy(ImVec2(0, childSize.y / 2 - 20));
        
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.43f, 0.49f, 0.47f, 1.0f));
        const char* msg1 = "No Minecraft processes found";
        float tw1 = ImGui::CalcTextSize(msg1).x;
        ImGui::Dummy(ImVec2((childSize.x - tw1) / 2, 0));
        ImGui::SameLine();
        ImGui::Text("%s", msg1);
        
        const char* msg2 = "Click 'SCAN' to search";
        float tw2 = ImGui::CalcTextSize(msg2).x;
        ImGui::Dummy(ImVec2((childSize.x - tw2) / 2, 0));
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.34f, 0.44f, 0.39f, 1.0f), "%s", msg2);
        ImGui::PopStyleColor();
    } else {
        for (int i = 0; i < (int)g_processes.size(); i++) {
            bool selected = (i == g_selectedProcess);
            
            ImGui::PushID(i);

            ImDrawList* rowDraw = ImGui::GetWindowDrawList();
            ImVec2 rowMin = ImGui::GetCursorScreenPos();
            float rowW = ImGui::GetContentRegionAvail().x;
            float rowH = 30.0f;
            ImGui::InvisibleButton("##proc_row", ImVec2(rowW, rowH));
            bool hovered = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked()) {
                g_selectedProcess = i;
                selected = true;
            }

            ImU32 rowBg = selected ? Col(25, 64, 43, 225) : hovered ? Col(20, 28, 25, 230) : Col(0, 0, 0, 0);
            if (selected || hovered)
                rowDraw->AddRectFilled(rowMin, ImVec2(rowMin.x + rowW, rowMin.y + rowH), rowBg, 5.0f);

            float centerY = rowMin.y + rowH * 0.5f;
            rowDraw->AddCircleFilled(
                ImVec2(rowMin.x + 12.0f, centerY),
                4.0f,
                selected ? Col(155, 231, 183) : Col(78, 88, 85)
            );

            // Display window title prominently, PID secondary
            std::string displayText = g_processes[i].windowTitle;
            if (displayText.empty() || displayText == "(no window)") {
                displayText = g_processes[i].name;
            }
            
            // Truncate long titles
            if (displayText.length() > 45) {
                displayText = displayText.substr(0, 42) + "...";
            }
            
            std::string pidStr = g_processes[i].clientType + " | PID: " + std::to_string(g_processes[i].pid);
            ImVec2 nameSize = ImGui::CalcTextSize(g_processes[i].name.c_str());
            ImVec2 pidSize = ImGui::CalcTextSize(pidStr.c_str());
            float textY = rowMin.y + (rowH - nameSize.y) * 0.5f - 1.0f;

            rowDraw->AddText(ImVec2(rowMin.x + 25.0f, textY),
                selected ? Col(236, 248, 242) : Col(178, 190, 185),
                displayText.c_str());
            rowDraw->AddText(ImVec2(rowMin.x + rowW - pidSize.x - 12.0f, textY),
                Col(118, 132, 127),
                pidStr.c_str());

            ImGui::PopID();
        }
    }
    
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    
    ImGui::Unindent(15);
}

void Menu::DrawActionButtons(float width) {
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::Indent(15);
    
    float btnWidth = (width - 45) / 2;
    
    // Scan button - dark neutral
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.14f, 0.14f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.17f, 0.21f, 0.19f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.08f, 0.10f, 0.10f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.30f, 0.28f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    
    if (ImGui::Button("SCAN", ImVec2(btnWidth, 38))) {
        g_processes = ProcessScanner::FindMinecraftProcesses();
        g_selectedProcess = -1;
        g_status = "Found " + std::to_string(g_processes.size()) + " process(es)";
        InjectorLog::Info("User scanned: " + g_status);
    }
    
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    
    ImGui::SameLine();
    
    // Inject button - accent color
    bool canInject = (g_selectedProcess >= 0 && g_selectedProcess < (int)g_processes.size());
    
    if (canInject) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.23f, 0.52f, 0.37f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.32f, 0.66f, 0.48f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.17f, 0.40f, 0.29f, 1.00f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.23f, 0.52f, 0.37f, 0.40f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.23f, 0.52f, 0.37f, 0.40f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.23f, 0.52f, 0.37f, 0.40f));
    }
    
    if (ImGui::Button("INJECT", ImVec2(btnWidth, 38))) {
        if (canInject) {
            InjectorLog::Info("User selected process: " + g_processes[g_selectedProcess].name + " [PID: " + std::to_string(g_processes[g_selectedProcess].pid) + "]");
            FolderUtils::EnsureAppDataFolder();
            std::string dllPath = FolderUtils::GetDLLPath();
            bool success = ProcessScanner::InjectDLL(g_processes[g_selectedProcess].pid, dllPath);
            g_status = success ? "Injection successful!" : "Injection failed!";
            if (success) InjectorLog::Success("User injection succeeded");
            else InjectorLog::Error("User injection failed");
        } else {
            g_status = "Select a process first!";
        }
    }
    
    ImGui::PopStyleColor(3);
    
    ImGui::Unindent(15);
}

void Menu::DrawStatusBar(float width) {
    ImGui::Dummy(ImVec2(0, 7));
    
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    
    // Status bar background
    drawList->AddRectFilled(
        ImVec2(p.x, p.y),
        ImVec2(p.x + width, p.y + 32),
        Col(8, 11, 11)
    );
    
    // Top border line
    drawList->AddLine(
        ImVec2(p.x, p.y),
        ImVec2(p.x + width, p.y),
        Col(31, 39, 36)
    );
    
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::Indent(15);
    
    // Status color
    ImVec4 statusColor;
    if (g_status.find("successful") != std::string::npos) {
        statusColor = ImVec4(0.48f, 0.90f, 0.62f, 1.0f);
    } else if (g_status.find("failed") != std::string::npos || g_status.find("Select") != std::string::npos) {
        statusColor = ImVec4(0.9f, 0.3f, 0.3f, 1.0f);
    } else {
        statusColor = ImVec4(0.50f, 0.58f, 0.55f, 1.0f);
    }
    
    // Status dot
    ImVec2 dotPos = ImGui::GetCursorScreenPos();
    drawList->AddCircleFilled(
        ImVec2(dotPos.x + 4, dotPos.y + 7),
        4.0f,
        IM_COL32((int)(statusColor.x * 255), (int)(statusColor.y * 255), (int)(statusColor.z * 255), 255)
    );
    
    ImGui::Dummy(ImVec2(14, 0));
    ImGui::SameLine();
    
    ImGui::TextColored(statusColor, "%s", g_status.c_str());
    
    ImGui::Unindent(15);
}

void Menu::Render() {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | 
                             ImGuiWindowFlags_NoResize | 
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;
    
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("MeshClient Injector", nullptr, flags);
    ImGui::PopStyleVar();
    
    float width = ImGui::GetContentRegionAvail().x;
    
    // Auto-scan every 3 seconds for new Minecraft processes
    float currentTime = (float)ImGui::GetTime();
    if (currentTime - g_lastScanTime > 3.0f) {
        auto newProcs = ProcessScanner::FindMinecraftProcesses();
        
        // Only update if something changed
        bool changed = (newProcs.size() != g_processes.size());
        if (!changed) {
            for (size_t i = 0; i < newProcs.size(); i++) {
                if (newProcs[i].pid != g_processes[i].pid) {
                    changed = true;
                    break;
                }
            }
        }
        
        if (changed) {
            DWORD oldSelectedPid = (g_selectedProcess >= 0 && g_selectedProcess < (int)g_processes.size()) 
                ? g_processes[g_selectedProcess].pid : 0;
            
            g_processes = newProcs;
            g_selectedProcess = -1;
            
            // Try to re-select the same process if it still exists
            if (oldSelectedPid > 0) {
                for (size_t i = 0; i < g_processes.size(); i++) {
                    if (g_processes[i].pid == oldSelectedPid) {
                        g_selectedProcess = (int)i;
                        break;
                    }
                }
            }
            
            g_status = "Auto-scan: " + std::to_string(g_processes.size()) + " process(es) found";
        }
        g_lastScanTime = currentTime;
    }
    
    DrawHeader(width);
    DrawProcessList(width);
    DrawActionButtons(width);
    DrawStatusBar(width);
    
    ImGui::End();
}
