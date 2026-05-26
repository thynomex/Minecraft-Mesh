#include "menu.h"
#include "imgui.h"
#include "../minecraft/process.h"
#include "../folder/folder.h"
#include "../logger.h"
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static ImU32 Col(int r, int g, int b, int a = 255) {
    return IM_COL32(r, g, b, a);
}

static ImVec4 V4(int r, int g, int b, int a = 255) {
    return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}

static void PushLoadButton(bool enabled = true) {
    if (enabled) {
        ImGui::PushStyleColor(ImGuiCol_Button, V4(31, 31, 31));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V4(43, 43, 43));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, V4(22, 22, 22));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, V4(27, 27, 27, 190));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V4(27, 27, 27, 190));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, V4(27, 27, 27, 190));
    }
}

static void PopButton() {
    ImGui::PopStyleColor(3);
}

static bool OutlinedButton(const char* label, ImVec2 size, bool enabled = true) {
    PushLoadButton(enabled);
    ImGui::PushStyleColor(ImGuiCol_Border, enabled ? V4(67, 67, 62) : V4(47, 47, 43));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(1);
    PopButton();
    return pressed;
}

static std::vector<ProcessInfo> g_processes;
static std::vector<DllFileInfo> g_dlls;
static std::vector<std::string> g_statusLines = {
    "Connected",
    "Welcome back",
    "Waiting for Minecraft"
};
static int g_selectedProcess = -1;
static int g_selectedDll = -1;
static std::string g_selectedDllPath;
static float g_lastScanTime = 0.0f;
static float g_lastDllRefresh = 0.0f;
static bool g_dllListReady = false;

