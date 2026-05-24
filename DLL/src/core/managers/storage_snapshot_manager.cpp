#include "storage_snapshot_manager.h"
#include "../sdk/strayCache.h"
#include "../sdk/net/minecraft/world/World.h"
#include "../rendering/render_performance.h"
#include "../utilities/item_utils.h"
#include <Windows.h>
#include <algorithm>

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

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

jmethodID FindMethod(JNIEnv* env, jclass cls, const char* const* names, int count, const char* sig) {
    for (int i = 0; env && cls && i < count; ++i) {
        jmethodID method = env->GetMethodID(cls, names[i], sig);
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
                g_tileGetPos = cls ? env->GetMethodID(cls, name, sig) : nullptr;
                if (g_tileGetPos) break;
                ClearJni(env);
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
    if (!state) return "";

    if (!g_stateGetBlock) {
        jclass cls = env->GetObjectClass(state);
        const char* blockMethods[] = { "func_177230_c", "getBlock", "c" };
        const char* sigs[] = { "()Lafh;", "()Lnet/minecraft/block/Block;" };
        for (const char* name : blockMethods) {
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
    for (size_t i = 0; i < g_pendingStorages.size(); ++i) {
        if (g_pendingStorages[i].type != StorageType::Chest)
            continue;
        for (size_t j = i + 1; j < g_pendingStorages.size(); ++j) {
            if (g_pendingStorages[j].type != StorageType::Chest || g_pendingStorages[j].y != g_pendingStorages[i].y)
                continue;
            bool xPair = g_pendingStorages[j].z == g_pendingStorages[i].z && std::abs(g_pendingStorages[j].x - g_pendingStorages[i].x) == 1;
            bool zPair = g_pendingStorages[j].x == g_pendingStorages[i].x && std::abs(g_pendingStorages[j].z - g_pendingStorages[i].z) == 1;
            if (!xPair && !zPair)
                continue;
            int minX = (std::min)(g_pendingStorages[i].x, g_pendingStorages[j].x);
            int minZ = (std::min)(g_pendingStorages[i].z, g_pendingStorages[j].z);
            g_pendingStorages[i].x = minX;
            g_pendingStorages[i].z = minZ;
            g_pendingStorages[i].w = xPair ? 2 : 1;
            g_pendingStorages[i].d = zPair ? 2 : 1;
            g_pendingStorages.erase(g_pendingStorages.begin() + j);
            --j;
            break;
        }
    }
}
}

void StorageSnapshotManager::Update(const RenderFrameContext& context) {
    DWORD now = GetTickCount();
    if (!g_scanInProgress && now - g_lastScan < kRefreshMs)
        return;
    double startMs = RenderPerformance::NowMs();

    JNIEnv* env = context.env;
    if (!env || !context.world)
        return;
    jobject tiles = World::GetLoadedTileEntityList(context.world);
    if (!tiles)
        return;
    if (!g_listSize) {
        jclass listClass = env->FindClass("java/util/List");
        g_listSize = listClass ? env->GetMethodID(listClass, "size", "()I") : nullptr;
        g_listGet = listClass ? env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;") : nullptr;
        ClearJni(env);
        if (listClass) env->DeleteLocalRef(listClass);
    }
    if (!g_listSize || !g_listGet) {
        env->DeleteLocalRef(tiles);
        return;
    }

    CacheClassAny(env, g_tileChestClass, { "net/minecraft/tileentity/TileEntityChest", "aor", "aov" });
    CacheClassAny(env, g_tileEnderChestClass, { "net/minecraft/tileentity/TileEntityEnderChest", "aov", "aow" });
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
        if (!chest && !ender) {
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
    RenderPerformance::AddStorageScan(RenderPerformance::NowMs() - startMs, (int)(end - startIndex), (int)g_storages.size());
}

const std::vector<StorageSnapshot>& StorageSnapshotManager::Storages() {
    return g_storages;
}
