#include "javahook.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "../rendering/menu/menu.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

HWND JavaHook::s_hwnd = nullptr;
WNDPROC JavaHook::s_originalWndProc = nullptr;

void JavaHook::Init(HWND hwnd) {
    s_hwnd = hwnd;
    s_originalWndProc = (WNDPROC)SetWindowLongPtr(hwnd, GWLP_WNDPROC, (LONG_PTR)HookedWndProc);
}

void JavaHook::Shutdown() {
    if (s_hwnd && s_originalWndProc) {
        SetWindowLongPtr(s_hwnd, GWLP_WNDPROC, (LONG_PTR)s_originalWndProc);
    }
}

WNDPROC JavaHook::GetOriginalWndProc() {
    return s_originalWndProc;
}

LRESULT CALLBACK JavaHook::HookedWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // Block all input to Minecraft when menu is visible
    if (GetMeshMenu().IsVisible()) {
        // Always pass to ImGui first
        if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
            return true;
        
        // Block mouse and keyboard messages from reaching Minecraft
        switch (msg) {
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
            case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
            case WM_MBUTTONDBLCLK:
            case WM_MOUSEMOVE:
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL:
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_SYSKEYDOWN:
            case WM_SYSKEYUP:
            case WM_CHAR:
                return 0; // Block message
        }
    }
    
    return CallWindowProc(s_originalWndProc, hwnd, msg, wParam, lParam);
}
