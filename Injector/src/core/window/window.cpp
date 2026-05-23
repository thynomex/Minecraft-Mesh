#include "window.h"
#include "imgui.h"
#include "backends/imgui_impl_dx9.h"
#include "backends/imgui_impl_win32.h"
#include "../menu/menu.h"
#include <windowsx.h>

bool Window::s_dragging = false;

// Custom dark premium theme
static void SetupPremiumTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;
    
    // Dark background palette
    colors[ImGuiCol_WindowBg]           = ImVec4(0.08f, 0.08f, 0.10f, 1.00f);
    colors[ImGuiCol_ChildBg]            = ImVec4(0.10f, 0.10f, 0.12f, 1.00f);
    colors[ImGuiCol_PopupBg]            = ImVec4(0.12f, 0.12f, 0.15f, 0.98f);
    colors[ImGuiCol_Border]             = ImVec4(0.20f, 0.20f, 0.25f, 0.50f);
    colors[ImGuiCol_BorderShadow]       = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    
    // Text
    colors[ImGuiCol_Text]               = ImVec4(0.95f, 0.95f, 0.97f, 1.00f);
    colors[ImGuiCol_TextDisabled]       = ImVec4(0.50f, 0.50f, 0.55f, 1.00f);
    
    // Headers & buttons - Mesh mint accent
    colors[ImGuiCol_Header]             = ImVec4(0.31f, 0.68f, 0.49f, 0.28f);
    colors[ImGuiCol_HeaderHovered]      = ImVec4(0.44f, 0.82f, 0.61f, 0.42f);
    colors[ImGuiCol_HeaderActive]       = ImVec4(0.44f, 0.82f, 0.61f, 0.58f);
    
    colors[ImGuiCol_Button]             = ImVec4(0.20f, 0.46f, 0.33f, 0.80f);
    colors[ImGuiCol_ButtonHovered]      = ImVec4(0.30f, 0.64f, 0.45f, 0.92f);
    colors[ImGuiCol_ButtonActive]       = ImVec4(0.16f, 0.38f, 0.28f, 1.00f);
    
    // Frame backgrounds
    colors[ImGuiCol_FrameBg]            = ImVec4(0.12f, 0.12f, 0.15f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]     = ImVec4(0.15f, 0.15f, 0.18f, 1.00f);
    colors[ImGuiCol_FrameBgActive]      = ImVec4(0.18f, 0.18f, 0.22f, 1.00f);
    
    // Scrollbar
    colors[ImGuiCol_ScrollbarBg]        = ImVec4(0.08f, 0.08f, 0.10f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab]      = ImVec4(0.25f, 0.25f, 0.30f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered]= ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.35f, 0.35f, 0.40f, 1.00f);
    
    // Separator
    colors[ImGuiCol_Separator]          = ImVec4(0.20f, 0.20f, 0.25f, 0.50f);
    colors[ImGuiCol_SeparatorHovered]   = ImVec4(0.25f, 0.25f, 0.30f, 0.78f);
    colors[ImGuiCol_SeparatorActive]    = ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
    
    // Style tweaks
    style.WindowRounding = 8.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 4.0f;
    
    style.WindowPadding = ImVec2(12, 12);
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(10, 8);
    style.ItemInnerSpacing = ImVec2(8, 6);
    
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
}

bool Window::Create() {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"MeshInj";
    RegisterClassExW(&wc);
    
    m_hwnd = CreateWindowW(wc.lpszClassName, L"MeshClient Injector", 
        WS_POPUP, 100, 100, 600, 340, nullptr, nullptr, wc.hInstance, this);
    
    if (!m_hwnd) return false;
    
    // Initialize Direct3D
    m_d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!m_d3d) return false;
    
    D3DPRESENT_PARAMETERS d3dpp = {};
    d3dpp.Windowed = TRUE;
    d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    d3dpp.BackBufferFormat = D3DFMT_UNKNOWN;
    d3dpp.EnableAutoDepthStencil = TRUE;
    d3dpp.AutoDepthStencilFormat = D3DFMT_D16;
    d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    
    HRESULT hr = m_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, m_hwnd,
        D3DCREATE_HARDWARE_VERTEXPROCESSING, &d3dpp, &m_d3dDevice);
    
    if (FAILED(hr)) return false;
    
    // Setup ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    
    ImGui::StyleColorsDark();
    SetupPremiumTheme();
    ImGui_ImplWin32_Init(m_hwnd);
    ImGui_ImplDX9_Init(m_d3dDevice);
    
    ShowWindow(m_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(m_hwnd);
    
    return true;
}

void Window::RunLoop() {
    Menu menu;
    
    while (m_running) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) m_running = false;
        }
        
        if (!m_running) break;
        
        ImGui_ImplDX9_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        
        menu.Render();
        
        ImGui::EndFrame();
        m_d3dDevice->SetRenderState(D3DRS_ZENABLE, FALSE);
        m_d3dDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        m_d3dDevice->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        m_d3dDevice->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 
            D3DCOLOR_RGBA(20, 20, 25, 255), 1.0f, 0);
        
        if (m_d3dDevice->BeginScene() >= 0) {
            ImGui::Render();
            ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
            m_d3dDevice->EndScene();
        }
        
        HRESULT result = m_d3dDevice->Present(nullptr, nullptr, nullptr, nullptr);
        if (result == D3DERR_DEVICELOST && m_d3dDevice->TestCooperativeLevel() == D3DERR_DEVICENOTRESET) {
            ImGui_ImplDX9_InvalidateDeviceObjects();
            D3DPRESENT_PARAMETERS d3dpp = {};
            m_d3dDevice->Reset(&d3dpp);
            ImGui_ImplDX9_CreateDeviceObjects();
        }
    }
    
    Shutdown();
}

void Window::Shutdown() {
    ImGui_ImplDX9_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    
    if (m_d3dDevice) { m_d3dDevice->Release(); m_d3dDevice = nullptr; }
    if (m_d3d) { m_d3d->Release(); m_d3d = nullptr; }
    if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    
    UnregisterClassW(L"MeshInj", GetModuleHandle(nullptr));
}

LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
        return true;
    
    switch (msg) {
        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;
        case WM_NCHITTEST: {
            LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
            if (hit == HTCLIENT) {
                POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                ScreenToClient(hwnd, &pt);
                RECT rc;
                GetClientRect(hwnd, &rc);
                // Top 46px is the header drag area
                if (pt.y < 46 && pt.x < rc.right - 40)
                    return HTCAPTION;
            }
            return hit;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
