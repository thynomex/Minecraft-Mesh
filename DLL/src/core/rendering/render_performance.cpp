#include "render_performance.h"
#include "../utilities/config.h"
#include "../utilities/logger.h"
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
struct ModuleStats {
    double total = 0.0;
    double max = 0.0;
    int samples = 0;
};

struct PerfAccumulator {
    double contextMs = 0.0;
    double entityMs = 0.0;
    double storageMs = 0.0;
    double playerCacheMs = 0.0;
    double targetMs = 0.0;
    double batchMs = 0.0;
    double worldModuleMs = 0.0;
    double overlayModuleMs = 0.0;
    int contextSamples = 0;
    int contextValid = 0;
    int entitySamples = 0;
    int storageSamples = 0;
    int playerCacheSamples = 0;
    int targetSamples = 0;
    int batchSamples = 0;
    int worldModuleSamples = 0;
    int overlayModuleSamples = 0;
    int entities = 0;
    int players = 0;
    int items = 0;
    int projectiles = 0;
    int storageScanned = 0;
    int storages = 0;
    int playerCacheCount = 0;
    int targetCandidates = 0;
    int batchLines = 0;
    int batchFilled = 0;
    int batchGroups = 0;
    std::unordered_map<std::string, ModuleStats> worldModules;
    std::unordered_map<std::string, ModuleStats> overlayModules;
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

bool RenderPerformance::Enabled() {
    return Config::PerformanceDebug();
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

void RenderPerformance::AddRenderContext(double ms, bool valid) {
    if (!Config::PerformanceDebug()) return;
    g_perf.contextMs += ms;
    g_perf.contextSamples++;
    if (valid) g_perf.contextValid++;
}

void RenderPerformance::AddStorageScan(double ms, int scanned, int storages) {
    if (!Config::PerformanceDebug()) return;
    g_perf.storageMs += ms;
    g_perf.storageSamples++;
    g_perf.storageScanned += scanned;
    g_perf.storages = storages;
}

void RenderPerformance::AddPlayerCache(double ms, int players) {
    if (!Config::PerformanceDebug()) return;
    g_perf.playerCacheMs += ms;
    g_perf.playerCacheSamples++;
    g_perf.playerCacheCount = players;
}

void RenderPerformance::AddTargetSnapshot(double ms, int candidates) {
    if (!Config::PerformanceDebug()) return;
    g_perf.targetMs += ms;
    g_perf.targetSamples++;
    g_perf.targetCandidates = candidates;
}

void RenderPerformance::AddBatchFlush(double ms, int lines, int filledBoxes, int groups) {
    if (!Config::PerformanceDebug()) return;
    g_perf.batchMs += ms;
    g_perf.batchSamples++;
    g_perf.batchLines += lines;
    g_perf.batchFilled += filledBoxes;
    g_perf.batchGroups += groups;
}

void RenderPerformance::AddModuleRender(const char* name, double ms, bool worldPass) {
    if (!Config::PerformanceDebug()) return;
    ModuleStats& stats = (worldPass ? g_perf.worldModules : g_perf.overlayModules)[name ? name : "?"];
    stats.total += ms;
    stats.max = (std::max)(stats.max, ms);
    stats.samples++;
    if (worldPass) {
        g_perf.worldModuleMs += ms;
        g_perf.worldModuleSamples++;
    } else {
        g_perf.overlayModuleMs += ms;
        g_perf.overlayModuleSamples++;
    }
}

static void AppendTopModules(char* buffer, size_t size, const char* prefix, const std::unordered_map<std::string, ModuleStats>& modules) {
    if (!buffer || size == 0 || modules.empty())
        return;
    struct Row { std::string name; double avg; double max; };
    std::vector<Row> rows;
    rows.reserve(modules.size());
    for (const auto& it : modules) {
        rows.push_back({ it.first, Avg(it.second.total, it.second.samples), it.second.max });
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.avg > b.avg; });
    size_t len = strlen(buffer);
    int written = snprintf(buffer + len, size - len, " %s", prefix);
    if (written <= 0) return;
    len += (size_t)written;
    for (size_t i = 0; i < rows.size() && i < 3 && len < size; ++i) {
        written = snprintf(buffer + len, size - len, " %s=%.3f/%.3f", rows[i].name.c_str(), rows[i].avg, rows[i].max);
        if (written <= 0) break;
        len += (size_t)written;
    }
}

void RenderPerformance::LogIfDue() {
    if (!Config::PerformanceDebug()) return;
    DWORD now = GetTickCount();
    if (g_perf.lastLog != 0 && now - g_perf.lastLog < 2000)
        return;
    g_perf.lastLog = now;

    char buffer[1024];
    snprintf(buffer, sizeof(buffer),
        "Perf: ctx %.3fms (%d/%d valid), entity %.3fms (%d e/%d p/%d i/%d proj), storage %.3fms (%d scanned/%d cached), "
        "player cache %.3fms (%d), target %.3fms (%d), batch %.3fms (%d lines/%d fill/%d groups), world modules %.3fms, overlay modules %.3fms",
        Avg(g_perf.contextMs, g_perf.contextSamples), g_perf.contextValid, g_perf.contextSamples,
        Avg(g_perf.entityMs, g_perf.entitySamples), g_perf.entities, g_perf.players, g_perf.items, g_perf.projectiles,
        Avg(g_perf.storageMs, g_perf.storageSamples), g_perf.storageScanned, g_perf.storages,
        Avg(g_perf.playerCacheMs, g_perf.playerCacheSamples), g_perf.playerCacheCount,
        Avg(g_perf.targetMs, g_perf.targetSamples), g_perf.targetCandidates,
        Avg(g_perf.batchMs, g_perf.batchSamples), g_perf.batchLines, g_perf.batchFilled, g_perf.batchGroups,
        Avg(g_perf.worldModuleMs, g_perf.worldModuleSamples),
        Avg(g_perf.overlayModuleMs, g_perf.overlayModuleSamples));
    AppendTopModules(buffer, sizeof(buffer), "worldTop", g_perf.worldModules);
    AppendTopModules(buffer, sizeof(buffer), "overlayTop", g_perf.overlayModules);
    Logger::Info(buffer);

    g_perf = PerfAccumulator{};
    g_perf.lastLog = now;
}
