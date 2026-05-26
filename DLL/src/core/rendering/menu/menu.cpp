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
#include "../../modulehandler/modules/visuals/gui/gui.h"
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

static float g_menuScale = 1.0f;

static float S(float value) {
    return value * g_menuScale;
}

struct GuiRuntimeSettings {
    bool blurBackground = false;
    bool dimTint = false;
    float scale = 1.0f;
};

static GuiRuntimeSettings GetGuiRuntimeSettings() {
    GuiRuntimeSettings result;
    for (auto& module : ModuleManager::GetModules()) {
        if (!module || module->GetName() != "GUI")
            continue;
        GuiModule* gui = dynamic_cast<GuiModule*>(module.get());
        if (!gui)
            break;
        result.blurBackground = gui->m_blurBackground;
        result.dimTint = gui->m_dimTint;
        result.scale = std::clamp(gui->m_scale, 0.85f, 1.15f);
        break;
    }
    return result;
}

static void DrawDimTintOverlay() {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, Col(3, 6, 7, 118));
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), io.DisplaySize,
        Col(155, 231, 183, 16), Col(155, 231, 183, 3),
        Col(0, 0, 0, 42), Col(0, 0, 0, 58));
}

static void RenderFramebufferBlur() {
    using GLGenFramebuffersFn = void (APIENTRY*)(GLsizei, GLuint*);
    using GLBindFramebufferFn = void (APIENTRY*)(GLenum, GLuint);
    using GLFramebufferTexture2DFn = void (APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
    using GLCheckFramebufferStatusFn = GLenum(APIENTRY*)(GLenum);

    static GLGenFramebuffersFn pglGenFramebuffers = nullptr;
    static GLBindFramebufferFn pglBindFramebuffer = nullptr;
    static GLFramebufferTexture2DFn pglFramebufferTexture2D = nullptr;
    static GLCheckFramebufferStatusFn pglCheckFramebufferStatus = nullptr;
    static bool resolved = false;
    if (!resolved) {
        resolved = true;
        pglGenFramebuffers = reinterpret_cast<GLGenFramebuffersFn>(wglGetProcAddress("glGenFramebuffers"));
        pglBindFramebuffer = reinterpret_cast<GLBindFramebufferFn>(wglGetProcAddress("glBindFramebuffer"));
        pglFramebufferTexture2D = reinterpret_cast<GLFramebufferTexture2DFn>(wglGetProcAddress("glFramebufferTexture2D"));
        pglCheckFramebufferStatus = reinterpret_cast<GLCheckFramebufferStatusFn>(wglGetProcAddress("glCheckFramebufferStatus"));
        if (!pglGenFramebuffers || !pglBindFramebuffer || !pglFramebufferTexture2D || !pglCheckFramebufferStatus) {
            pglGenFramebuffers = reinterpret_cast<GLGenFramebuffersFn>(wglGetProcAddress("glGenFramebuffersEXT"));
            pglBindFramebuffer = reinterpret_cast<GLBindFramebufferFn>(wglGetProcAddress("glBindFramebufferEXT"));
            pglFramebufferTexture2D = reinterpret_cast<GLFramebufferTexture2DFn>(wglGetProcAddress("glFramebufferTexture2DEXT"));
            pglCheckFramebufferStatus = reinterpret_cast<GLCheckFramebufferStatusFn>(wglGetProcAddress("glCheckFramebufferStatusEXT"));
        }
    }
    if (!pglGenFramebuffers || !pglBindFramebuffer || !pglFramebufferTexture2D || !pglCheckFramebufferStatus)
        return;

    GLint viewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, viewport);
    int w = viewport[2];
    int h = viewport[3];
    if (w <= 0 || h <= 0)
        return;

    constexpr GLenum GL_FRAMEBUFFER_MESH = 0x8D40;
    constexpr GLenum GL_COLOR_ATTACHMENT0_MESH = 0x8CE0;
    constexpr GLenum GL_FRAMEBUFFER_COMPLETE_MESH = 0x8CD5;

    struct BlurState {
        GLuint scene = 0;
        GLuint down = 0;
        GLuint ping = 0;
        GLuint pong = 0;
        GLuint fbo = 0;
        int sceneW = 0;
        int sceneH = 0;
        int blurW = 0;
        int blurH = 0;
        bool valid = false;
    };
    static BlurState state;

    auto setupTexture = [](GLuint tex, int tw, int th) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, tw, th, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    };

    if (!state.scene)
        glGenTextures(1, &state.scene);
    if (!state.down)
        glGenTextures(1, &state.down);
    if (!state.ping)
        glGenTextures(1, &state.ping);
    if (!state.pong)
        glGenTextures(1, &state.pong);
    if (!state.fbo)
        pglGenFramebuffers(1, &state.fbo);

    int blurW = (std::max)(1, w / 4);
    int blurH = (std::max)(1, h / 4);
    if (state.sceneW != w || state.sceneH != h || state.blurW != blurW || state.blurH != blurH) {
        state.sceneW = w;
        state.sceneH = h;
        state.blurW = blurW;
        state.blurH = blurH;
        setupTexture(state.scene, w, h);
        setupTexture(state.down, blurW, blurH);
        setupTexture(state.ping, blurW, blurH);
        setupTexture(state.pong, blurW, blurH);
    }

    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT | GL_TRANSFORM_BIT | GL_VIEWPORT_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);

    glBindTexture(GL_TEXTURE_2D, state.scene);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], w, h);

    auto begin2D = [](int tw, int th) {
        glViewport(0, 0, tw, th);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0.0, tw, th, 0.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
    };

    auto end2D = []() {
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
    };

    auto drawTexturedQuad = [](float tw, float th, float ox, float oy) {
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 1.0f); glVertex2f(ox, oy);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(tw + ox, oy);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(tw + ox, th + oy);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(ox, th + oy);
        glEnd();
    };

    auto renderToTexture = [&](GLuint target, GLuint source, int tw, int th, bool horizontal) {
        pglBindFramebuffer(GL_FRAMEBUFFER_MESH, state.fbo);
        pglFramebufferTexture2D(GL_FRAMEBUFFER_MESH, GL_COLOR_ATTACHMENT0_MESH, GL_TEXTURE_2D, target, 0);
        if (pglCheckFramebufferStatus(GL_FRAMEBUFFER_MESH) != GL_FRAMEBUFFER_COMPLETE_MESH) {
            pglBindFramebuffer(GL_FRAMEBUFFER_MESH, 0);
            return false;
        }
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        begin2D(tw, th);
        glBindTexture(GL_TEXTURE_2D, source);
        glColor4f(1.0f, 1.0f, 1.0f, horizontal ? 0.18f : 0.20f);
        const float offsets[] = { -3.5f, -2.0f, -0.75f, 0.0f, 0.75f, 2.0f, 3.5f };
        const float weights[] = { 0.06f, 0.11f, 0.18f, 0.30f, 0.18f, 0.11f, 0.06f };
        for (int i = 0; i < 7; ++i) {
            glColor4f(1.0f, 1.0f, 1.0f, weights[i]);
            float ox = horizontal ? offsets[i] : 0.0f;
            float oy = horizontal ? 0.0f : offsets[i];
            drawTexturedQuad((float)tw, (float)th, ox, oy);
        }
        end2D();
        pglBindFramebuffer(GL_FRAMEBUFFER_MESH, 0);
        return true;
    };

    pglBindFramebuffer(GL_FRAMEBUFFER_MESH, state.fbo);
    pglFramebufferTexture2D(GL_FRAMEBUFFER_MESH, GL_COLOR_ATTACHMENT0_MESH, GL_TEXTURE_2D, state.down, 0);
    if (pglCheckFramebufferStatus(GL_FRAMEBUFFER_MESH) != GL_FRAMEBUFFER_COMPLETE_MESH) {
        pglBindFramebuffer(GL_FRAMEBUFFER_MESH, 0);
        glPopAttrib();
        return;
    }
    glClear(GL_COLOR_BUFFER_BIT);
    begin2D(blurW, blurH);
    glBindTexture(GL_TEXTURE_2D, state.scene);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    drawTexturedQuad((float)blurW, (float)blurH, 0.0f, 0.0f);
    end2D();
    pglBindFramebuffer(GL_FRAMEBUFFER_MESH, 0);

    if (!renderToTexture(state.ping, state.down, blurW, blurH, true) ||
        !renderToTexture(state.pong, state.ping, blurW, blurH, false)) {
        glPopAttrib();
        return;
    }

    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, w, h, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glBindTexture(GL_TEXTURE_2D, state.pong);
    glColor4f(1.0f, 1.0f, 1.0f, 0.96f);
    drawTexturedQuad((float)w, (float)h, 0.0f, 0.0f);

    glColor4f(0.025f, 0.035f, 0.035f, 0.08f);
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glVertex2f(0.0f, 0.0f);
    glVertex2f((float)w, 0.0f);
    glVertex2f((float)w, (float)h);
    glVertex2f(0.0f, (float)h);
    glEnd();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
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
    const float s = S(15.0f);
    const float t = S(1.7f);

    switch (id) {
        case 0: { // Combat: crosshair
            dl->AddCircle(c, S(8.0f), color, 36, t);
            dl->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x - S(6.0f), c.y), color, t);
            dl->AddLine(ImVec2(c.x + S(6.0f), c.y), ImVec2(c.x + s, c.y), color, t);
            dl->AddLine(ImVec2(c.x, c.y - s), ImVec2(c.x, c.y - S(6.0f)), color, t);
            dl->AddLine(ImVec2(c.x, c.y + S(6.0f)), ImVec2(c.x, c.y + s), color, t);
            dl->AddCircleFilled(c, S(2.2f), color, 18);
            break;
        }
        case 1: { // Movement: directional arrow
            dl->AddLine(ImVec2(c.x - S(11.0f), c.y + S(8.0f)), ImVec2(c.x + S(8.0f), c.y - S(11.0f)), color, t + S(0.2f));
            dl->AddLine(ImVec2(c.x + S(8.0f), c.y - S(11.0f)), ImVec2(c.x + S(7.0f), c.y + S(2.0f)), color, t + S(0.2f));
            dl->AddLine(ImVec2(c.x + S(8.0f), c.y - S(11.0f)), ImVec2(c.x - S(5.0f), c.y - S(10.0f)), color, t + S(0.2f));
            dl->AddLine(ImVec2(c.x - S(8.0f), c.y + S(11.0f)), ImVec2(c.x + S(10.0f), c.y + S(11.0f)), Col(255, 255, 255, 42), S(1.0f));
            break;
        }
        case 2: { // Visuals: eye with shine
            dl->AddBezierCubic(ImVec2(c.x - S(14.0f), c.y), ImVec2(c.x - S(7.0f), c.y - S(9.0f)),
                               ImVec2(c.x + S(7.0f), c.y - S(9.0f)), ImVec2(c.x + S(14.0f), c.y), color, t, 20);
            dl->AddBezierCubic(ImVec2(c.x - S(14.0f), c.y), ImVec2(c.x - S(7.0f), c.y + S(9.0f)),
                               ImVec2(c.x + S(7.0f), c.y + S(9.0f)), ImVec2(c.x + S(14.0f), c.y), color, t, 20);
            dl->AddCircle(c, S(5.0f), color, 24, t);
            dl->AddCircleFilled(ImVec2(c.x + S(2.0f), c.y - S(2.0f)), S(1.8f), Col(255, 255, 255, 220), 12);
            break;
        }
        case 3: { // Misc: gear
            for (int i = 0; i < 8; ++i) {
                float a = (float)i * (PI * 0.25f);
                ImVec2 p1(c.x + cosf(a) * S(9.0f), c.y + sinf(a) * S(9.0f));
                ImVec2 p2(c.x + cosf(a) * S(13.0f), c.y + sinf(a) * S(13.0f));
                dl->AddLine(p1, p2, color, t);
            }
            dl->AddCircle(c, S(9.0f), color, 32, t);
            dl->AddCircle(c, S(3.2f), color, 20, t);
            break;
        }
        case 4: { // Playerlist: grouped players
            dl->AddCircle(ImVec2(c.x - S(5.0f), c.y - S(4.0f)), S(4.5f), color, 24, t);
            dl->AddCircle(ImVec2(c.x + S(7.0f), c.y - S(5.0f)), S(3.8f), color, 24, t);
            dl->AddLine(ImVec2(c.x - S(14.0f), c.y + S(8.0f)), ImVec2(c.x + S(14.0f), c.y + S(8.0f)), color, t);
            dl->AddLine(ImVec2(c.x - S(10.0f), c.y + S(2.0f)), ImVec2(c.x + S(10.0f), c.y + S(2.0f)), color, t);
            break;
        }
        case 5: { // Config: sliders/document
            dl->AddRect(ImVec2(c.x - S(10.0f), c.y - S(12.0f)), ImVec2(c.x + S(10.0f), c.y + S(12.0f)), color, S(3.0f), 0, t);
            dl->AddLine(ImVec2(c.x - S(5.0f), c.y - S(4.0f)), ImVec2(c.x + S(5.0f), c.y - S(4.0f)), color, t);
            dl->AddCircleFilled(ImVec2(c.x - S(2.0f), c.y - S(4.0f)), S(2.0f), color, 12);
            dl->AddLine(ImVec2(c.x - S(5.0f), c.y + S(5.0f)), ImVec2(c.x + S(5.0f), c.y + S(5.0f)), color, t);
            dl->AddCircleFilled(ImVec2(c.x + S(3.0f), c.y + S(5.0f)), S(2.0f), color, 12);
            break;
        }
        default:
            dl->AddCircle(c, S(5.0f), color, 20, t);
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
    if (PremiumToggle("##server_filter", &filterValue, 0.82f * g_menuScale)) {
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
    ImGui::BeginChild("##config_list", ImVec2(0, S(150.0f)), true);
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
    if (ImGui::Button("Save", ImVec2(S(86.0f), S(30.0f)))) {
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
    if (ImGui::Button("Load", ImVec2(S(86.0f), S(30.0f)))) {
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
    if (ImGui::Button("Delete", ImVec2(S(86.0f), S(30.0f)))) {
        pendingDelete = configs[selectedConfig].name;
        ImGui::OpenPopup("Delete config?");
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("New Name", ImVec2(S(96.0f), S(30.0f)))) {
        strcpy_s(configName, "new-config");
        selectedConfig = -1;
    }

    if (ImGui::BeginPopupModal("Overwrite config?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Overwrite '%s'?", pendingOverwrite.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Overwrite", ImVec2(S(100.0f), S(28.0f)))) {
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
        if (ImGui::Button("Delete", ImVec2(S(100.0f), S(28.0f)))) {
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
        if (ImGui::Button("Cancel", ImVec2(S(86.0f), S(28.0f)))) {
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
        ImGui::BeginChild("##playerlist_rows", ImVec2(0, -S(34.0f)), true);
        for (PlayerListEntry& player : players) {
            ImGui::PushID(player.name.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(player.marked ? ImColor(255, 105, 105, 255) :
                player.friendState ? ImColor(120, 200, 255, 255) : ImColor(230, 238, 235, 255),
                "%s", player.name.c_str());
            ImGui::SameLine(S(260.0f));
            ImGui::TextColored(ImColor(115, 126, 122, 255), "%.0fm", player.distance);
            ImGui::SameLine(S(335.0f));
            if (ImGui::Button(player.friendState ? "Unfriend" : "Friend", ImVec2(S(92.0f), S(28.0f)))) {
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
            if (ImGui::Button(player.marked ? "Clear Target" : "Mark Target", ImVec2(S(106.0f), S(28.0f)))) {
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

static void DrawCustomResizeHandle(float scale) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (!window) return;

    ImVec2 pos = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 minSize(700.0f * scale, 520.0f * scale);
    ImVec2 maxSize(1100.0f * scale, 820.0f * scale);
    float handleSize = 18.0f * scale;
    ImVec2 handleMin(pos.x + size.x - handleSize, pos.y + size.y - handleSize);
    ImVec2 handleMax(pos.x + size.x, pos.y + size.y);

    ImGui::SetCursorScreenPos(handleMin);
    ImGui::InvisibleButton("##mesh_resize_handle", ImVec2(handleSize, handleSize));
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
        float off = (5.0f + i * 4.0f) * scale;
        float pad = 3.0f * scale;
        dl->AddLine(ImVec2(handleMax.x - off, handleMax.y - pad),
            ImVec2(handleMax.x - pad, handleMax.y - off), col, 1.4f * scale);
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
    ImVec2 size(S(48.0f), S(48.0f));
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

    ImVec2 tabMin(pos.x + S(4.0f), pos.y + S(3.0f));
    ImVec2 tabMax(pos.x + size.x - S(4.0f), pos.y + size.y - S(3.0f));
    dl->AddRectFilled(tabMin, tabMax, bg, S(6.0f));
    if (active || hovered)
        dl->AddRect(tabMin, tabMax, border, S(6.0f), 0, S(1.0f));

    ImVec2 iconCenter(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
    if (active)
        dl->AddRectFilled(ImVec2(tabMin.x, tabMin.y + S(10.0f)), ImVec2(tabMin.x + S(2.0f), tabMax.y - S(10.0f)), accent, S(2.0f));
    DrawCategoryIcon(dl, iconCenter, _id, text);
    ImGui::SetCursorPos(ImVec2(local.x, local.y + size.y + S(10.0f)));
}

// ─── Left Sidebar Tabs (Categories) ───────────────────────────────────────────
void Menu::DrawTabs()
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();

    ImGui::SetCursorPos(ImVec2(S(10.0f), S(62.0f)));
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
    float contentTop = S(56.0f);
    float contentBottomPad = S(22.0f);
    float listX = S(86.0f);
    float settingsX = listX + (std::min)(S(280.0f), winSize.x * 0.35f);
    float listW = settingsX - listX - S(18.0f);
    float settingsW = winSize.x - settingsX - S(18.0f);
    float panelH = winSize.y - contentTop - contentBottomPad;

    if (m_activeTab == 4 || m_activeTab == 5) {
        ImGui::SetCursorPos(ImVec2(listX, contentTop));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(16.0f), S(14.0f)));
        ImGui::BeginChild(m_activeTab == 4 ? "PLAYERLIST_FULL_PANEL" : "CONFIG_FULL_PANEL",
            ImVec2(winSize.x - listX - S(18.0f), panelH), true);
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
        ImGui::SetCursorPosY(S(8.0f));
        
        for (int i = 0; i < (int)catModules.size(); i++)
        {
            auto& mod = catModules[i];
            bool isSelected = (selectedIndex == i);
            bool enabled = mod->IsEnabled();
            bool toggleable = mod->IsToggleable();
            
            // Full-width selectable row using InvisibleButton BEFORE drawing visuals
            float rowHeight = S(44.0f);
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
                    Col(31, 48, 41, 235), S(7.0f));
                dl->AddRect(rowStart, ImVec2(rowStart.x + rowWidth, rowStart.y + rowHeight),
                    Col(155, 231, 183, 55), S(7.0f));
                dl->AddRectFilled(rowStart, ImVec2(rowStart.x + S(2.0f), rowStart.y + rowHeight),
                    Col(155, 231, 183, 200), S(2.0f));
            } else if (rowHovered) {
                dl->AddRectFilled(rowStart, ImVec2(rowStart.x + rowWidth, rowStart.y + rowHeight),
                    Col(255, 255, 255, 10), S(7.0f));
            }
            
            // Selection logic: left click selects, right click also selects
            bool keyClicked = false;
            ImVec2 keyMin(rowStart.x + rowWidth - S(78.0f), rowStart.y + S(11.0f));
            ImVec2 keyMax(rowStart.x + rowWidth - S(24.0f), rowStart.y + S(32.0f));
            keyClicked = toggleable && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(keyMin, keyMax);

            if ((rowClicked || rowRightClicked) && !keyClicked) {
                m_selectedModuleName = mod->GetName();
                selectedIndex = i;
                if (rowClicked && toggleable) {
                    mod->Toggle();
                }
            }
            if (rowMiddleClicked && toggleable) {
                bindingModule = mod.get();
                m_selectedModuleName = mod->GetName();
                selectedIndex = i;
            }

            if (toggleable) {
                ImGui::SetCursorScreenPos(ImVec2(rowStart.x + S(10.0f), rowStart.y + S(12.0f)));
                if (PremiumToggle(("##mod_toggle_" + mod->GetName()).c_str(), &enabled, 0.82f * g_menuScale)) {
                    mod->SetEnabled(enabled);
                    m_selectedModuleName = mod->GetName();
                    selectedIndex = i;
                }
            } else {
                ImVec2 liveMin(rowStart.x + S(10.0f), rowStart.y + S(13.0f));
                ImVec2 liveMax(rowStart.x + S(44.0f), rowStart.y + S(31.0f));
                dl->AddRectFilled(liveMin, liveMax, Col(25, 56, 42, 235), S(5.0f));
                dl->AddRect(liveMin, liveMax, Col(155, 231, 183, 110), S(5.0f));
                dl->AddText(smallFont, S(10.0f), ImVec2(liveMin.x + S(6.0f), liveMin.y + S(3.0f)),
                    Col(190, 255, 215, 235), "LIVE");
            }

            float textX = rowStart.x + S(52.0f);
            float textRight = toggleable ? keyMin.x - S(10.0f) : rowStart.x + rowWidth - S(58.0f);
            float textW = (std::max)(S(24.0f), textRight - textX);
            ImVec4 textClip(textX, rowStart.y + S(3.0f), textRight, rowStart.y + rowHeight - S(3.0f));
            std::string nameText = FitTextToWidth(generalTable, S(14.0f), mod->GetName(), textW);
            std::string descText = FitTextToWidth(smallFont, S(12.0f), mod->GetDescription(), textW);
            DrawClippedText(dl, generalTable, S(14.0f), ImVec2(textX, rowStart.y + S(7.0f)),
                (enabled || !toggleable) ? Col(242, 252, 246) : Col(180, 186, 185), nameText, textClip);
            DrawClippedText(dl, smallFont, S(12.0f), ImVec2(textX, rowStart.y + S(25.0f)),
                Col(105, 114, 112, isSelected ? 210 : 160), descText, textClip);

            if (toggleable) {
                bool bindingThis = bindingModule == mod.get();
                dl->AddRectFilled(keyMin, keyMax, bindingThis ? Col(73, 120, 93, 235) : Col(22, 25, 28, 235), S(5.0f));
                dl->AddRect(keyMin, keyMax, bindingThis ? Col(155, 231, 183, 190) : Col(76, 84, 90, 160), S(5.0f));
                const char* keyText = bindingThis ? "..." : KeyName(mod->GetKeybind());
                ImVec2 keyTextSize = ImGui::CalcTextSize(keyText);
                if (keyTextSize.x > (keyMax.x - keyMin.x - S(8.0f))) {
                    keyText = mod->GetKeybind() ? "Key" : "[]";
                    keyTextSize = ImGui::CalcTextSize(keyText);
                }
                dl->AddText(ImVec2(keyMin.x + (keyMax.x - keyMin.x - keyTextSize.x) * 0.5f, keyMin.y + S(3.0f)),
                    bindingThis ? Col(235, 255, 244) : Col(150, 160, 158), keyText);
                if (keyClicked) {
                    bindingModule = mod.get();
                    m_selectedModuleName = mod->GetName();
                    selectedIndex = i;
                }
            }
            
            // Draw settings indicator on the right side
            if (mod->HasSettings()) {
                ImVec2 arrowPos(rowStart.x + rowWidth - S(15.0f), rowStart.y + S(13.0f));
                dl->AddText(arrowPos,
                    Col(155, 231, 183, isSelected ? 210 : 70), ">");
            }
            
            // Move cursor to next row position
            ImGui::SetCursorScreenPos(ImVec2(rowStart.x, rowStart.y + rowHeight + S(7.0f)));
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
    draw_list->AddLine(ImVec2(xy.x + settingsX - S(10.0f), xy.y + S(50.0f)), ImVec2(xy.x + settingsX - S(10.0f), xy.y + winSize.y - S(18.0f)),
        ImColor(35, 42, 40), S(1.0f));

    // ── RIGHT PANEL: Settings for selected module ──
    ImGui::SetCursorPos(ImVec2(settingsX, contentTop));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(34.0f), S(22.0f)));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(6.0f));
    ImGui::BeginChild("SETTINGS_PANEL", ImVec2(settingsW, panelH), true);
    {
        ImGui::PushFont(generalTable);
        ImGui::SetCursorPosY(S(8.0f));
        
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
                float itemWidth = (std::min)(S(560.0f), (std::max)(S(260.0f), ImGui::GetContentRegionAvail().x - S(6.0f)));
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
            ImGui::SetCursorPosY(S(160.0f));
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
        if (m_visible)
            Config::SaveClient();
        m_visible = !m_visible;
        Logger::Info(("Menu toggled: " + std::string(m_visible ? "VISIBLE" : "HIDDEN")).c_str());
    }

    GuiRuntimeSettings gui = GetGuiRuntimeSettings();
    ImGuiIO& io = ImGui::GetIO();
    if (!m_visible)
        return;

    // Initialize textures on first visible frame
    if (!m_texturesInitialized)
        InitTextures();

    // Center menu on screen on first use
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    float visualScale = std::clamp(gui.scale, 0.85f, 1.15f);
    g_menuScale = visualScale;
    
    // Log display size for debugging
    static bool loggedOnce = false;
    if (!loggedOnce && io.DisplaySize.x > 0) {
        Logger::Info(("Display size: " + std::to_string((int)io.DisplaySize.x) + "x" + std::to_string((int)io.DisplaySize.y)).c_str());
        Logger::Info(("Menu center: " + std::to_string((int)center.x) + "," + std::to_string((int)center.y)).c_str());
        loggedOnce = true;
    }

    if (gui.blurBackground)
        RenderFramebufferBlur();
    if (gui.dimTint)
        DrawDimTintOverlay();
    
    ImVec2 minSize(S(700.0f), S(520.0f));
    ImVec2 maxSize(S(1100.0f), S(820.0f));
    ImGui::SetNextWindowSizeConstraints(minSize, maxSize);

    if (std::fabs(visualScale - m_lastGuiScale) > 0.001f) {
        float ratio = visualScale / (m_lastGuiScale <= 0.0f ? 1.0f : m_lastGuiScale);
        ImGui::SetNextWindowSize(ImVec2(m_lastWindowSize.x * ratio, m_lastWindowSize.y * ratio), ImGuiCond_Always);
        m_lastGuiScale = visualScale;
    } else if (m_loadedPlacement) {
        ImGui::SetNextWindowSize(m_lastWindowSize, ImGuiCond_FirstUseEver);
    } else {
        ImGui::SetNextWindowSize(ImVec2(S(760.0f), S(560.0f)), ImGuiCond_FirstUseEver);
    }

    if (m_loadedPlacement && m_lastWindowPos.x >= 0.0f && m_lastWindowPos.y >= 0.0f) {
        ImGui::SetNextWindowPos(m_lastWindowPos, ImGuiCond_FirstUseEver);
    } else {
        ImGui::SetNextWindowPos(center, ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    }

    static bool baseStyleCaptured = false;
    static ImGuiStyle baseStyle;
    ImGuiStyle& style = ImGui::GetStyle();
    if (!baseStyleCaptured) {
        baseStyle = style;
        baseStyleCaptured = true;
    }
    style = baseStyle;
    style.ScaleAllSizes(visualScale);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::Begin("###MeshClientMain", nullptr,
        flags);
    {
        ImGui::SetWindowFontScale(visualScale);
        auto background_list = ImGui::GetBackgroundDrawList();
        auto draw_list = ImGui::GetWindowDrawList();
        ImVec2 xy = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        m_lastWindowPos = xy;
        m_lastWindowSize = ws;

        // Outer glow (simulated shadow via layered rects)
        for (int i = 5; i >= 1; i--)
        {
            int alpha = 10 - i;
            background_list->AddRectFilled(
                ImVec2(xy.x - S((float)i), xy.y - S((float)i)), ImVec2(xy.x + ws.x + S((float)i), xy.y + ws.y + S((float)i)),
                ImColor(92, 231, 171, alpha), S(9.0f), ImDrawFlags_RoundCornersAll);
        }

        // Main background
        draw_list->AddRectFilled(xy, ImVec2(xy.x + ws.x, xy.y + ws.y),
            ImColor(14, 16, 17), S(8.0f), ImDrawFlags_RoundCornersAll);
        draw_list->AddRect(xy, ImVec2(xy.x + ws.x, xy.y + ws.y),
            ImColor(155, 231, 183, 48), S(8.0f), ImDrawFlags_RoundCornersAll, S(1.0f));

        // Left panel
        draw_list->AddRectFilled(xy, ImVec2(xy.x + S(68.0f), xy.y + ws.y),
            ImColor(8, 13, 12), S(8.0f), ImDrawFlags_RoundCornersLeft);

        // Left panel vertical divider
        draw_list->AddLine(ImVec2(xy.x + S(68.0f), xy.y), ImVec2(xy.x + S(68.0f), xy.y + ws.y),
            ImColor(31, 39, 36), S(1.0f));

        // Top horizontal divider
        draw_list->AddLine(ImVec2(xy.x + S(68.0f), xy.y + S(44.0f)), ImVec2(xy.x + ws.x, xy.y + S(44.0f)),
            ImColor(31, 39, 36), S(1.0f));

        // Draw sidebar tabs
        DrawTabs();

        // Logo + Title in top-right area
        if (m_logoTexture) {
            // Draw logo image next to title
            draw_list->AddImage(m_logoTexture,
                ImVec2(xy.x + S(78.0f), xy.y + S(9.0f)), ImVec2(xy.x + S(78.0f + 25.0f), xy.y + S(9.0f + 25.0f)),
                ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255));
        }
        draw_list->AddText(nameCheat, S(18.0f), ImVec2(xy.x + S(112.0f), xy.y + S(13.0f)),
            ImColor(255, 255, 255, 255), "MESH");
        draw_list->AddText(nameCheat2, S(19.0f), ImVec2(xy.x + S(162.0f), xy.y + S(12.0f)),
            ImColor(155, 231, 183, 255), "CLIENT v1.0");

        // Module content
        DrawContent();
        DrawCustomResizeHandle(visualScale);
    }
    ImGui::End();
    style = baseStyle;
}

// ─── Global access for UIRendering ────────────────────────────────────────────
// ─── Persisted menu placement ────────────────────────────────────────────────
nlohmann::json Menu::SavePlacement() const {
    return {
        {"x", m_lastWindowPos.x},
        {"y", m_lastWindowPos.y},
        {"width", m_lastWindowSize.x},
        {"height", m_lastWindowSize.y},
        {"scale", m_lastGuiScale}
    };
}

void Menu::LoadPlacement(const nlohmann::json& data) {
    if (!data.is_object())
        return;
    m_lastWindowPos.x = data.value("x", m_lastWindowPos.x);
    m_lastWindowPos.y = data.value("y", m_lastWindowPos.y);
    m_lastWindowSize.x = data.value("width", m_lastWindowSize.x);
    m_lastWindowSize.y = data.value("height", m_lastWindowSize.y);
    m_lastGuiScale = std::clamp(data.value("scale", m_lastGuiScale), 0.85f, 1.15f);
    if (m_lastWindowSize.x > 0.0f && m_lastWindowSize.y > 0.0f)
        m_loadedPlacement = true;
}

Menu& GetMeshMenu() { return g_menu; }
