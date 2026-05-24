#include "storage_snapshot_manager.h"
#include "../sdk/strayCache.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/net/minecraft/world/World.h"
#include "../rendering/render_performance.h"
#include "../utilities/item_utils.h"
#include <Windows.h>
#include <algorithm>
#include <unordered_map>

namespace {
std::vector<StorageSnapshot> g_storages;
std::vector<StorageSnapshot> g_pendingStorages;
DWORD g_lastScan = 0;
jint g_scanIndex = 0;
bool g_scanInProgress = false;
jmethodID g_listSize = nullptr;
jmethodID g_listGet = nullptr;
jmethodID g_tileGetPos = nullptr;
jmethodID g_worldGetBlockState = nullptr;
jmethodID g_stateGetBlock = nullptr;
jmethodID g_posGetX = nullptr;
jmethodID g_posGetY = nullptr;
jmethodID g_posGetZ = nullptr;
jclass g_tileChestClass = nullptr;
jclass g_tileEnderChestClass = nullptr;
constexpr DWORD kRefreshMs = 1000;
constexpr jint kScanBudgetPerFrame = 64;
constexpr int kFallbackBudgetPerFrame = 8;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

jmethodID FindMethod(JNIEnv* env, jclass cls, const char* const* names, int count, const char* sig) {
    for (int i = 0; env && cls && i < count; ++i) {
        jmethodID method = MappingResolver::Method(env, cls, { names[i] }, sig);
        if (method) return method;
        ClearJni(env);
    }
    return nullptr;
}

jclass CacheClassAny(JNIEnv* env, jclass& target, std::initializer_list<const char*> names) {
    if (target || !env)
        return target;
    for (const char* name : names) {
        jclass local = StrayCache::FindClass(env, name);
        if (local && !env->ExceptionCheck()) {
            target = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            return target;
        }
        ClearJni(env);
    }
    return nullptr;
}

jclass CacheClassId(JNIEnv* env, jclass& target, McClassId id) {
    if (target || !env)
        return target;
    jclass resolved = MappingResolver::ResolveClass(env, id);
    if (resolved)
        target = (jclass)env->NewGlobalRef(resolved);
    return target;
}

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

bool HasAny(const std::string& s, std::initializer_list<const char*> keys) {
    for (const char* key : keys)
        if (s.find(key) != std::string::npos)
            return true;
    return false;
}

jobject TilePos(JNIEnv* env, jobject tile) {
    if (!env || !tile)
        return nullptr;
    if (!g_tileGetPos) {
        jclass cls = env->GetObjectClass(tile);
        const char* posMethods[] = { "func_174877_v", "getPos", "v" };
        const char* sigs[] = { "()Lcj;", "()Lnet/minecraft/util/BlockPos;" };
        for (const char* name : posMethods) {
            for (const char* sig : sigs) {
                g_tileGetPos = MappingResolver::Method(env, cls, { name }, sig);
                if (g_tileGetPos) break;
            }
            if (g_tileGetPos) break;
        }
        if (cls) env->DeleteLocalRef(cls);
    }
    jobject pos = g_tileGetPos ? env->CallObjectMethod(tile, g_tileGetPos) : nullptr;
    ClearJni(env);
    return pos;
}

std::string BlockNameAt(JNIEnv* env, jobject world, jobject pos) {
    if (!env || !world || !pos)
        return "";
    if (!g_worldGetBlockState) {
        jclass cls = env->GetObjectClass(world);
        const char* stateMethods[] = { "func_180495_p", "getBlockState", "p" };
        const char* sigs[] = {
            "(Lcj;)Lalz;",
            "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;"
        };
        for (const char* name : stateMethods) {
            for (const char* sig : sigs) {
                g_worldGetBlockState = MappingResolver::Method(env, cls, { name }, sig);
                if (g_worldGetBlockState) break;
            }
            if (g_worldGetBlockState) break;
        }
        if (cls) env->DeleteLocalRef(cls);
    }
    jobject state = g_worldGetBlockState ? env->CallObjectMethod(world, g_worldGetBlockState, pos) : nullptr;
    ClearJni(env);
    if (!state) return "";

    if (!g_stateGetBlock) {
        jclass cls = env->GetObjectClass(state);
        const char* blockMethods[] = { "func_177230_c", "getBlock", "c" };
        const char* sigs[] = { "()Lafh;", "()Lnet/minecraft/block/Block;" };
        for (const char* name : blockMethods) {
            for (const char* sig : sigs) {
                g_stateGetBlock = MappingResolver::Method(env, cls, { name }, sig);
                if (g_stateGetBlock) break;
            }
            if (g_stateGetBlock) break;
        }
        if (cls) env->DeleteLocalRef(cls);
    }
    jobject block = g_stateGetBlock ? env->CallObjectMethod(state, g_stateGetBlock) : nullptr;
    ClearJni(env);
    std::string name = Lower(ItemUtils::JavaToString(env, block ? block : state));
    if (block) env->DeleteLocalRef(block);
    env->DeleteLocalRef(state);
    return name;
}

int PosCoord(JNIEnv* env, jobject pos, jmethodID& cache, const char* const* names, int count) {
    if (!env || !pos)
        return 0;
    if (!cache) {
        jclass cls = env->GetObjectClass(pos);
        cache = FindMethod(env, cls, names, count, "()I");
        if (cls) env->DeleteLocalRef(cls);
    }
    int value = cache ? env->CallIntMethod(pos, cache) : 0;
    ClearJni(env);
    return value;
}

void MergeDoubleChests() {
    auto key = [](int x, int y, int z) -> long long {
        return ((long long)(x & 0x1FFFFF) << 42) ^ ((long long)(y & 0xFFFFF) << 22) ^ (long long)(z & 0x3FFFFF);
    };

    std::unordered_map<long long, size_t> positions;
    positions.reserve(g_pendingStorages.size() * 2 + 1);
    for (size_t i = 0; i < g_pendingStorages.size(); ++i)
        positions[key(g_pendingStorages[i].x, g_pendingStorages[i].y, g_pendingStorages[i].z)] = i;

    std::vector<StorageSnapshot> merged;
    merged.reserve(g_pendingStorages.size());
    std::vector<char> consumed(g_pendingStorages.size(), 0);

    for (size_t i = 0; i < g_pendingStorages.size(); ++i) {
        if (consumed[i])
            continue;
        StorageSnapshot cur = g_pendingStorages[i];
        if (cur.type == StorageType::Chest) {
            const int offsets[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
            for (const auto& off : offsets) {
                auto it = positions.find(key(cur.x + off[0], cur.y, cur.z + off[1]));
                if (it == positions.end() || consumed[it->second])
                    continue;
                const StorageSnapshot& other = g_pendingStorages[it->second];
                if (other.type != StorageType::Chest)
                    continue;
                consumed[it->second] = 1;
                int minX = (std::min)(cur.x, other.x);
                int minZ = (std::min)(cur.z, other.z);
                cur.x = minX;
                cur.z = minZ;
                cur.w = off[0] != 0 ? 2 : 1;
                cur.d = off[1] != 0 ? 2 : 1;
                break;
            }
        }
        consumed[i] = 1;
        merged.push_back(cur);
    }
    g_pendingStorages.swap(merged);
}
}

void StorageSnapshotManager::Update(const RenderFrameContext& context) {
    DWORD now = GetTickCount();
    if (!g_scanInProgress && now - g_lastScan < kRefreshMs)
        return;
    bool perfDebug = RenderPerformance::Enabled();
    double startMs = perfDebug ? RenderPerformance::NowMs() : 0.0;

    JNIEnv* env = context.env;
    if (!env || !context.world)
        return;
    jobject tiles = World::GetLoadedTileEntityList(context.world);
    if (!tiles)
        return;
    if (!g_listSize) {
        jclass listClass = StrayCache::listClass ? StrayCache::listClass : StrayCache::FindClass(env, "java/util/List");
        g_listSize = MappingResolver::Method(env, listClass, { "size" }, "()I");
        g_listGet = MappingResolver::Method(env, listClass, { "get" }, "(I)Ljava/lang/Object;");
        ClearJni(env);
        if (listClass && listClass != StrayCache::listClass) env->DeleteLocalRef(listClass);
    }
    if (!g_listSize || !g_listGet) {
        env->DeleteLocalRef(tiles);
        return;
    }

    CacheClassId(env, g_tileChestClass, McClassId::TileEntityChest);
    CacheClassId(env, g_tileEnderChestClass, McClassId::TileEntityEnderChest);
    const char* xNames[] = { "func_177958_n", "getX", "n" };
    const char* yNames[] = { "func_177956_o", "getY", "o" };
    const char* zNames[] = { "func_177952_p", "getZ", "p" };
    jint count = env->CallIntMethod(tiles, g_listSize);
    ClearJni(env);

    if (!g_scanInProgress) {
        g_pendingStorages.clear();
        g_pendingStorages.reserve((size_t)(count / 4 + 8));
        g_scanIndex = 0;
        g_scanInProgress = true;
    }

    if (g_scanIndex >= count) {
        g_pendingStorages.clear();
        g_scanIndex = 0;
    }

    jint startIndex = g_scanIndex;
    jint end = (std::min)(count, g_scanIndex + kScanBudgetPerFrame);
    int fallbackUsed = 0;
    env->PushLocalFrame(64);
    for (jint i = g_scanIndex; i < end; ++i) {
        jobject tile = env->CallObjectMethod(tiles, g_listGet, i);
        ClearJni(env);
        if (!tile) continue;
        jobject pos = TilePos(env, tile);
        if (!pos) {
            env->DeleteLocalRef(tile);
            continue;
        }
        bool chest = g_tileChestClass && env->IsInstanceOf(tile, g_tileChestClass);
        bool ender = g_tileEnderChestClass && env->IsInstanceOf(tile, g_tileEnderChestClass);
        if (!chest && !ender && fallbackUsed < kFallbackBudgetPerFrame &&
            (!g_tileChestClass || !g_tileEnderChestClass)) {
            ++fallbackUsed;
            std::string block = BlockNameAt(env, context.world, pos);
            ender = HasAny(block, { "ender_chest", "enderchest" });
            chest = HasAny(block, { "chest", "trapped_chest" });
        }
        if (chest || ender) {
            StorageSnapshot target{};
            target.x = PosCoord(env, pos, g_posGetX, xNames, 3);
            target.y = PosCoord(env, pos, g_posGetY, yNames, 3);
            target.z = PosCoord(env, pos, g_posGetZ, zNames, 3);
            target.type = ender ? StorageType::EnderChest : StorageType::Chest;
            target.label = ender ? "Ender Chest" : "Chest";
            g_pendingStorages.push_back(target);
        }
        env->DeleteLocalRef(pos);
        env->DeleteLocalRef(tile);
        if ((i % 48) == 47)
            env->PopLocalFrame(nullptr), env->PushLocalFrame(64);
    }
    env->PopLocalFrame(nullptr);
    env->DeleteLocalRef(tiles);

    g_scanIndex = end;
    if (g_scanIndex >= count) {
        MergeDoubleChests();
        g_storages.swap(g_pendingStorages);
        g_pendingStorages.clear();
        g_scanIndex = 0;
        g_scanInProgress = false;
        g_lastScan = now;
    }
    if (perfDebug)
        RenderPerformance::AddStorageScan(RenderPerformance::NowMs() - startMs, (int)(end - startIndex), (int)g_storages.size());
}

const std::vector<StorageSnapshot>& StorageSnapshotManager::Storages() {
    return g_storages;
}
