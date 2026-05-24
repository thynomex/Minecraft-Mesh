#include "blockesp.h"
#include "../../../../java/java.h"
#include "../../../../rendering/projection_helper.h"
#include "../../../../rendering/render_context.h"
#include "../../../../rendering/render_text_cache.h"
#include "../../../../rendering/world_render_batch.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/color_controls.h"
#include "../../../../utilities/item_utils.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {
struct BlockTarget {
    int x = 0;
    int y = 0;
    int z = 0;
    std::string blockName;
    std::string label;
    unsigned char r = 255;
    unsigned char g = 35;
    unsigned char b = 35;
};

struct BlockOverlay {
    ImVec2 min;
    ImVec2 max;
    std::string label;
    unsigned char r = 255;
    unsigned char g = 35;
    unsigned char b = 35;
};

std::vector<BlockTarget> g_targets;
std::vector<BlockTarget> g_pendingTargets;
std::vector<BlockOverlay> g_overlays;
DWORD g_overlayTick = 0;
DWORD g_scanStarted = 0;
DWORD g_lastCompletedScan = 0;
int g_centerX = 0;
int g_centerY = 0;
int g_centerZ = 0;
int g_range = 0;
int g_scanX = 0;
int g_scanY = 0;
int g_scanZ = 0;
bool g_scanning = false;
jclass g_blockPosClass = nullptr;
jmethodID g_blockPosCtor = nullptr;
jmethodID g_worldGetBlockState = nullptr;
jmethodID g_stateGetBlock = nullptr;
constexpr int kBlocksPerFrame = 1536;
constexpr DWORD kRefreshMs = 1500;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });
    return value;
}

bool HasAny(const std::string& text, std::initializer_list<const char*> needles) {
    for (const char* needle : needles)
        if (text.find(needle) != std::string::npos)
            return true;
    return false;
}

bool ResolveBlockPos(JNIEnv* env) {
    if (!env) return false;
    if (g_blockPosClass && g_blockPosCtor)
        return true;

    const char* names[] = { "cj", "net/minecraft/util/BlockPos" };
    for (const char* name : names) {
        jclass local = env->FindClass(name);
        if (!local) {
            ClearJni(env);
            continue;
        }
        jmethodID ctor = env->GetMethodID(local, "<init>", "(III)V");
        if (!ctor) {
            ClearJni(env);
            env->DeleteLocalRef(local);
            continue;
        }
        g_blockPosClass = (jclass)env->NewGlobalRef(local);
        g_blockPosCtor = ctor;
        env->DeleteLocalRef(local);
        return true;
    }
    return false;
}

jobject NewBlockPos(JNIEnv* env, int x, int y, int z) {
    if (!ResolveBlockPos(env))
        return nullptr;
    jobject pos = env->NewObject(g_blockPosClass, g_blockPosCtor, x, y, z);
    ClearJni(env);
    return pos;
}

jobject WorldBlockState(JNIEnv* env, jobject world, jobject pos) {
    if (!env || !world || !pos)
        return nullptr;

    if (!g_worldGetBlockState) {
        jclass cls = env->GetObjectClass(world);
        const char* names[] = { "func_180495_p", "getBlockState", "p" };
        const char* sigs[] = {
            "(Lcj;)Lalz;",
            "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;"
        };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                g_worldGetBlockState = cls ? env->GetMethodID(cls, name, sig) : nullptr;
                if (g_worldGetBlockState) break;
                ClearJni(env);
            }
            if (g_worldGetBlockState) break;
        }
        if (cls) env->DeleteLocalRef(cls);
    }

    jobject state = g_worldGetBlockState ? env->CallObjectMethod(world, g_worldGetBlockState, pos) : nullptr;
    ClearJni(env);
    return state;
}

std::string BlockNameFromState(JNIEnv* env, jobject state) {
    if (!env || !state)
        return "";

    if (!g_stateGetBlock) {
        jclass cls = env->GetObjectClass(state);
        const char* names[] = { "func_177230_c", "getBlock", "c" };
        const char* sigs[] = { "()Lafh;", "()Lnet/minecraft/block/Block;" };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                g_stateGetBlock = cls ? env->GetMethodID(cls, name, sig) : nullptr;
                if (g_stateGetBlock) break;
                ClearJni(env);
            }
            if (g_stateGetBlock) break;
        }
        if (cls) env->DeleteLocalRef(cls);
    }

    jobject block = g_stateGetBlock ? env->CallObjectMethod(state, g_stateGetBlock) : nullptr;
    ClearJni(env);
    std::string name = Lower(ItemUtils::JavaToString(env, block ? block : state));
    if (block) env->DeleteLocalRef(block);
    return name;
}

