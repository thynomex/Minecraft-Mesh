#include "uirendering.h"
#include "../java/javahook.h"
#include "../java/java.h"
#include "menu/menu.h"
#include "intro/intro.h"
#include "../modulehandler/modulehandler.h"
#include "../utilities/logger.h"
#include "../utilities/config.h"
#include "../utilities/crash_diagnostics.h"
#include "../utilities/math/math.h"
#include "render_performance.h"
#include "notification_manager.h"
#include "../sdk/strayCache.h"
#include "../sdk/sdk.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../sdk/net/minecraft/entity/Entity.h"
#include "render_context.h"
#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_win32.h"
#include "MinHook.h"
#include <Windows.h>
#include <gl/GL.h>
#include <cmath>
#include <exception>
#include <string>

#pragma comment(lib, "opengl32.lib")

typedef BOOL(APIENTRY* wglSwapBuffers_t)(HDC);
wglSwapBuffers_t o_wglSwapBuffers = nullptr;
typedef void(APIENTRY* glOrtho_t)(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble);
glOrtho_t o_glOrtho = nullptr;

static bool g_imguiInitialized = false;
static int g_frameCount = 0;
static HDC g_lastHDC = nullptr;
static bool g_worldRenderedThisFrame = false;

static bool ReadCurrentWorldMatrices(double model[16], double projection[16]) {
    glGetDoublev(GL_MODELVIEW_MATRIX, model);
    glGetDoublev(GL_PROJECTION_MATRIX, projection);
    return fabs(projection[15]) < 0.0001;
}

static RenderFrameContext BuildRenderFrameContext(bool useCurrentWorldMatrices = false) {
    CrashDiagnostics::ScopedPhase phase("render:build-context");
    bool perfDebug = Config::PerformanceDebug();
    double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;
    RenderFrameContext ctx{};
    ctx.tick = GetTickCount();
    ctx.frameId = g_frameCount;
    ctx.env = Java::GetEnv();
    if (!ctx.env) {
        if (perfDebug) RenderPerformance::AddRenderContext(RenderPerformance::NowMs() - startMs, false);
        return ctx;
    }

    ctx.world = Minecraft::GetTheWorld();
    ctx.localPlayer = Minecraft::GetThePlayer();
    if (!ctx.world || !ctx.localPlayer) {
        if (perfDebug) RenderPerformance::AddRenderContext(RenderPerformance::NowMs() - startMs, false);
        return ctx;
    }

    ctx.partialTicks = Minecraft::GetTimer();
    ctx.localX = Entity::GetPosX(ctx.localPlayer);
    ctx.localY = Entity::GetPosY(ctx.localPlayer);
    ctx.localZ = Entity::GetPosZ(ctx.localPlayer);
    ctx.localEyeY = ctx.localY + Entity::GetEyeHeight(ctx.localPlayer);
    ctx.localYaw = Entity::GetRotationYaw(ctx.localPlayer);
    ctx.localPitch = Entity::GetRotationPitch(ctx.localPlayer);

    bool matrices = false;
    if (useCurrentWorldMatrices)
        matrices = ReadCurrentWorldMatrices(ctx.model, ctx.projection);
    if (!matrices)
        matrices = Math::GetWorldRenderMatrices(ctx.model, ctx.projection);
    matrices = matrices && Math::GetRenderOrigin(ctx.originX, ctx.originY, ctx.originZ);
    glGetIntegerv(GL_VIEWPORT, ctx.viewport);
    ctx.valid = matrices && ctx.viewport[2] > 0 && ctx.viewport[3] > 0;
    if (perfDebug) RenderPerformance::AddRenderContext(RenderPerformance::NowMs() - startMs, ctx.valid);
    return ctx;
}

static void CleanupRenderFrameContext(RenderFrameContext& ctx) {
    if (!ctx.env)
        return;
    if (ctx.localPlayer) {
        ctx.env->DeleteLocalRef(ctx.localPlayer);
        ctx.localPlayer = nullptr;
    }
    if (ctx.world) {
        ctx.env->DeleteLocalRef(ctx.world);
        ctx.world = nullptr;
    }
}

