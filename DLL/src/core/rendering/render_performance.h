#pragma once

class RenderPerformance {
public:
    static double NowMs();
    static void AddEntitySnapshot(double ms, int entities, int players, int items, int projectiles);
    static void AddStorageScan(double ms, int scanned, int storages);
    static void AddBatchFlush(double ms, int lines, int filledBoxes, int groups);
    static void AddModuleRender(const char* name, double ms, bool worldPass);
    static void LogIfDue();
};