static bool FileExists(const std::string& path) {
    DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

static std::string FullPath(const std::string& path) {
    char full[MAX_PATH] = {};
    DWORD len = GetFullPathNameA(path.c_str(), MAX_PATH, full, nullptr);
    if (len == 0 || len >= MAX_PATH)
        return path;
    return full;
}

static std::string ParentDir(const std::string& path) {
    std::string full = FullPath(path);
    size_t slash = full.find_last_of("\\/");
    if (slash == std::string::npos)
        return "";
    return full.substr(0, slash);
}

static bool IsDllBesideInjector(const std::string& path) {
    std::string selectedDir = ParentDir(path);
    std::string injectorDir = FolderUtils::GetInjectorDir();
    return !selectedDir.empty() && !injectorDir.empty() && _stricmp(selectedDir.c_str(), injectorDir.c_str()) == 0;
}

static std::string ShortText(const std::string& value, size_t maxLen) {
    if (value.length() <= maxLen)
        return value;
    return value.substr(0, maxLen - 3) + "...";
}

static std::string FitTextPixels(std::string value, float maxWidth) {
    if (ImGui::CalcTextSize(value.c_str()).x <= maxWidth)
        return value;

    while (value.length() > 4 && ImGui::CalcTextSize(value.c_str()).x > maxWidth) {
        value.erase(value.end() - 4, value.end());
        value += "...";
    }

    return value;
}

static std::string SizeLabel(unsigned long long bytes) {
    char buffer[32] = {};
    if (bytes >= 1024ULL * 1024ULL) {
        std::snprintf(buffer, sizeof(buffer), "%.1f MB", bytes / 1048576.0);
    } else if (bytes >= 1024ULL) {
        std::snprintf(buffer, sizeof(buffer), "%.0f KB", bytes / 1024.0);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%llu B", bytes);
    }
    return buffer;
}

static void AddStatus(const std::string& message, bool logInfo = true) {
    if (!g_statusLines.empty() && g_statusLines.back() == message)
        return;

    g_statusLines.push_back(message);
    if (g_statusLines.size() > 12)
        g_statusLines.erase(g_statusLines.begin());

    if (logInfo)
        InjectorLog::Info(message);
}

static void RefreshDlls(bool keepSelection, bool announce) {
    std::string oldPath = keepSelection ? g_selectedDllPath : FolderUtils::GetDLLPath();
    g_dlls = FolderUtils::ListDllFiles();
    g_selectedDll = -1;
    g_selectedDllPath.clear();

    for (int i = 0; i < (int)g_dlls.size(); ++i) {
        if (_stricmp(g_dlls[i].path.c_str(), oldPath.c_str()) == 0) {
            g_selectedDll = i;
            break;
        }
    }

    if (g_selectedDll < 0) {
        std::string defaultDll = FolderUtils::GetDLLPath();
        for (int i = 0; i < (int)g_dlls.size(); ++i) {
            if (_stricmp(g_dlls[i].path.c_str(), defaultDll.c_str()) == 0) {
                g_selectedDll = i;
                break;
            }
        }
    }

    if (g_selectedDll < 0 && !g_dlls.empty())
        g_selectedDll = 0;

    if (g_selectedDll >= 0)
        g_selectedDllPath = g_dlls[g_selectedDll].path;

    g_dllListReady = true;

    if (announce)
        AddStatus("DLL folder refreshed: " + std::to_string(g_dlls.size()) + " found");
}

static void RunManualScan() {
    g_processes = ProcessScanner::FindMinecraftProcesses();
    g_selectedProcess = g_processes.size() == 1 ? 0 : -1;
    AddStatus("Scan complete: " + std::to_string(g_processes.size()) + " Minecraft process(es)");
}

void Menu::DrawHeader(float width) {
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float headerH = 46.0f;

    drawList->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + width, p.y + headerH), Col(12, 13, 13));
    drawList->AddLine(ImVec2(p.x, p.y + headerH - 2.0f), ImVec2(p.x + width, p.y + headerH - 2.0f), Col(103, 151, 42), 1.0f);
    drawList->AddLine(ImVec2(p.x, p.y + headerH - 1.0f), ImVec2(p.x + width, p.y + headerH - 1.0f), Col(153, 41, 153), 1.0f);

    ImGui::InvisibleButton("##header_drag", ImVec2(width - 44, headerH));

    ImVec2 logoCenter(p.x + 27, p.y + 23);
    ImVec2 top(logoCenter.x, logoCenter.y - 13.0f);
    ImVec2 left(logoCenter.x - 13.0f, logoCenter.y + 11.0f);
    ImVec2 right(logoCenter.x + 13.0f, logoCenter.y + 11.0f);
    ImVec2 mid(logoCenter.x, logoCenter.y + 3.0f);
    drawList->AddTriangle(top, right, left, Col(124, 223, 168), 1.8f);
    drawList->AddLine(top, mid, Col(205, 245, 220), 1.4f);
    drawList->AddLine(left, mid, Col(124, 223, 168), 1.4f);
    drawList->AddLine(right, mid, Col(124, 223, 168), 1.4f);
    drawList->AddCircleFilled(top, 2.1f, Col(205, 245, 220), 16);
    drawList->AddCircleFilled(left, 2.1f, Col(205, 245, 220), 16);
    drawList->AddCircleFilled(right, 2.1f, Col(205, 245, 220), 16);

    drawList->AddText(ImVec2(p.x + 56, p.y + 10), Col(242, 245, 242), "MESH Injector");
    drawList->AddText(ImVec2(p.x + 56, p.y + 27), Col(147, 154, 148), "Minecraft target / local DLL");

    ImVec2 closeMin(p.x + width - 35, p.y + 9);
    ImVec2 closeMax(p.x + width - 9, p.y + 35);
    bool closeHovered = ImGui::IsMouseHoveringRect(closeMin, closeMax);
    drawList->AddRectFilled(closeMin, closeMax, closeHovered ? Col(170, 64, 70) : Col(34, 39, 41), 4.0f);
    float cx = (closeMin.x + closeMax.x) * 0.5f;
    float cy = (closeMin.y + closeMax.y) * 0.5f;
    drawList->AddLine(ImVec2(cx - 5, cy - 5), ImVec2(cx + 5, cy + 5), Col(245, 247, 246), 2.0f);
    drawList->AddLine(ImVec2(cx + 5, cy - 5), ImVec2(cx - 5, cy + 5), Col(245, 247, 246), 2.0f);

    if (closeHovered && ImGui::IsMouseClicked(0))
        PostQuitMessage(0);

    ImGui::SetCursorPosY(headerH);
}

