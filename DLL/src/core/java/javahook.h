#pragma once
#include <Windows.h>

class JavaHook {
public:
    static void Init(HWND hwnd);
    static void EnsureInstalled(HWND hwnd);
    static void Shutdown();
    
    static WNDPROC GetOriginalWndProc();
    
private:
    static LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    
    static HWND s_hwnd;
    static WNDPROC s_originalWndProc;
};