bool HasCustomMatch(const std::string& blockName, const char* filter) {
    if (!filter || !filter[0])
        return false;

    std::string current;
    for (const char* p = filter;; ++p) {
        char c = *p;
        if (c == ',' || c == '\0') {
            current = Lower(current);
            current.erase(current.begin(), std::find_if(current.begin(), current.end(), [](unsigned char ch) {
                return !std::isspace(ch);
            }));
            current.erase(std::find_if(current.rbegin(), current.rend(), [](unsigned char ch) {
                return !std::isspace(ch);
            }).base(), current.end());
            if (!current.empty() && blockName.find(current) != std::string::npos)
                return true;
            current.clear();
            if (c == '\0')
                break;
        } else {
            current.push_back(c);
        }
    }
    return false;
}

bool IsAir(const std::string& name) {
    return name.empty() ||
           name == "air" ||
           name == "tile.air" ||
           name.find("tile.air") != std::string::npos ||
           name.find("minecraft:air") != std::string::npos;
}

void ApplyColor(BlockTarget& out, const int color[3]) {
    out.r = (unsigned char)std::clamp(color[0], 0, 255);
    out.g = (unsigned char)std::clamp(color[1], 0, 255);
    out.b = (unsigned char)std::clamp(color[2], 0, 255);
}

bool MatchBlock(const std::string& name, const BlockESP& module, BlockTarget& out) {
    if (IsAir(name))
        return false;

    if (module.m_beds && name.find("bed") != std::string::npos && name.find("bedrock") == std::string::npos) {
        out.label = "Bed";
        ApplyColor(out, module.m_bedColor);
        return true;
    }
    if (module.m_ores &&
        HasAny(name, { "ore", "diamond_ore", "emerald_ore", "gold_ore", "iron_ore", "lapis_ore", "redstone_ore", "coal_ore" })) {
        out.label = "Ore";
        ApplyColor(out, module.m_oreColor);
        return true;
    }
    if (module.m_spawners && HasAny(name, { "mob_spawner", "spawner" })) {
        out.label = "Spawner";
        ApplyColor(out, module.m_spawnerColor);
        return true;
    }
    if (module.m_tnt && HasAny(name, { "tnt" })) {
        out.label = "TNT";
        ApplyColor(out, module.m_tntColor);
        return true;
    }
    if (module.m_utilityBlocks &&
        HasAny(name, { "enchant", "anvil", "furnace", "crafting", "brewing", "beacon" })) {
        out.label = "Utility";
        ApplyColor(out, module.m_utilityColor);
        return true;
    }
    if (HasCustomMatch(name, module.m_customFilter)) {
        out.label = module.m_customFilter[0] ? module.m_customFilter : "Block";
        ApplyColor(out, module.m_customColor);
        return true;
    }

    return false;
}

bool RefreshTarget(JNIEnv* env, jobject world, const BlockESP& module, BlockTarget& target) {
    if (!env || !world)
        return false;

    jobject pos = NewBlockPos(env, target.x, target.y, target.z);
    jobject state = WorldBlockState(env, world, pos);
    std::string name = BlockNameFromState(env, state);
    if (state) env->DeleteLocalRef(state);
    if (pos) env->DeleteLocalRef(pos);

    BlockTarget refreshed = target;
    refreshed.blockName = name;
    if (!MatchBlock(name, module, refreshed))
        return false;

    target = refreshed;
    return true;
}

void BeginScan(const RenderFrameContext& context, int range) {
    g_pendingTargets.clear();
    g_centerX = (int)std::floor(context.localX);
    g_centerY = (int)std::floor(context.localY);
    g_centerZ = (int)std::floor(context.localZ);
    g_range = range;
    g_scanX = -range;
    g_scanY = -range;
    g_scanZ = -range;
    g_scanning = true;
    g_scanStarted = GetTickCount();
}

int ChunkCoord(int blockCoord) {
    return (int)std::floor((double)blockCoord / 16.0);
}

int CountTargetsInChunk(const std::vector<BlockTarget>& targets, int x, int z) {
    int cx = ChunkCoord(x);
    int cz = ChunkCoord(z);
    int count = 0;
    for (const BlockTarget& target : targets) {
        if (ChunkCoord(target.x) == cx && ChunkCoord(target.z) == cz)
            ++count;
    }
    return count;
}

