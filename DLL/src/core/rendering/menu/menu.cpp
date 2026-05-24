#include "menu.h"
#include "../../modulehandler/modulehandler.h"
#include "../../managers/friends_manager.h"
#include "../../managers/target_manager.h"
#include "../../java/java.h"
#include "../../sdk/strayCache.h"
#include "../../sdk/net/minecraft/client/Minecraft.h"
#include "../../sdk/net/minecraft/entity/Entity.h"
#include "../../sdk/net/minecraft/world/World.h"
#include "../../utilities/keys.h"
#include "../../utilities/logger.h"
#include "../../utilities/config.h"
#include "../notification_manager.h"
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
        case 4: { // Playerlist: grouped players
            dl->AddCircle(ImVec2(c.x - 5.0f, c.y - 4.0f), 4.5f, color, 24, t);
            dl->AddCircle(ImVec2(c.x + 7.0f, c.y - 5.0f), 3.8f, color, 24, t);
            dl->AddLine(ImVec2(c.x - 14.0f, c.y + 8.0f), ImVec2(c.x + 14.0f, c.y + 8.0f), color, t);
            dl->AddLine(ImVec2(c.x - 10.0f, c.y + 2.0f), ImVec2(c.x + 10.0f, c.y + 2.0f), color, t);
            break;
        }
        case 5: { // Config: sliders/document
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
    static std::string pendingDelete;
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
            NotificationManager::Success("Config saved", name);
        } else {
            status = "Save failed";
            NotificationManager::Error("Config save failed", name);
        }
    }
    ImGui::SameLine();
    bool canLoad = selectedConfig >= 0 && selectedConfig < (int)configs.size();
    ImGui::BeginDisabled(!canLoad);
    if (ImGui::Button("Load", ImVec2(86, 30))) {
        std::string name = configs[selectedConfig].name;
        if (Config::LoadModuleConfig(name)) {
            status = "Loaded " + name;
            NotificationManager::Success("Config loaded", name);
        } else {
            status = "Load failed";
            NotificationManager::Error("Config load failed", name);
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canLoad);
    if (ImGui::Button("Delete", ImVec2(86, 30))) {
        pendingDelete = configs[selectedConfig].name;
        ImGui::OpenPopup("Delete config?");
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
            if (Config::SaveModuleConfig(pendingOverwrite)) {
                status = "Overwritten " + pendingOverwrite;
                NotificationManager::Success("Config overwritten", pendingOverwrite);
            } else {
                status = "Save failed";
                NotificationManager::Error("Config save failed", pendingOverwrite);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(86, 28))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (ImGui::BeginPopupModal("Delete config?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete '%s'?", pendingDelete.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Delete", ImVec2(100, 28))) {
            if (Config::DeleteModuleConfig(pendingDelete)) {
                status = "Deleted " + pendingDelete;
                NotificationManager::Warning("Config deleted", pendingDelete);
            } else {
                status = "Delete failed";
                NotificationManager::Error("Config delete failed", pendingDelete);
            }
            selectedConfig = -1;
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

static std::string FitTextToWidth(ImFont* font, float fontSize, const std::string& text, float maxWidth) {
    if (!font || maxWidth <= 4.0f || text.empty())
        return "";
    if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x <= maxWidth)
        return text;

    const char* suffix = "...";
    float suffixWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, suffix).x;
    if (suffixWidth >= maxWidth)
        return "";

    size_t lo = 0;
    size_t hi = text.size();
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        std::string candidate = text.substr(0, mid);
        float width = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, candidate.c_str()).x + suffixWidth;
        if (width <= maxWidth)
            lo = mid;
        else
            hi = mid - 1;
    }

    while (lo > 0 && (unsigned char)text[lo - 1] < 32)
        --lo;
    return text.substr(0, lo) + suffix;
}

static void DrawClippedText(ImDrawList* dl, ImFont* font, float fontSize, const ImVec2& pos,
                            ImU32 color, const std::string& text, const ImVec4& clipRect) {
    if (!dl || !font || text.empty())
        return;
    dl->AddText(font, fontSize, pos, color, text.c_str(), nullptr, 0.0f, &clipRect);
}

struct PlayerListEntry {
    std::string name;
    double distance;
    bool friendState;
    bool marked;
};

