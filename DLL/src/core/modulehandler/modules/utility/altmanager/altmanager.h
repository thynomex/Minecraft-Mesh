#pragma once
#include "../../../modulebase.h"

class AltManagerModule : public ModuleBase {
public:
    AltManagerModule() : ModuleBase("AltManager", "Store, search, and switch Minecraft accounts", ModuleCategory::UTILITY, 0) {}

    void DrawSettings() override;
    bool HasSettings() const override { return true; }
};
