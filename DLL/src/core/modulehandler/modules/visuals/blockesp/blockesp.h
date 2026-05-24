#pragma once
#include "../../../modulebase.h"
#include <string>

class BlockESP : public ModuleBase {
public:
    BlockESP() : ModuleBase("BlockESP", "Highlights selected world blocks", ModuleCategory::RENDER, 0) {}

    void OnEnable() override;
    void OnDisable() override;
    void OnWorldRender() override;
    void OnRender() override;
    void OnWorldRender(const RenderFrameContext& context) override;
    void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) override;
    void OnRender(const RenderFrameContext& context) override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }

    int m_rangeChunks = 2;
    int m_limitPerChunk = 12;
    bool m_show3DBox = true;
    bool m_show2DBox = false;
    bool m_cornerMode = false;
    bool m_filled = true;
    bool m_showLabel = false;
    bool m_tracers = false;
    bool m_beds = true;
    bool m_ores = false;
    bool m_spawners = false;
    bool m_tnt = false;
    bool m_utilityBlocks = false;
    float m_thickness = 1.8f;
    int m_fillAlpha = 95;
    int m_bedColor[3] = { 255, 35, 35 };
    int m_oreColor[3] = { 60, 210, 255 };
    int m_spawnerColor[3] = { 190, 90, 255 };
    int m_tntColor[3] = { 255, 75, 55 };
    int m_utilityColor[3] = { 255, 205, 75 };
    int m_customColor[3] = { 255, 255, 255 };
    char m_customFilter[128] = "";
};