static std::vector<PlayerListEntry> CollectCurrentPlayers() {
    std::vector<PlayerListEntry> players;
    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::entityPlayerClass)
        return players;

    jobject world = Minecraft::GetTheWorld();
    jobject local = Minecraft::GetThePlayer();
    if (!world || !local) {
        if (world) env->DeleteLocalRef(world);
        if (local) env->DeleteLocalRef(local);
        return players;
    }

    jobject list = World::GetLoadedEntityList(world);
    jclass listClass = list ? env->FindClass("java/util/List") : nullptr;
    jmethodID size = listClass ? env->GetMethodID(listClass, "size", "()I") : nullptr;
    jmethodID get = listClass ? env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;") : nullptr;
    if (!list || !size || !get) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (listClass) env->DeleteLocalRef(listClass);
        if (list) env->DeleteLocalRef(list);
        env->DeleteLocalRef(local);
        env->DeleteLocalRef(world);
        return players;
    }

    jint count = env->CallIntMethod(list, size);
    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(list, get, i);
        if (!entity)
            continue;
        bool valid = !env->IsSameObject(entity, local) && env->IsInstanceOf(entity, StrayCache::entityPlayerClass);
        if (valid) {
            std::string name = Entity::GetName(entity);
            if (!name.empty()) {
                PlayerListEntry entry;
                entry.name = name;
                entry.distance = Entity::GetDistanceTo(local, Entity::GetPosX(entity), Entity::GetPosY(entity), Entity::GetPosZ(entity));
                entry.friendState = FriendsManager::IsFriend(name);
                entry.marked = TargetManager::IsMarkedTarget(name);
                players.push_back(entry);
            }
        }
        env->DeleteLocalRef(entity);
    }

    if (listClass) env->DeleteLocalRef(listClass);
    env->DeleteLocalRef(list);
    env->DeleteLocalRef(local);
    env->DeleteLocalRef(world);
    std::sort(players.begin(), players.end(), [](const PlayerListEntry& a, const PlayerListEntry& b) {
        return a.name < b.name;
    });
    return players;
}

