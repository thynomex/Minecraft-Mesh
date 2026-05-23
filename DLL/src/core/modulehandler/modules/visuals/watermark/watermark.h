#pragma once
#include "../../../modulebase.h"
#include <string>

class Watermark : public ModuleBase {
public:
    Watermark() : ModuleBase("Watermark", "Shows client watermark", ModuleCategory::RENDER, 0) {}
    
    void OnRender() override;
};
