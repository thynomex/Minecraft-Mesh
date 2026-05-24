#pragma once

#include "../rendering/render_context.h"
#include <string>
#include <vector>

enum class StorageType {
    Chest,
    EnderChest
};

struct StorageSnapshot {
    int x = 0;
    int y = 0;
    int z = 0;
    int w = 1;
    int h = 1;
    int d = 1;
    StorageType type = StorageType::Chest;
    std::string label;
};

class StorageSnapshotManager {
public:
    static void Update(const RenderFrameContext& context);
    static const std::vector<StorageSnapshot>& Storages();
};