static void DrawPlayerListPanel() {
    static std::string status = "Select a player action";
    std::vector<PlayerListEntry> players = CollectCurrentPlayers();

    ImGui::PushFont(GetMeshMenu().nameCheat2);
    ImGui::TextColored(ImColor(155, 231, 183, 255), "Playerlist");
    ImGui::PopFont();
    ImGui::PushFont(GetMeshMenu().smallFont);
    ImGui::TextColored(ImColor(205, 215, 211, 255), "Current world players. Friend state affects nametags and team checks.");
    ImGui::PopFont();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (players.empty()) {
        ImGui::TextColored(ImColor(105, 114, 112, 255), "No players loaded.");
    } else {
        ImGui::BeginChild("##playerlist_rows", ImVec2(0, -34), true);
        for (PlayerListEntry& player : players) {
            ImGui::PushID(player.name.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(player.marked ? ImColor(255, 105, 105, 255) :
                player.friendState ? ImColor(120, 200, 255, 255) : ImColor(230, 238, 235, 255),
                "%s", player.name.c_str());
            ImGui::SameLine(260.0f);
            ImGui::TextColored(ImColor(115, 126, 122, 255), "%.0fm", player.distance);
            ImGui::SameLine(335.0f);
            if (ImGui::Button(player.friendState ? "Unfriend" : "Friend", ImVec2(92, 28))) {
                bool changed = player.friendState ? FriendsManager::Remove(player.name) : FriendsManager::Add(player.name);
                if (changed) {
                    Config::SaveClient();
                    status = (player.friendState ? "Unfriended " : "Friended ") + player.name;
                    if (player.friendState)
                        NotificationManager::Info("Friend removed", player.name + " was removed from friends.");
                    else
                        NotificationManager::Success("Friend added", player.name + " was added to friends.");
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(player.marked ? "Clear Target" : "Mark Target", ImVec2(106, 28))) {
                if (player.marked) {
                    TargetManager::ClearMarkedTarget();
                    status = "Target cleared";
                    NotificationManager::Info("Target cleared", player.name);
                } else {
                    TargetManager::SetMarkedTarget(player.name);
                    status = "Marked target " + player.name;
                    NotificationManager::Warning("Target marked", player.name + " will get extra highlight.");
                }
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    ImGui::PushFont(GetMeshMenu().smallFont);
    ImGui::TextColored(ImColor(110, 122, 118, 255), "%s", status.c_str());
    ImGui::PopFont();
}

static void DrawCustomResizeHandle() {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (!window) return;

    ImVec2 pos = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 minSize(700.0f, 520.0f);
    ImVec2 maxSize(1100.0f, 820.0f);
    ImVec2 handleMin(pos.x + size.x - 18.0f, pos.y + size.y - 18.0f);
    ImVec2 handleMax(pos.x + size.x, pos.y + size.y);

    ImGui::SetCursorScreenPos(handleMin);
    ImGui::InvisibleButton("##mesh_resize_handle", ImVec2(18.0f, 18.0f));
    bool hovered = ImGui::IsItemHovered();
    bool active = ImGui::IsItemActive();
    if (hovered || active)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    if (active) {
        ImVec2 delta = ImGui::GetIO().MouseDelta;
        ImVec2 next((std::max)(minSize.x, (std::min)(maxSize.x, size.x + delta.x)),
                    (std::max)(minSize.y, (std::min)(maxSize.y, size.y + delta.y)));
        ImGui::SetWindowSize(next);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 col = (hovered || active) ? Col(155, 231, 183, 210) : Col(155, 231, 183, 60);
    for (int i = 0; i < 3; ++i) {
        float off = 5.0f + i * 4.0f;
        dl->AddLine(ImVec2(handleMax.x - off, handleMax.y - 3.0f),
            ImVec2(handleMax.x - 3.0f, handleMax.y - off), col, 1.4f);
    }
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
        Tab("5", "Playerlist", 4);
        Tab("6", "Config", 5);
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
        case 4: cat = ModuleCategory::PLAYERLIST; break;
        case 5: cat = ModuleCategory::CONFIG; break;
    }

    // Collect modules for this category
    std::vector<std::shared_ptr<ModuleBase>> catModules;
    for (auto& mod : modules) {
        if (mod->GetCategory() == cat)
            catModules.push_back(mod);
    }

    // Sort modules alphabetically by name (A-Z)
    std::sort(catModules.begin(), catModules.end(),
        [](const std::shared_ptr<ModuleBase>& a, const std::shared_ptr<ModuleBase>& b) {
            return a->GetName() < b->GetName();
        });

    int selectedIndex = -1;
    for (int i = 0; i < (int)catModules.size(); ++i) {
        if (catModules[i]->GetName() == m_selectedModuleName) {
            selectedIndex = i;
            break;
        }
    }

    // ── LEFT PANEL: Module list ──
    ImVec2 winSize = ImGui::GetWindowSize();
    float contentTop = 56.0f;
    float contentBottomPad = 22.0f;
    float listX = 86.0f;
    float settingsX = listX + (std::min)(280.0f, winSize.x * 0.35f);
    float listW = settingsX - listX - 18.0f;
    float settingsW = winSize.x - settingsX - 18.0f;
    float panelH = winSize.y - contentTop - contentBottomPad;

    if (m_activeTab == 4 || m_activeTab == 5) {
        ImGui::SetCursorPos(ImVec2(listX, contentTop));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
        ImGui::BeginChild(m_activeTab == 4 ? "PLAYERLIST_FULL_PANEL" : "CONFIG_FULL_PANEL",
            ImVec2(winSize.x - listX - 18.0f, panelH), true);
        if (m_activeTab == 4)
            DrawPlayerListPanel();
        else
            DrawConfigManagerPanel();
        ImGui::EndChild();
        ImGui::PopStyleVar();
        return;
    }

    ImGui::SetCursorPos(ImVec2(listX, contentTop));
    ImGui::BeginChild("MODULE_LIST", ImVec2(listW, panelH), false, ImGuiWindowFlags_NoScrollbar);
    {
        ImGui::PushFont(generalTable);
        ImGui::SetCursorPosY(8.f);
        
        for (int i = 0; i < (int)catModules.size(); i++)
        {
            auto& mod = catModules[i];
            bool isSelected = (selectedIndex == i);
            bool enabled = mod->IsEnabled();
            
            // Full-width selectable row using InvisibleButton BEFORE drawing visuals
            float rowHeight = 44.0f;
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
            ImVec2 keyMin(rowStart.x + rowWidth - 78.0f, rowStart.y + 11.0f);
            ImVec2 keyMax(rowStart.x + rowWidth - 24.0f, rowStart.y + 32.0f);
            keyClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(keyMin, keyMax);

            if ((rowClicked || rowRightClicked) && !keyClicked) {
                m_selectedModuleName = mod->GetName();
                selectedIndex = i;
                if (rowClicked) {
                    mod->Toggle();
                }
            }
            if (rowMiddleClicked) {
                bindingModule = mod.get();
                m_selectedModuleName = mod->GetName();
                selectedIndex = i;
            }

            ImGui::SetCursorScreenPos(ImVec2(rowStart.x + 10, rowStart.y + 12));
            if (PremiumToggle(("##mod_toggle_" + mod->GetName()).c_str(), &enabled, 0.82f)) {
                mod->SetEnabled(enabled);
                m_selectedModuleName = mod->GetName();
                selectedIndex = i;
            }

            float textX = rowStart.x + 52.0f;
            float textRight = keyMin.x - 10.0f;
            float textW = (std::max)(24.0f, textRight - textX);
            ImVec4 textClip(textX, rowStart.y + 3.0f, textRight, rowStart.y + rowHeight - 3.0f);
            std::string nameText = FitTextToWidth(generalTable, 14.0f, mod->GetName(), textW);
            std::string descText = FitTextToWidth(smallFont, 12.0f, mod->GetDescription(), textW);
            DrawClippedText(dl, generalTable, 14.0f, ImVec2(textX, rowStart.y + 7.0f),
                enabled ? Col(242, 252, 246) : Col(180, 186, 185), nameText, textClip);
            DrawClippedText(dl, smallFont, 12.0f, ImVec2(textX, rowStart.y + 25.0f),
                Col(105, 114, 112, isSelected ? 210 : 160), descText, textClip);

            bool bindingThis = bindingModule == mod.get();
            dl->AddRectFilled(keyMin, keyMax, bindingThis ? Col(73, 120, 93, 235) : Col(22, 25, 28, 235), 5.0f);
            dl->AddRect(keyMin, keyMax, bindingThis ? Col(155, 231, 183, 190) : Col(76, 84, 90, 160), 5.0f);
            const char* keyText = bindingThis ? "..." : KeyName(mod->GetKeybind());
            ImVec2 keyTextSize = ImGui::CalcTextSize(keyText);
            if (keyTextSize.x > (keyMax.x - keyMin.x - 8.0f)) {
                keyText = mod->GetKeybind() ? "Key" : "[]";
                keyTextSize = ImGui::CalcTextSize(keyText);
            }
            dl->AddText(ImVec2(keyMin.x + (keyMax.x - keyMin.x - keyTextSize.x) * 0.5f, keyMin.y + 3.0f),
                bindingThis ? Col(235, 255, 244) : Col(150, 160, 158), keyText);
            if (keyClicked) {
                bindingModule = mod.get();
                m_selectedModuleName = mod->GetName();
                selectedIndex = i;
            }
            
            // Draw settings indicator on the right side
            if (mod->HasSettings()) {
                ImVec2 arrowPos(rowStart.x + rowWidth - 15, rowStart.y + 13);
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
            bindingModule->SetKeybind(0);
            Config::SaveClient();
            bindingModule = nullptr;
        } else if (key == VK_BACK || key == VK_DELETE) {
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
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(34, 22));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::BeginChild("SETTINGS_PANEL", ImVec2(settingsW, panelH), true);
    {
        ImGui::PushFont(generalTable);
        ImGui::SetCursorPosY(8.f);
        
        if (selectedIndex >= 0 && selectedIndex < (int)catModules.size())
        {
            auto& mod = catModules[selectedIndex];
            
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
                float itemWidth = (std::min)(460.0f, ImGui::GetContentRegionAvail().x * 0.72f);
                ImGui::PushItemWidth(itemWidth);
                mod->DrawSettings();
                ImGui::PopItemWidth();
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
    ImGui::PopStyleVar(2);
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
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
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
        DrawCustomResizeHandle();
    }
    ImGui::End();
}

// ─── Global access for UIRendering ────────────────────────────────────────────
Menu& GetMeshMenu() { return g_menu; }
