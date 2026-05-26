#include "javahook.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "../managers/silent_attack_manager.h"
#include "../rendering/menu/menu.h"
#include "../utilities/logger.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

HWND JavaHook::s_hwnd = nullptr;
WNDPROC JavaHook::s_originalWndProc = nullptr;

void JavaHook::Init(HWND hwnd) {
    if (!hwnd)
        return;
    if (s_hwnd == hwnd && (WNDPROC)GetWindowLongPtr(hwnd, GWLP_WNDPROC) == HookedWndProc)
        return;
    if (s_hwnd && s_hwnd != hwnd)
        Shutdown();

    s_hwnd = hwnd;
    WNDPROC current = (WNDPROC)GetWindowLongPtr(hwnd, GWLP_WNDPROC);
    if (current == HookedWndProc)
        return;

    s_originalWndProc = (WNDPROC)SetWindowLongPtr(hwnd, GWLP_WNDPROC, (LONG_PTR)HookedWndProc);
    Logger::Info("JavaHook: WndProc installed");
}

void JavaHook::EnsureInstalled(HWND hwnd) {
    if (!hwnd)
        return;

    WNDPROC current = (WNDPROC)GetWindowLongPtr(hwnd, GWLP_WNDPROC);
    if (current == HookedWndProc)
        return;

    s_hwnd = hwnd;
    s_originalWndProc = (WNDPROC)SetWindowLongPtr(hwnd, GWLP_WNDPROC, (LONG_PTR)HookedWndProc);
    Logger::Warn("JavaHook: WndProc was replaced, reinstalled");
}

void JavaHook::Shutdown() {
    if (s_hwnd && s_originalWndProc) {
        if ((WNDPROC)GetWindowLongPtr(s_hwnd, GWLP_WNDPROC) == HookedWndProc)
            SetWindowLongPtr(s_hwnd, GWLP_WNDPROC, (LONG_PTR)s_originalWndProc);
    }
    s_hwnd = nullptr;
    s_originalWndProc = nullptr;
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
            case WM_INPUT:
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_SYSKEYDOWN:
            case WM_SYSKEYUP:
            case WM_CHAR:
            case WM_CAPTURECHANGED:
                return 0; // Block message
            case WM_SETCURSOR:
                SetCursor(LoadCursor(nullptr, IDC_ARROW));
                return TRUE;
        }
    }

    if (msg == WM_LBUTTONDOWN && SilentAttackManager::HasTarget()) {
        if (SilentAttackManager::RequestClick())
            return 0;
    }
    
    return CallWindowProc(s_originalWndProc, hwnd, msg, wParam, lParam);
}
