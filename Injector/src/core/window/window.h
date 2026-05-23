#pragma once
#include <Windows.h>
#include <d3d9.h>
#pragma comment(lib, "d3d9.lib")

class Window {
public:
    bool Create();
    void RunLoop();
    void Shutdown();
    
    HWND GetHWND() const { return m_hwnd; }
    LPDIRECT3DDEVICE9 GetDevice() const { return m_d3dDevice; }
    
private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    
    HWND m_hwnd = nullptr;
    LPDIRECT3D9 m_d3d = nullptr;
    LPDIRECT3DDEVICE9 m_d3dDevice = nullptr;
    bool m_running = true;
    
    // Dragging state (native WM_NCLBUTTONDOWN approach — no per-frame polling)
    static bool s_dragging;
};