void APIENTRY Hooked_glOrtho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar) {
    // Minecraft switches from world rendering into overlay/GUI with z 1000..3000.
    // Capturing just before that gives ESP the real 3D matrices for this frame.
    if (fabs(zNear - 1000.0) < 0.01 && fabs(zFar - 3000.0) < 0.01) {
        Math::CaptureWorldMatrices();
        if (g_imguiInitialized && !g_worldRenderedThisFrame) {
            RenderFrameContext frameContext = BuildRenderFrameContext(true);
            ModuleManager::RenderWorld(frameContext);
            CleanupRenderFrameContext(frameContext);
            g_worldRenderedThisFrame = true;
        }
    }
    o_glOrtho(left, right, bottom, top, zNear, zFar);
}

// Reinitialize ImGui when the OpenGL context changes (fullscreen toggle)
static void ReinitImGui(HWND newHwnd) {
    Logger::Warn("Reinitializing ImGui due to context change...");
    
    if (g_imguiInitialized) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplWin32_Shutdown();
        // Don't destroy context — we'll recreate on same context
    }
    
    UIRendering::g_gameHwnd = newHwnd;
    
    if (!g_imguiInitialized) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    }
    
    // Re-apply theme
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]       = ImVec4(0.08f, 0.08f, 0.10f, 0.95f);
    colors[ImGuiCol_ChildBg]        = ImVec4(0.10f, 0.10f, 0.12f, 1.00f);
    colors[ImGuiCol_Border]         = ImVec4(0.20f, 0.20f, 0.25f, 0.50f);
    colors[ImGuiCol_Text]           = ImVec4(0.95f, 0.95f, 0.97f, 1.00f);
    colors[ImGuiCol_Header]         = ImVec4(0.15f, 0.60f, 0.85f, 0.35f);
    colors[ImGuiCol_HeaderHovered]  = ImVec4(0.15f, 0.60f, 0.85f, 0.55f);
    colors[ImGuiCol_HeaderActive]   = ImVec4(0.15f, 0.60f, 0.85f, 0.75f);
    colors[ImGuiCol_Button]         = ImVec4(0.15f, 0.60f, 0.85f, 0.60f);
    colors[ImGuiCol_ButtonHovered]  = ImVec4(0.15f, 0.60f, 0.85f, 0.85f);
    colors[ImGuiCol_ButtonActive]   = ImVec4(0.10f, 0.50f, 0.75f, 1.00f);
    colors[ImGuiCol_FrameBg]        = ImVec4(0.12f, 0.12f, 0.15f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.15f, 0.18f, 0.18f, 1.00f);
    colors[ImGuiCol_FrameBgActive]  = ImVec4(0.15f, 0.25f, 0.20f, 1.00f);
    colors[ImGuiCol_CheckMark]      = ImVec4(0.61f, 0.91f, 0.72f, 1.00f);
    colors[ImGuiCol_SliderGrab]     = ImVec4(0.61f, 0.91f, 0.72f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.77f, 1.00f, 0.86f, 1.00f);
    colors[ImGuiCol_TitleBg]        = ImVec4(0.06f, 0.06f, 0.08f, 1.00f);
    colors[ImGuiCol_TitleBgActive]  = ImVec4(0.10f, 0.10f, 0.14f, 1.00f);
    colors[ImGuiCol_Tab]            = ImVec4(0.12f, 0.12f, 0.15f, 1.00f);
    colors[ImGuiCol_TabHovered]     = ImVec4(0.15f, 0.60f, 0.85f, 0.60f);
    colors[ImGuiCol_TabActive]      = ImVec4(0.15f, 0.60f, 0.85f, 0.80f);
    
    style.WindowRounding = 6.0f;
    style.ChildRounding = 4.0f;
    style.FrameRounding = 6.0f;
    style.TabRounding = 4.0f;
    style.GrabRounding = 6.0f;
    style.ScrollbarRounding = 8.0f;
    style.ScrollbarSize = 7.0f;
    style.GrabMinSize = 10.0f;
    style.WindowPadding = ImVec2(10, 10);
    style.FramePadding = ImVec2(8, 5);
    style.ItemSpacing = ImVec2(8, 6);
    
    ImGui_ImplWin32_Init(UIRendering::g_gameHwnd);
    ImGui_ImplOpenGL3_Init("#version 130");
    
    // Reload fonts and textures
    GetMeshMenu().LoadFonts();
    GetMeshMenu().m_texturesInitialized = false; // Force texture re-upload
    
    // Re-hook WndProc for new window
    JavaHook::Shutdown();
    JavaHook::Init(UIRendering::g_gameHwnd);
    
    g_imguiInitialized = true;
    Logger::Success("ImGui reinitialized successfully");
}

