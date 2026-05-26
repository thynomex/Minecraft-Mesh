#include "window.h"
#include "imgui.h"
#include "backends/imgui_impl_dx9.h"
#include "backends/imgui_impl_win32.h"
#include "../menu/menu.h"
#include <windowsx.h>

bool Window::s_dragging = false;

static void SetupPremiumTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;
    
    colors[ImGuiCol_WindowBg]           = ImVec4(0.050f, 0.055f, 0.055f, 1.00f);
    colors[ImGuiCol_ChildBg]            = ImVec4(0.120f, 0.120f, 0.115f, 1.00f);
    colors[ImGuiCol_PopupBg]            = ImVec4(0.120f, 0.120f, 0.115f, 0.98f);
    colors[ImGuiCol_Border]             = ImVec4(0.280f, 0.280f, 0.255f, 1.00f);
    colors[ImGuiCol_BorderShadow]       = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    
    colors[ImGuiCol_Text]               = ImVec4(0.86f, 0.86f, 0.82f, 1.00f);
    colors[ImGuiCol_TextDisabled]       = ImVec4(0.48f, 0.48f, 0.45f, 1.00f);
    
    colors[ImGuiCol_Header]             = ImVec4(0.28f, 0.62f, 0.45f, 0.34f);
    colors[ImGuiCol_HeaderHovered]      = ImVec4(0.40f, 0.76f, 0.55f, 0.48f);
    colors[ImGuiCol_HeaderActive]       = ImVec4(0.72f, 0.58f, 0.28f, 0.62f);
    
    colors[ImGuiCol_Button]             = ImVec4(0.120f, 0.120f, 0.115f, 1.00f);
    colors[ImGuiCol_ButtonHovered]      = ImVec4(0.180f, 0.180f, 0.170f, 1.00f);
    colors[ImGuiCol_ButtonActive]       = ImVec4(0.090f, 0.090f, 0.085f, 1.00f);
    
    colors[ImGuiCol_FrameBg]            = ImVec4(0.080f, 0.100f, 0.108f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]     = ImVec4(0.105f, 0.135f, 0.138f, 1.00f);
    colors[ImGuiCol_FrameBgActive]      = ImVec4(0.130f, 0.165f, 0.165f, 1.00f);
    
    colors[ImGuiCol_ScrollbarBg]        = ImVec4(0.045f, 0.055f, 0.062f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab]      = ImVec4(0.20f, 0.27f, 0.27f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered]= ImVec4(0.28f, 0.37f, 0.35f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.36f, 0.47f, 0.42f, 1.00f);
    
    colors[ImGuiCol_Separator]          = ImVec4(0.16f, 0.22f, 0.21f, 0.70f);
    colors[ImGuiCol_SeparatorHovered]   = ImVec4(0.24f, 0.32f, 0.30f, 0.90f);
    colors[ImGuiCol_SeparatorActive]    = ImVec4(0.35f, 0.45f, 0.39f, 1.00f);
    
    // Style tweaks
    style.WindowRounding = 0.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 0.0f;
    
    style.WindowPadding = ImVec2(12, 12);
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(10, 8);
    style.ItemInnerSpacing = ImVec2(8, 6);
    
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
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
    
    const int windowW = 712;
    const int windowH = 550;
    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    const int windowX = (screenW - windowW) / 2;
    const int windowY = (screenH - windowH) / 2;

    m_hwnd = CreateWindowW(wc.lpszClassName, L"MeshClient Injector",
        WS_POPUP, windowX, windowY, windowW, windowH, nullptr, nullptr, wc.hInstance, this);
    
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
            d3dpp.Windowed = TRUE;
            d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
            d3dpp.BackBufferFormat = D3DFMT_UNKNOWN;
            d3dpp.EnableAutoDepthStencil = TRUE;
            d3dpp.AutoDepthStencilFormat = D3DFMT_D16;
            d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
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
                // Top header is the drag area.
                if (pt.y < 46 && pt.x < rc.right - 48)
                    return HTCAPTION;
            }
            return hit;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