void AdvanceScan(const RenderFrameContext& context, const BlockESP& module) {
    if (!context.env || !context.world)
        return;

    DWORD now = GetTickCount();
    int range = std::clamp(module.m_rangeChunks, 1, 6) * 16;
    if (!g_scanning && now - g_lastCompletedScan >= kRefreshMs)
        BeginScan(context, range);
    if (!g_scanning)
        return;

    JNIEnv* env = context.env;
    int processed = 0;
    int minY = (std::max)(-g_range, -g_centerY);
    int maxY = (std::min)(g_range, 255 - g_centerY);
    env->PushLocalFrame(64);
    while (processed < kBlocksPerFrame && g_scanning) {
        if (g_scanY < minY)
            g_scanY = minY;
        if (g_scanY > maxY) {
            g_scanY = minY;
            ++g_scanZ;
        }
        if (g_scanZ > g_range) {
            g_scanZ = -g_range;
            ++g_scanX;
        }
        if (g_scanX > g_range) {
            g_scanning = false;
            g_lastCompletedScan = now;
            g_targets.swap(g_pendingTargets);
            g_pendingTargets.clear();
            break;
        }

        int wx = g_centerX + g_scanX;
        int wy = g_centerY + g_scanY;
        int wz = g_centerZ + g_scanZ;
        jobject pos = NewBlockPos(env, wx, wy, wz);
        jobject state = WorldBlockState(env, context.world, pos);
        std::string name = BlockNameFromState(env, state);
        BlockTarget target{};
        target.x = wx;
        target.y = wy;
        target.z = wz;
        target.blockName = name;
        if (MatchBlock(name, module, target) &&
            CountTargetsInChunk(g_pendingTargets, wx, wz) < std::clamp(module.m_limitPerChunk, 1, 128))
            g_pendingTargets.push_back(target);

        if (state) env->DeleteLocalRef(state);
        if (pos) env->DeleteLocalRef(pos);

        ++processed;
        ++g_scanY;
        if ((processed % 48) == 47) {
            env->PopLocalFrame(nullptr);
            env->PushLocalFrame(64);
        }
    }
    env->PopLocalFrame(nullptr);
}

void Draw2D(const BlockOverlay& b, ImU32 color, float thickness, bool cornerMode) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    if (!cornerMode) {
        d->AddRect(b.min, b.max, color, 0.0f, 0, thickness);
        return;
    }
    float w = (b.max.x - b.min.x) * 0.28f;
    float h = (b.max.y - b.min.y) * 0.24f;
    d->AddLine(b.min, ImVec2(b.min.x + w, b.min.y), color, thickness);
    d->AddLine(b.min, ImVec2(b.min.x, b.min.y + h), color, thickness);
    d->AddLine(ImVec2(b.max.x, b.min.y), ImVec2(b.max.x - w, b.min.y), color, thickness);
    d->AddLine(ImVec2(b.max.x, b.min.y), ImVec2(b.max.x, b.min.y + h), color, thickness);
    d->AddLine(ImVec2(b.min.x, b.max.y), ImVec2(b.min.x + w, b.max.y), color, thickness);
    d->AddLine(ImVec2(b.min.x, b.max.y), ImVec2(b.min.x, b.max.y - h), color, thickness);
    d->AddLine(b.max, ImVec2(b.max.x - w, b.max.y), color, thickness);
    d->AddLine(b.max, ImVec2(b.max.x, b.max.y - h), color, thickness);
}
}

void BlockESP::OnEnable() {
    g_scanning = false;
    g_targets.clear();
    g_pendingTargets.clear();
    g_overlays.clear();
    g_lastCompletedScan = 0;
}

void BlockESP::OnDisable() {
    g_scanning = false;
    g_targets.clear();
    g_pendingTargets.clear();
    g_overlays.clear();
}