void Menu::DrawProcessList(float width) {
    ImGui::Dummy(ImVec2(0, 12));
    ImGui::Indent(14);

    const float optionsW = 180.0f;
    const float gap = 12.0f;
    float contentW = width - 28.0f;
    float listW = contentW - optionsW - gap;
    float boxH = 220.0f;

    ImGui::BeginGroup();
    ImGui::TextColored(V4(205, 205, 198), "Minecraft");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V4(31, 31, 30));
    ImGui::PushStyleColor(ImGuiCol_Border, V4(72, 72, 66));
    ImGui::BeginChild("MinecraftList", ImVec2(listW, boxH), true);

    if (g_processes.empty()) {
        ImGui::Dummy(ImVec2(0, 42));
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("No Minecraft process found").x) * 0.5f);
        ImGui::TextColored(V4(154, 154, 148), "No Minecraft process found");
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("Open Minecraft, then press Scan").x) * 0.5f);
        ImGui::TextColored(V4(116, 116, 110), "Open Minecraft, then press Scan");
    } else {
        for (int i = 0; i < (int)g_processes.size(); ++i) {
            bool selected = i == g_selectedProcess;
            ImGui::PushID(i);

            ImDrawList* draw = ImGui::GetWindowDrawList();
            ImVec2 rowMin = ImGui::GetCursorScreenPos();
            float rowW = ImGui::GetContentRegionAvail().x;
            float rowH = 46.0f;
            ImGui::InvisibleButton("##process", ImVec2(rowW, rowH));
            bool hovered = ImGui::IsItemHovered();

            if (ImGui::IsItemClicked()) {
                g_selectedProcess = i;
                selected = true;
                AddStatus("Selected Minecraft process PID " + std::to_string(g_processes[i].pid));
            }

            if (selected || hovered) {
                draw->AddRectFilled(rowMin, ImVec2(rowMin.x + rowW, rowMin.y + rowH),
                    selected ? Col(43, 58, 36) : Col(39, 39, 37), 0.0f);
            }

            std::string title = g_processes[i].windowTitle;
            if (title.empty() || title == "(no window)")
                title = g_processes[i].name;
            title = ShortText(title, 96);

            float textX = rowMin.x + 36.0f;
            float titleMaxW = (std::max)(60.0f, rowMin.x + rowW - textX - 12.0f);
            title = FitTextPixels(title, titleMaxW);

            draw->AddRectFilled(ImVec2(rowMin.x + 10, rowMin.y + 11), ImVec2(rowMin.x + 28, rowMin.y + 35), Col(65, 88, 56), 2.0f);
            draw->AddText(ImVec2(textX, rowMin.y + 8), selected ? Col(151, 231, 83) : Col(218, 218, 210), title.c_str());
            std::string meta = g_processes[i].clientType + "  |  PID " + std::to_string(g_processes[i].pid);
            draw->AddText(ImVec2(textX, rowMin.y + 25), Col(166, 166, 158), meta.c_str());

            ImGui::PopID();
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::EndGroup();

    ImGui::SameLine(0, gap);
    ImGui::BeginGroup();
    ImGui::TextColored(V4(205, 205, 198), "Options");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V4(31, 31, 30));
    ImGui::PushStyleColor(ImGuiCol_Border, V4(72, 72, 66));
    ImGui::BeginChild("Options", ImVec2(optionsW, boxH), true, ImGuiWindowFlags_NoScrollbar);

    bool canInject = (g_selectedProcess >= 0 && g_selectedProcess < (int)g_processes.size());
    bool validDll = !g_selectedDllPath.empty() && FileExists(g_selectedDllPath) && IsDllBesideInjector(g_selectedDllPath);
    bool ready = canInject && validDll;

    if (OutlinedButton("Load", ImVec2(-1, 38), ready)) {
        if (!canInject) {
            AddStatus("Select a Minecraft process first", false);
        } else if (!validDll) {
            AddStatus("Select a DLL from the local folder", false);
        } else {
            InjectorLog::Info("User selected process: " + g_processes[g_selectedProcess].name +
                " [PID: " + std::to_string(g_processes[g_selectedProcess].pid) + "]");
            InjectorLog::Info("Selected DLL: " + g_selectedDllPath);

            AddStatus("Loading " + g_dlls[g_selectedDll].name);
            bool success = ProcessScanner::InjectDLL(g_processes[g_selectedProcess].pid, g_selectedDllPath);
            if (success) {
                AddStatus("Load complete");
                InjectorLog::Success("User injection succeeded");
            } else {
                AddStatus("Load failed", false);
                InjectorLog::Error("User injection failed");
            }
        }
    }

    if (OutlinedButton("Scan", ImVec2(-1, 34)))
        RunManualScan();

    if (OutlinedButton("Exit", ImVec2(-1, 34)))
        PostQuitMessage(0);

    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::EndGroup();

    ImGui::Unindent(14);
}

