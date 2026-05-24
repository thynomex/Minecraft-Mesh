#pragma once
#include <Windows.h>

struct RenderFrameContext;

class UIRendering {
public:
    static void Init();
    static void Shutdown();
    static void Render();
    static void Render(const RenderFrameContext& context);
    
    // Minecraft window handle — set during OpenGL hook initialization.
    // Used by modules that need to send input directly to MC (e.g. AutoClicker PostMessage).
    static inline HWND g_gameHwnd = nullptr;
};