void BlockESP::OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch) {
    g_overlays.clear();
    g_overlayTick = 0;
    if (!context.valid || (!m_show3DBox && !m_show2DBox && !m_showLabel && !m_tracers))
        return;

    AdvanceScan(context, *this);
    double rangeBlocks = (double)std::clamp(m_rangeChunks, 1, 6) * 16.0;
    double maxDistSq = rangeBlocks * rangeBlocks;
    g_overlays.reserve(g_targets.size());

    for (size_t i = 0; i < g_targets.size();) {
        BlockTarget& target = g_targets[i];
        if (!RefreshTarget(context.env, context.world, *this, target)) {
            g_targets[i] = g_targets.back();
            g_targets.pop_back();
            continue;
        }
        BlockTarget styled = target;
        double cx = (double)target.x + 0.5;
        double cy = (double)target.y + 0.5;
        double cz = (double)target.z + 0.5;
        double dx = cx - context.localX;
        double dy = cy - context.localY;
        double dz = cz - context.localZ;
        if (dx * dx + dy * dy + dz * dz > maxDistSq) {
            ++i;
            continue;
        }

        WorldColor line{ styled.r, styled.g, styled.b, 225 };
        WorldColor fill{ styled.r, styled.g, styled.b, (unsigned char)std::clamp(m_fillAlpha, 0, 255) };
        double rx = (double)target.x - context.originX;
        double ry = (double)target.y - context.originY;
        double rz = (double)target.z - context.originZ;

        if (m_show3DBox) {
            if (m_filled)
                batch.AddFilledBox(rx, ry, rz, 1.0, 1.0, 1.0, fill);
            batch.AddBox(rx, ry, rz, 1.0, 1.0, 1.0, line, m_thickness, m_cornerMode);
        }
        if (m_tracers) {
            batch.AddTracer(rx + 0.5, ry + 0.5, rz + 0.5, line, 1.0f);
        }
        if (m_show2DBox || m_showLabel) {
            RenderProjectedBounds projected{};
            if (ProjectionHelper::ProjectBlockBounds(context, rx, ry, rz, 1.0, 1.0, 1.0, projected)) {
                BlockOverlay overlay{};
                overlay.min = projected.min;
                overlay.max = projected.max;
                overlay.label = styled.label;
                overlay.r = styled.r;
                overlay.g = styled.g;
                overlay.b = styled.b;
                g_overlays.push_back(overlay);
            }
        }
        ++i;
    }

    g_overlayTick = GetTickCount();
}

void BlockESP::OnWorldRender(const RenderFrameContext& context) {
    WorldRenderBatch localBatch;
    localBatch.Begin(context.model, context.projection);
    OnWorldRender(context, localBatch);
    localBatch.Flush();
}

void BlockESP::OnWorldRender() {
}

void BlockESP::OnRender(const RenderFrameContext&) {
    OnRender();
}

void BlockESP::OnRender() {
    if (g_overlays.empty() || GetTickCount() - g_overlayTick > 100)
        return;

    for (const BlockOverlay& b : g_overlays) {
        ImU32 color = IM_COL32(b.r, b.g, b.b, 225);
        if (m_show2DBox)
            Draw2D(b, color, m_thickness, m_cornerMode);
        if (m_showLabel) {
            ImVec2 text = RenderTextCache::Size(b.label.c_str());
            ImVec2 p(b.min.x + (b.max.x - b.min.x - text.x) * 0.5f, b.min.y - text.y - 3.0f);
            ImGui::GetBackgroundDrawList()->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 180), b.label.c_str());
            ImGui::GetBackgroundDrawList()->AddText(p, IM_COL32(255, 235, 235, 245), b.label.c_str());
        }
    }
}

void BlockESP::DrawSettings() {
    ImGui::SliderInt("Range Chunks", &m_rangeChunks, 1, 6, "%d chunks");
    ImGui::SliderInt("Limit Per Chunk", &m_limitPerChunk, 1, 128, "%d blocks");
    ImGui::Checkbox("3D Box", &m_show3DBox);
    ImGui::Checkbox("Filled", &m_filled);
    ImGui::Checkbox("2D Box", &m_show2DBox);
    ImGui::Checkbox("Corner Mode", &m_cornerMode);
    ImGui::Checkbox("Label", &m_showLabel);
    ImGui::Checkbox("Tracers", &m_tracers);
    ImGui::Separator();
    ImGui::Checkbox("Beds", &m_beds);
    ImGui::Checkbox("Ores", &m_ores);
    ImGui::Checkbox("Spawners", &m_spawners);
    ImGui::Checkbox("TNT", &m_tnt);
    ImGui::Checkbox("Utility Blocks", &m_utilityBlocks);
    ImGui::InputText("Custom Filter", m_customFilter, sizeof(m_customFilter));
    ImGui::SliderFloat("Thickness", &m_thickness, 0.5f, 4.0f, "%.1f");
    ImGui::SliderInt("Fill Opacity", &m_fillAlpha, 0, 255);
    ImGui::Separator();
    ColorControls::ColorControl3("Bed Color", m_bedColor);
    ColorControls::ColorControl3("Ore Color", m_oreColor);
    ColorControls::ColorControl3("Spawner Color", m_spawnerColor);
    ColorControls::ColorControl3("TNT Color", m_tntColor);
    ColorControls::ColorControl3("Utility Color", m_utilityColor);
    ColorControls::ColorControl3("Custom Color", m_customColor);
}

