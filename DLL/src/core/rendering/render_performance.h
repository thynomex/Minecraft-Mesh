#pragma once

class RenderPerformance {
public:
    static bool Enabled();
    static double NowMs();
    static void AddEntitySnapshot(double ms, int entities, int players, int items, int projectiles);
    static void AddRenderContext(double ms, bool valid);
    static void AddStorageScan(double ms, int scanned, int storages);
    static void AddPlayerCache(double ms, int players);
    static void AddTargetSnapshot(double ms, int candidates);
    static void AddBatchFlush(double ms, int lines, int filledBoxes, int groups);
    static void AddModuleRender(const char* name, double ms, bool worldPass);
    static void LogIfDue();
};