void Menu::DrawDllSelector(float width) {
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::Indent(14);

    float contentW = width - 28.0f;
    ImGui::TextColored(V4(205, 205, 198), "DLL");
    ImGui::SameLine();
    ImGui::TextColored(V4(132, 132, 126), "same folder as MeshInj.exe");
    ImGui::SameLine(contentW - 76.0f);
    if (OutlinedButton("Refresh", ImVec2(76.0f, 0)))
        RefreshDlls(true, true);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, V4(31, 31, 30));
    ImGui::PushStyleColor(ImGuiCol_Border, V4(72, 72, 66));
    ImGui::BeginChild("DllList", ImVec2(contentW, 150.0f), true);

    if (g_dlls.empty()) {
        ImGui::Dummy(ImVec2(0, 22));
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("No DLLs found beside MeshInj.exe").x) * 0.5f);
        ImGui::TextColored(V4(154, 154, 148), "No DLLs found beside MeshInj.exe");
    } else {
        for (int i = 0; i < (int)g_dlls.size(); ++i) {
            bool selected = i == g_selectedDll;
            ImGui::PushID(i);

            ImDrawList* draw = ImGui::GetWindowDrawList();
            ImVec2 rowMin = ImGui::GetCursorScreenPos();
            float rowW = ImGui::GetContentRegionAvail().x;
            float rowH = 28.0f;
            ImGui::InvisibleButton("##dll", ImVec2(rowW, rowH));
            bool hovered = ImGui::IsItemHovered();

            if (ImGui::IsItemClicked()) {
                g_selectedDll = i;
                g_selectedDllPath = g_dlls[i].path;
                selected = true;
                AddStatus("Selected DLL: " + g_dlls[i].name);
            }

            if (selected || hovered) {
                draw->AddRectFilled(rowMin, ImVec2(rowMin.x + rowW, rowMin.y + rowH),
                    selected ? Col(43, 58, 36) : Col(39, 39, 37), 0.0f);
            }

            draw->AddCircleFilled(ImVec2(rowMin.x + 13, rowMin.y + 14), 4.0f, selected ? Col(151, 231, 83) : Col(120, 120, 112));
            draw->AddText(ImVec2(rowMin.x + 26, rowMin.y + 6), selected ? Col(151, 231, 83) : Col(218, 218, 210),
                ShortText(g_dlls[i].name, 54).c_str());
            std::string size = SizeLabel(g_dlls[i].sizeBytes);
            ImVec2 sizeW = ImGui::CalcTextSize(size.c_str());
            draw->AddText(ImVec2(rowMin.x + rowW - sizeW.x - 10, rowMin.y + 6), Col(166, 166, 158), size.c_str());

            ImGui::PopID();
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::Unindent(14);
}

void Menu::DrawActionButtons(float) {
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
    float currentTime = (float)ImGui::GetTime();

    if (!g_dllListReady || currentTime - g_lastDllRefresh > 4.0f) {
        RefreshDlls(true, false);
        g_lastDllRefresh = currentTime;
    }

    if (currentTime - g_lastScanTime > 3.0f) {
        auto newProcs = ProcessScanner::FindMinecraftProcesses();
        bool changed = newProcs.size() != g_processes.size();
        if (!changed) {
            for (size_t i = 0; i < newProcs.size(); ++i) {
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

            for (size_t i = 0; i < g_processes.size(); ++i) {
                if (g_processes[i].pid == oldSelectedPid) {
                    g_selectedProcess = (int)i;
                    break;
                }
            }

            if (g_selectedProcess < 0 && g_processes.size() == 1)
                g_selectedProcess = 0;

            AddStatus("Detected " + std::to_string(g_processes.size()) + " Minecraft process(es)", false);
        }
        g_lastScanTime = currentTime;
    }

    DrawHeader(width);
    DrawProcessList(width);
    DrawDllSelector(width);

    ImGui::End();
}