BOOL APIENTRY Hooked_wglSwapBuffers(HDC hdc) {
    CrashDiagnostics::ScopedPhase phase("render:wglSwapBuffers");
    HWND currentHwnd = WindowFromDC(hdc);
    
    // Detect if the window or DC has changed (fullscreen toggle creates a new window/DC)
    if (currentHwnd && currentHwnd != UIRendering::g_gameHwnd) {
        if (UIRendering::g_gameHwnd) {
            Logger::Info("Window handle changed — likely fullscreen toggle");
        } else {
            Logger::Info("Got Minecraft window via wglSwapBuffers HDC");
        }
        ReinitImGui(currentHwnd);
    }
    
    // Also detect HDC changes (context recreation without window change)
    if (g_imguiInitialized && hdc != g_lastHDC && g_lastHDC != nullptr) {
        // The OpenGL context may have been recreated
        // Check if our ImGui backend is still valid by testing a simple GL call
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        if (viewport[2] == 0 && viewport[3] == 0) {
            Logger::Warn("OpenGL context appears invalid — reinitializing");
            ReinitImGui(currentHwnd ? currentHwnd : UIRendering::g_gameHwnd);
        }
    }
    g_lastHDC = hdc;
    
    if (g_imguiInitialized) {
        g_frameCount++;

        RenderFrameContext frameContext = BuildRenderFrameContext();

        if (!g_worldRenderedThisFrame) {
            ModuleManager::RenderWorld(frameContext);
            g_worldRenderedThisFrame = true;
        }
        
        // Retry getting Minecraft instance using SDK discovery
        if (!StrayCache::mcInstance && g_frameCount % 60 == 0) {
            JNIEnv* env = Java::GetEnv();
            if (env && StrayCache::minecraftClass) {
                jobject mc = SDK::TryGetInstance(env);
                if (mc) {
                    StrayCache::mcInstance = env->NewGlobalRef(mc);
                    env->DeleteLocalRef(mc);
                }
            }
        }
        
        // Control mouse cursor visibility based on menu state
        ImGuiIO& io = ImGui::GetIO();
        bool menuVisible = GetMeshMenu().IsVisible();
        bool minecraftGuiOpen = Minecraft::HasCurrentScreen();
        io.MouseDrawCursor = menuVisible;
        JavaHook::EnsureInstalled(UIRendering::g_gameHwnd);

        static bool lastGameFocusReleased = false;
        if (menuVisible) {
            ClipCursor(nullptr);
            ReleaseCapture();
            if (!lastGameFocusReleased) {
                Minecraft::SetInGameFocus(false);
                lastGameFocusReleased = true;
                Logger::Info("Menu input: released Minecraft mouse focus");
            }
        } else if (minecraftGuiOpen) {
            ClipCursor(nullptr);
            ReleaseCapture();
            if (!lastGameFocusReleased) {
                Minecraft::SetInGameFocus(false);
                lastGameFocusReleased = true;
                Logger::Info("Menu input: released Minecraft mouse focus for Minecraft GUI");
            }
        } else if (lastGameFocusReleased && !minecraftGuiOpen) {
            Minecraft::SetInGameFocus(true);
            lastGameFocusReleased = false;
            Logger::Info("Menu input: restored Minecraft mouse focus");
        }
        
        // Force-show while any GUI is open. Badlion can keep the OS cursor
        // hidden after Mesh releases focus unless we lift the show counter.
        static bool lastCursorState = false;
        bool shouldShowCursor = menuVisible || minecraftGuiOpen;
        if (shouldShowCursor != lastCursorState) {
            CURSORINFO ci = { sizeof(CURSORINFO) };
            if (GetCursorInfo(&ci)) {
                if (shouldShowCursor && !(ci.flags & CURSOR_SHOWING)) {
                    while (ShowCursor(TRUE) < 0);
                }
            }
            lastCursorState = shouldShowCursor;
        }
        
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        
        UIRendering::Render(frameContext);

        ModuleManager::Update();
        
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        CleanupRenderFrameContext(frameContext);
        g_worldRenderedThisFrame = false;
    }
    
    return o_wglSwapBuffers(hdc);
}

