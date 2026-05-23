#pragma once
#include "../../../modulebase.h"

class ArrayList : public ModuleBase {
public:
    ArrayList() : ModuleBase("ArrayList", "Shows enabled modules", ModuleCategory::RENDER, 0) {}
    
    void OnRender() override;
};