nlohmann::json BlockESP::SaveSettings() const {
    return {
        {"rangeChunks", m_rangeChunks}, {"limitPerChunk", m_limitPerChunk},
        {"show3DBox", m_show3DBox}, {"show2DBox", m_show2DBox},
        {"cornerMode", m_cornerMode}, {"filled", m_filled}, {"showLabel", m_showLabel},
        {"tracers", m_tracers}, {"beds", m_beds}, {"ores", m_ores},
        {"spawners", m_spawners}, {"tnt", m_tnt}, {"utilityBlocks", m_utilityBlocks},
        {"customFilter", std::string(m_customFilter)}, {"thickness", m_thickness},
        {"fillAlpha", m_fillAlpha},
        {"bedColor", {m_bedColor[0], m_bedColor[1], m_bedColor[2]}},
        {"oreColor", {m_oreColor[0], m_oreColor[1], m_oreColor[2]}},
        {"spawnerColor", {m_spawnerColor[0], m_spawnerColor[1], m_spawnerColor[2]}},
        {"tntColor", {m_tntColor[0], m_tntColor[1], m_tntColor[2]}},
        {"utilityColor", {m_utilityColor[0], m_utilityColor[1], m_utilityColor[2]}},
        {"customColor", {m_customColor[0], m_customColor[1], m_customColor[2]}}
    };
}

void BlockESP::LoadSettings(const nlohmann::json& settings) {
    m_rangeChunks = settings.value("rangeChunks", m_rangeChunks);
    if (!settings.contains("rangeChunks") && settings.contains("range"))
        m_rangeChunks = (int)std::round(std::clamp(settings.value("range", 24.0f), 4.0f, 96.0f) / 16.0f);
    m_limitPerChunk = settings.value("limitPerChunk", m_limitPerChunk);
    m_show3DBox = settings.value("show3DBox", m_show3DBox);
    m_show2DBox = settings.value("show2DBox", m_show2DBox);
    m_cornerMode = settings.value("cornerMode", m_cornerMode);
    m_filled = settings.value("filled", m_filled);
    m_showLabel = settings.value("showLabel", m_showLabel);
    m_tracers = settings.value("tracers", m_tracers);
    m_beds = settings.value("beds", m_beds);
    m_ores = settings.value("ores", m_ores);
    m_spawners = settings.value("spawners", m_spawners);
    m_tnt = settings.value("tnt", m_tnt);
    m_utilityBlocks = settings.value("utilityBlocks", m_utilityBlocks);
    m_thickness = std::clamp(settings.value("thickness", m_thickness), 0.5f, 4.0f);
    m_fillAlpha = std::clamp(settings.value("fillAlpha", m_fillAlpha), 0, 255);
    std::string custom = settings.value("customFilter", std::string(m_customFilter));
    strncpy_s(m_customFilter, sizeof(m_customFilter), custom.c_str(), _TRUNCATE);
    auto loadColor = [](const nlohmann::json& source, const char* key, int color[3]) {
        if (source.contains(key) && source[key].is_array() && source[key].size() >= 3)
            for (int i = 0; i < 3; ++i) color[i] = std::clamp(source[key][i].get<int>(), 0, 255);
    };
    loadColor(settings, "bedColor", m_bedColor);
    loadColor(settings, "oreColor", m_oreColor);
    loadColor(settings, "spawnerColor", m_spawnerColor);
    loadColor(settings, "tntColor", m_tntColor);
    loadColor(settings, "utilityColor", m_utilityColor);
    loadColor(settings, "customColor", m_customColor);
    if (settings.contains("color") && settings["color"].is_array() && settings["color"].size() >= 4) {
        for (int i = 0; i < 3; ++i) m_bedColor[i] = std::clamp(settings["color"][i].get<int>(), 0, 255);
        m_fillAlpha = std::clamp(settings["color"][3].get<int>(), 0, 255);
    }
    m_rangeChunks = std::clamp(m_rangeChunks, 1, 6);
    m_limitPerChunk = std::clamp(m_limitPerChunk, 1, 128);
}
