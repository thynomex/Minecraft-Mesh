#pragma once
#include "imgui.h"
#include <map>

class Menu {
public:
    void Render();
    bool IsVisible() const { return m_visible; }
    
    // Fonts (loaded from embedded TTF data)
    ImFont* nameCheat = nullptr;
    ImFont* nameCheat2 = nullptr;
    ImFont* nameTable = nullptr;
    ImFont* generalTable = nullptr;
    ImFont* leftTable = nullptr;
    ImFont* Icons = nullptr;
    ImFont* smallFont = nullptr;
    
    void LoadFonts();
    void InitTextures();
    
    // Logo texture (uploaded to GPU)
    ImTextureID m_logoTexture = nullptr;
    bool m_texturesInitialized = false;
    
private:
    bool m_visible = false;
    int m_activeTab = 2;  // 0=Combat, 1=Movement, 2=Visuals, 3=Misc, 4=Config
    int m_selectedModule = -1; // Index of selected module for settings panel
    
    void DrawTabs();
    void Tab(const char* icon, const char* label, int id);
    void DrawContent();
};

// Global accessor for the menu singleton
Menu& GetMeshMenu();