void UIRendering::Init() {
    Logger::Info("UIRendering::Init called");
    
    MH_STATUS mhStatus = MH_Initialize();
    Logger::Info(("MinHook init status: " + std::to_string((int)mhStatus)).c_str());
    
    // Wait for opengl32.dll to be loaded
    HMODULE hOpenGL = nullptr;
    for (int i = 0; i < 60; i++) {
        hOpenGL = GetModuleHandleA("opengl32.dll");
        if (hOpenGL) break;
        Sleep(500);
    }
    
    if (!hOpenGL) {
        Logger::Error("opengl32.dll not found after 30 seconds!");
        return;
    }
    Logger::Info("Found opengl32.dll");
    
    LPVOID pWglSwapBuffers = (LPVOID)GetProcAddress(hOpenGL, "wglSwapBuffers");
    LPVOID pGlOrtho = (LPVOID)GetProcAddress(hOpenGL, "glOrtho");
    if (!pWglSwapBuffers) {
        Logger::Error("wglSwapBuffers not found in opengl32.dll!");
        return;
    }
    Logger::Info("Found wglSwapBuffers address");
    
    MH_STATUS createStatus = MH_CreateHook(pWglSwapBuffers, (LPVOID)Hooked_wglSwapBuffers, (LPVOID*)&o_wglSwapBuffers);
    if (createStatus != MH_OK) {
        Logger::Error(("MH_CreateHook failed: " + std::to_string((int)createStatus)).c_str());
        return;
    }
    Logger::Info("Hook created successfully");

    if (pGlOrtho) {
        MH_STATUS orthoStatus = MH_CreateHook(pGlOrtho, (LPVOID)Hooked_glOrtho, (LPVOID*)&o_glOrtho);
        if (orthoStatus == MH_OK)
            Logger::Info("glOrtho hook created for world matrix capture");
        else
            Logger::Warn(("glOrtho hook failed: " + std::to_string((int)orthoStatus)).c_str());
    }
    
    MH_STATUS enableStatus = MH_EnableHook(MH_ALL_HOOKS);
    if (enableStatus != MH_OK) {
        Logger::Error(("MH_EnableHook failed: " + std::to_string((int)enableStatus)).c_str());
        return;
    }
    Logger::Success("wglSwapBuffers hook enabled — waiting for first frame...");
}

void UIRendering::Shutdown() {
    Logger::Info("UIRendering::Shutdown called");
    
    if (g_imguiInitialized) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    
    JavaHook::Shutdown();
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
}

#include "menu/menu.h"

void UIRendering::Render() {
    RenderFrameContext empty{};
    Render(empty);
}

void UIRendering::Render(const RenderFrameContext& context) {
    CrashDiagnostics::ScopedPhase phase("render:overlay");
    // Play intro animation on first inject
    Intro& intro = GetIntroAnim();
    if (!intro.IsDone()) {
        RECT rect;
        HWND hwnd = WindowFromDC(wglGetCurrentDC());
        if (hwnd && GetClientRect(hwnd, &rect)) {
            intro.Render(rect.right - rect.left, rect.bottom - rect.top);
        }
        return; // Don't render menu/modules during intro
    }
    
    GetMeshMenu().Render();
    
    // Call OnRender for all enabled overlay modules.
    auto& modules = ModuleManager::GetModules();
    bool perfDebug = Config::PerformanceDebug();
    for (auto& mod : modules) {
        if (mod->IsEnabled()) {
            CrashDiagnostics::ScopedModule moduleScope(mod->GetName().c_str());
            double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;
            try {
                mod->OnRender(context);
            } catch (const std::exception& ex) {
                Logger::Error((std::string("Module overlay exception in ") + mod->GetName() + ": " + ex.what()).c_str());
                mod->SetEnabled(false);
            } catch (...) {
                Logger::Error((std::string("Unknown module overlay exception in ") + mod->GetName()).c_str());
                mod->SetEnabled(false);
            }
            if (perfDebug)
                RenderPerformance::AddModuleRender(mod->GetName().c_str(), RenderPerformance::NowMs() - startMs, false);
        }
    }
    NotificationManager::Render();
    RenderPerformance::LogIfDue();
}
