#pragma once
#include "imgui.h"
#include "json.hpp"
#include <map>
#include <string>

class Menu {
public:
    void Render();
    bool IsVisible() const { return m_visible; }
    nlohmann::json SavePlacement() const;
    void LoadPlacement(const nlohmann::json& data);
    
    // Fonts (loaded from embedded TTF data)
    ImFont* nameCheat = nullptr;
    ImFont* nameCheat2 = nullptr;
    ImFont* nameTable = nullptr;
    ImFont* generalTable = nullptr;
    ImFont* leftTable = nullptr;
    ImFont* Icons = nullptr;
    ImFont* smallFont = nullptr;
    ImFont* betaHeaderFont = nullptr;
    ImFont* betaModuleFont = nullptr;
    
    void LoadFonts();
    void InitTextures();
    
    // Logo texture (uploaded to GPU)
    ImTextureID m_logoTexture = nullptr;
    bool m_texturesInitialized = false;
    
private:
    bool m_visible = false;
    float m_lastGuiScale = 1.0f;
    ImVec2 m_lastWindowSize = ImVec2(760.0f, 560.0f);
    ImVec2 m_lastWindowPos = ImVec2(-1.0f, -1.0f);
    bool m_loadedPlacement = false;
    int m_activeTab = 2;  // 0=Combat, 1=Movement, 2=Visuals, 3=Misc, 4=Playerlist, 5=Config
    std::string m_selectedModuleName;
    
    void DrawTabs();
    void Tab(const char* icon, const char* label, int id);
    void DrawContent();
};

// Global accessor for the menu singleton
Menu& GetMeshMenu();
