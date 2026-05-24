#include "render_performance.h"
#include "../utilities/config.h"
#include "../utilities/logger.h"
#include <Windows.h>
#include <cstdio>

namespace {
struct PerfAccumulator {
    double entityMs = 0.0;
    double storageMs = 0.0;
    double batchMs = 0.0;
    double worldModuleMs = 0.0;
    double overlayModuleMs = 0.0;
    int entitySamples = 0;
    int storageSamples = 0;
    int batchSamples = 0;
    int worldModuleSamples = 0;
    int overlayModuleSamples = 0;
    int entities = 0;
    int players = 0;
    int items = 0;
    int projectiles = 0;
    int storageScanned = 0;
    int storages = 0;
    int batchLines = 0;
    int batchFilled = 0;
    int batchGroups = 0;
    DWORD lastLog = 0;
};

PerfAccumulator g_perf;

double Avg(double total, int samples) {
    return samples > 0 ? total / (double)samples : 0.0;
}
}

double RenderPerformance::NowMs() {
    static LARGE_INTEGER frequency = {};
    if (frequency.QuadPart == 0)
        QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now = {};
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)frequency.QuadPart;
}

void RenderPerformance::AddEntitySnapshot(double ms, int entities, int players, int items, int projectiles) {
    if (!Config::PerformanceDebug()) return;
    g_perf.entityMs += ms;
    g_perf.entitySamples++;
    g_perf.entities = entities;
    g_perf.players = players;
    g_perf.items = items;
    g_perf.projectiles = projectiles;
}

void RenderPerformance::AddStorageScan(double ms, int scanned, int storages) {
    if (!Config::PerformanceDebug()) return;
    g_perf.storageMs += ms;
    g_perf.storageSamples++;
    g_perf.storageScanned += scanned;
    g_perf.storages = storages;
}

void RenderPerformance::AddBatchFlush(double ms, int lines, int filledBoxes, int groups) {
    if (!Config::PerformanceDebug()) return;
    g_perf.batchMs += ms;
    g_perf.batchSamples++;
    g_perf.batchLines += lines;
    g_perf.batchFilled += filledBoxes;
    g_perf.batchGroups += groups;
}

void RenderPerformance::AddModuleRender(const char*, double ms, bool worldPass) {
    if (!Config::PerformanceDebug()) return;
    if (worldPass) {
        g_perf.worldModuleMs += ms;
        g_perf.worldModuleSamples++;
    } else {
        g_perf.overlayModuleMs += ms;
        g_perf.overlayModuleSamples++;
    }
}

void RenderPerformance::LogIfDue() {
    if (!Config::PerformanceDebug()) return;
    DWORD now = GetTickCount();
    if (g_perf.lastLog != 0 && now - g_perf.lastLog < 2000)
        return;
    g_perf.lastLog = now;

    char buffer[512];
    snprintf(buffer, sizeof(buffer),
        "Perf: entity %.3fms (%d e/%d p/%d i/%d proj), storage %.3fms (%d scanned/%d cached), "
        "batch %.3fms (%d lines/%d fill/%d groups), world modules %.3fms, overlay modules %.3fms",
        Avg(g_perf.entityMs, g_perf.entitySamples), g_perf.entities, g_perf.players, g_perf.items, g_perf.projectiles,
        Avg(g_perf.storageMs, g_perf.storageSamples), g_perf.storageScanned, g_perf.storages,
        Avg(g_perf.batchMs, g_perf.batchSamples), g_perf.batchLines, g_perf.batchFilled, g_perf.batchGroups,
        Avg(g_perf.worldModuleMs, g_perf.worldModuleSamples),
        Avg(g_perf.overlayModuleMs, g_perf.overlayModuleSamples));
    Logger::Info(buffer);

    g_perf = PerfAccumulator{};
    g_perf.lastLog = now;
}
