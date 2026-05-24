# Mesh DLL Rendering Performance Optimization Plan

## Summary

Rewrite the current DLL rendering/performance pipeline so Mesh stays stable in common server lobby situations with 30+ players, many dropped items, active nametags, ESP, Radar, Pointers, Indicators, ItemESP, ChestESP, and combat helpers enabled.

Main goals:

- Keep all current functionality and visuals.
- Do not change Velocity.
- Do not remove visual features or settings.
- Reduce JNI calls per frame.
- Reduce repeated per-module player loops.
- Reduce OpenGL state changes.
- Cache expensive names, teams, text sizes, projections, and target data.
- Add better performance counters so bottlenecks are measurable.

Success targets:

- ESP + Nametags + Radar + Pointers with 30+ players: under `2ms` average visual overhead.
- No normal 30-player lobby visual frame spike above `5ms`.
- ItemESP with 100 dropped items: under `2ms` average overhead.
- ChestESP with 200 tile entities: no scan spike above `3ms`.
- No visual module should do its own `loadedEntityList` scan after this rewrite.

## Current Problems Found

### 1. Entity snapshots still read too much

`RenderEntitySnapshotManager` already shares one entity scan, but it still fetches too many fields for every entity.

Current issue:

- `FillCommon` always reads position, last position, width, height, yaw, pitch, dead, and invisible.
- This happens even when a module only needs simple `x/z` data, like Radar or Pointers.
- Player metadata can also force name, friend state, target state, team state, health, skeleton animation fields, and anti-bot checks.

Optimization:

- Split snapshot reads into exact tiers.
- Only read the fields required by currently enabled modules.
- Keep one snapshot scan per frame.
- Do not store JNI object references in snapshots.

### 2. `g_entities` duplicates data

Current issue:

- Every player/item/projectile snapshot is pushed into its specific vector.
- Then it is copied again into `g_entities`.
- `RenderEntitySnapshotManager::Entities()` is currently unused.

Optimization:

- Remove `g_entities`, or stop filling it unless a future module explicitly needs it.
- Keep only `g_players`, `g_items`, and `g_projectiles`.

Expected gain:

- Less copying.
- Less string movement.
- Lower allocator pressure in busy worlds.

### 3. Name/team lookups are too expensive

Current issue:

- `Entity::GetName`
- `Entity::GetDisplayNameText`
- `Entity::GetTeamName`
- `Entity::GetNameColorCode`

still resolve methods and objects in expensive JNI paths.

Optimization:

- Cache method IDs per class.
- Cache display-name/team/name-color results by entity name or UUID for `250-500ms`.
- Only call team/name-color code if Teams, Pointers, TargetManager, Nametags, Friends, or target display needs it.

Rules:

- Friend checks must use normalized plain names.
- Team cache must expire quickly so server team changes still update.
- Manual team colors must still work.
- Treat-friends-as-team behavior must stay unchanged.

### 4. AntiBot can be cheaper

Current issue:

- `AntiBotManager::IsBot(entity)` is called during snapshot processing for every player.
- When AntiBot is disabled this returns quickly, but it still branches every player.
- When enabled, UUID/name/invisible/stationary checks can be expensive.

Optimization:

- Add `playersBot` or `antiBotNeeded` snapshot option.
- If AntiBot is disabled, do not call `IsBot` from snapshot.
- If AntiBot is enabled, cache bot result per player for `250ms`.
- Expensive bot checks should only run when their setting is enabled.

Rules:

- AntiBot behavior must stay the same.
- Visual modules should still hide bots when AntiBot is enabled.
- Combat targeting must still respect AntiBot.

### 5. Projection code is duplicated

Current issue:

- ESP, Nametags, ItemESP, ChestESP, and Indicators each project world data separately.
- ESP/Nametags/ItemESP/ChestESP also define their own projection structs and helpers.
- Some old helper methods still call `Math::WorldToScreen`, which has fallback paths that are too heavy for hot render loops.

Optimization:

- Add one shared frame projection helper built from `RenderFrameContext`.
- Use copied matrices from the frame context.
- Do not call `Math::WorldToScreen` inside hot visual loops.
- Keep `Math::WorldToScreen` only as a fallback/debug helper, not the normal path.

Shared helper should support:

- `ProjectPoint(renderRelativeX, renderRelativeY, renderRelativeZ)`
- `ProjectEntityBox(snapshot, partialTicks)`
- `ProjectBlockBox(storage)`
- `ProjectItemBox(item)`
- viewport bounds checks
- behind-camera rejection
- finite-number checks

Rules:

- F5 alignment must stay correct.
- Zoom alignment must stay correct.
- Third-person ESP must not drift.
- ItemESP boxes must stay glued to items.
- ChestESP boxes must stay glued to chests.

### 6. Player visual modules repeat the same loop

Current issue:

These modules all loop the same player snapshots:

- ESP
- Nametags
- Radar
- Pointers

Each repeats distance checks, bot/dead checks, interpolation, and sometimes projection.

Optimization:

- Add a shared `PlayerRenderCache` built once per frame after snapshots.
- It should contain only render-ready C++ data:
  - name
  - normalized name
  - friend flag
  - target flag
  - team flag
  - bot flag
  - dead flag
  - invisible flag if needed
  - distance squared
  - interpolated world position
  - camera-relative render position
  - width/height
  - health/max health if needed
  - projected box if any module needs it
  - projected nametag anchor if Nametags enabled
  - yaw delta / pointer angle if Pointers enabled
  - radar local dx/dz if Radar enabled

Rules:

- Build once per frame.
- Modules read this cache.
- Modules should not re-filter from raw snapshots unless needed.
- No module should mutate cache data.

Expected gain:

- Big reduction in 30+ player lobbies.
- ESP/Nametags/Radar/Pointers stop repeating the same CPU work.

### 7. World render batches are per-module

Current issue:

These modules each create and flush their own `WorldRenderBatch`:

- ESP
- ItemESP
- ChestESP
- Trajectories

Each flush repeats matrix setup, GL state reads, GL state changes, line grouping, and `glBegin/glEnd` batches.

Optimization:

- Add a global per-frame `WorldRenderBatch`.
- Begin it once in `ModuleManager::RenderWorld(context)`.
- Pass it through a new optional render context or expose a frame batch accessor.
- Flush once after all world modules finish.
- Keep module behavior unchanged.

Implementation shape:

- Add `WorldRenderFrame` or extend `RenderFrameContext` with a pointer/reference to active batch.
- Add module overload:

```cpp
OnWorldRender(const RenderFrameContext&, WorldRenderBatch&)
```

- Keep old overloads as fallback.
- Update ESP, ItemESP, ChestESP, and Trajectories to add primitives to the shared batch.
- Flush once at the end of `ModuleManager::RenderWorld`.

Rules:

- Filled boxes remain separate from line batches.
- Lines are still grouped by color and thickness.
- GL state must be restored exactly once.
- No visual regression to alpha/fill/corner boxes.

### 8. Overlay text sizing repeats every frame

Current issue:

Per-frame `ImGui::CalcTextSize` calls exist in:

- Nametags
- ItemESP
- ChestESP
- Pointers
- Indicators
- Watermark
- ArrayList
- Menu rows

Optimization:

- Store text size in overlay cache structs.
- Recompute only when:
  - text changes
  - font changes
  - scale changes
  - display DPI/font size changes
- For distance labels, quantize distance to whole meters before cache key.
- For labels that update every frame only because distance changes, update at `5-10Hz`, not every frame.

Rules:

- Nametag scale setting must still apply instantly.
- Item count labels must update when stack size changes.
- Friend/target tags must update quickly.
- Text must not overlap or drift.

### 9. ChestESP can still spike on fallback

Current issue:

Storage scan is incremental, but non-chest tile entities can still hit block-state/name fallback.

Optimization:

- First use cached class checks for chest/end chest.
- Add known non-storage tile class cache.
- If a tile class is known not storage, skip block-name fallback next time.
- Only use block-name fallback when chest classes are unresolved or unknown.
- Reduce fallback budget per frame separately from tile scan budget.
- Keep scan budget configurable internally:
  - `64` tile entities max per frame
  - `8` expensive block-name fallback checks max per frame
  - full refresh about every `1000ms`

Double chest merge:

- Replace current nested merge with coordinate hash.
- Key by block position.
- Merge adjacent chest coordinates in O(n), not nested O(n²).
- Preserve correct 2-block boxes.

Rules:

- Normal chest, trapped chest, double chest, and ender chest must still render.
- ChestESP must not scan all tile entities in a single frame.
- ChestESP render loop must use only cached C++ storage data.

### 10. TargetManager scans duplicate visual work

Current issue:

`TargetManager::FindTarget` separately scans `loadedEntityList`.

Used by:

- AimAssist
- Friends middle-click
- possibly other combat modules

Optimization:

- Add a tick-level `TargetSnapshotManager`.
- Build once per game tick, not per module.
- Store target candidates as lightweight C++ structs.
- Do not keep stale JNI object refs across frames/ticks.
- For modules that need a JNI `jobject` target, perform one final entity lookup only for the selected target.

Target candidate fields:

- name
- normalized name
- x/y/z
- eye y
- health if sorting by health
- distance squared
- yaw delta
- pitch delta
- angle score
- friend/team/bot/invisible/dead flags

Rules:

- AimAssist must still rotate toward the target.
- Friends middle-click must still target nearby players.
- Ignore friends/teams/invisible/bots must behave the same.
- Do not keep stale JNI object refs across frames/ticks.

Shortcut:

- If the render snapshot for the same frame is fresh, TargetManager may reuse C++ snapshot data.
- If not, it builds its own tick snapshot.
- Never depend on render order for combat correctness.

### 11. ItemUtils hotbar reads are expensive

Current issue:

`ItemUtils::GetHotbarItemName` repeatedly resolves inventory/stack/name data.

Used by:

- AimAssist weapon-only
- SprintReset weapon-only
- Trajectories
- AutoTool

Optimization:

- Add `HotbarCache`.
- Refresh when:
  - current slot changes
  - every `250ms`
  - inventory screen closes
  - AutoTool needs block-breaking selection
- Cache:
  - current slot
  - hotbar stack display names
  - lowercased names
  - tool kind
  - basic material priority if available from name
- `GetHotbarItemName` should read cache first.
- Add `RefreshHotbarCache(force)` for modules that need immediate correctness.

Rules:

- AutoTool must still switch to the best current tool.
- AimAssist/SprintReset weapon-only must not lag more than 250ms after switching items.
- Trajectories should not call JNI inventory functions every frame.

### 12. RenderManager/camera state caching needs cleanup

Current issue:

The camera path caches some state, but still uses reflection/invoke and field resolution too often.

Optimization:

- Cache reflected `Method.invoke` method ID.
- Cache render manager field IDs.
- Cache ActiveRenderInfo buffer fields.
- Cache FloatBuffer `get`.
- Resolve once outside hot loops.
- Return cached camera state for the current frame.
- `BuildRenderFrameContext` should be the only normal place reading camera/matrix state.

Rules:

- Must work in normal Minecraft 1.8.9.
- Must keep current fallback behavior.
- Must not break Forge/Feather/Lunar-like environments already supported by the current DLL.
- Log fallback warnings only once, not every frame.

### 13. Performance instrumentation is too broad

Current issue:

Current perf debug aggregates world/overlay module time but does not show which module is expensive.

Optimization:

- Track per-module averages and max spikes.
- Track:
  - snapshot total ms
  - snapshot player/item/projectile counts
  - snapshot field tier flags
  - snapshot JNI list scans per frame
  - player render cache ms
  - projection cache ms
  - storage scan ms
  - storage fallback count
  - world batch build ms
  - world batch flush ms
  - overlay render ms per module
  - text cache hits/misses
  - target scan ms
  - hotbar cache refresh ms
- Log every `2s` only when `performanceDebug` is enabled.
- Add max spike values over the sample window.

Example log shape:

```text
Perf: snap 0.42ms p=34 i=18 proj=2 opts=pos,bounds,name,health
cache player=0.18ms proj=0.22ms text hit=91 miss=6
world batch build=0.31ms flush=0.19ms lines=812 groups=7
overlay Nametags avg=0.28 max=0.74 Pointers avg=0.05 max=0.12
storage avg=0.21 max=1.8 scanned=64 fallback=3 cached=74
target avg=0.16 max=0.44
```

Rules:

- Perf debug default is off.
- No spam when disabled.
- Instrumentation must add near-zero cost when disabled.

## Implementation Plan

### Phase 1: Snapshot tier rewrite

Change `RenderSnapshotOptions` from broad booleans to exact needs.

New snapshot option groups:

```cpp
struct RenderSnapshotOptions {
    bool players = false;
    bool items = false;
    bool projectiles = false;

    bool playerPosition = false;
    bool playerLastPosition = false;
    bool playerBounds = false;
    bool playerRotation = false;
    bool playerDead = false;
    bool playerInvisible = false;
    bool playerName = false;
    bool playerFriendTarget = false;
    bool playerTeam = false;
    bool playerHealth = false;
    bool playerSkeleton = false;
    bool playerBot = false;

    bool itemPosition = false;
    bool itemLastPosition = false;
    bool itemBounds = false;
    bool itemLabel = false;
    bool itemCount = false;

    bool projectilePosition = false;
    bool projectileMotion = false;
};
```

Module contributions:

- ESP:
  - players
  - position
  - last position
  - bounds
  - dead
  - bot if AntiBot enabled
  - health if health enabled
  - skeleton fields if skeleton enabled
- Nametags:
  - players
  - position
  - last position
  - bounds
  - dead
  - name
  - friend/target
  - health if enabled
  - bot if AntiBot enabled
- Radar:
  - players
  - position
  - dead
  - bot if AntiBot enabled
- Pointers:
  - players
  - position
  - dead
  - bot if AntiBot enabled
  - friend only if ignore friends or friend color is needed
  - team only if ignore teams
- ItemESP:
  - items
  - position
  - last position
  - bounds
  - label/count only when labels/plates need them
- Indicators:
  - projectiles
  - position
  - motion only if incoming-only is enabled
- Trajectories:
  - no entity snapshot needed

Implementation details:

- Replace `FillCommon` with small read functions:
  - `FillPosition`
  - `FillLastPosition`
  - `FillBounds`
  - `FillRotation`
  - `FillFlags`
  - `FillPlayerIdentity`
  - `FillPlayerTeam`
  - `FillPlayerHealth`
  - `FillPlayerSkeleton`
  - `FillItemData`
  - `FillProjectileData`
- Apply distance culling as early as possible after position read.
- Use squared distance only.
- Do not call name/team/health/skeleton reads for players outside all relevant visual ranges when possible.

### Phase 2: Entity SDK cache layer

Add cached method/field helpers for hot entity calls.

Required caches:

- `Entity::GetName`
- `Entity::GetDisplayNameText`
- `Entity::GetTeamName`
- `Entity::GetNameColorCode`
- `Entity::IsInvisible`
- `Entity::IsSneaking`
- `Entity::GetEyeHeight`
- UUID `toString`
- Team `getRegisteredName/getName`
- Chat component text methods

Implementation details:

- Use static method IDs after first successful resolution.
- Cache by base class first, runtime class only if needed.
- Do not run repeated failed `GetMethodID` probes every frame.
- Clear JNI exceptions immediately after failed probes.
- Add short TTL caches:
  - name: `1000ms`
  - display text: `500ms`
  - team name: `500ms`
  - name color: `500ms`
  - bot result: `250ms`

Cache key:

- Prefer UUID if already available.
- Otherwise use normalized name.
- If neither exists, do not cache beyond the current frame.

### Phase 3: Shared player render cache

Add a `PlayerRenderCacheManager`.

Build after entity snapshot, once per frame.

Data shape:

```cpp
struct PlayerRenderEntry {
    std::string name;
    std::string normalizedName;

    bool friendPlayer = false;
    bool teamPlayer = false;
    bool markedTarget = false;
    bool bot = false;
    bool dead = false;
    bool visible = true;

    double distanceSq = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    double dz = 0.0;

    double renderX = 0.0;
    double renderY = 0.0;
    double renderZ = 0.0;

    float width = 0.6f;
    float height = 1.8f;
    float health = 20.0f;
    float maxHealth = 20.0f;

    bool hasProjectedBox = false;
    ProjectedBounds box;

    bool hasNametagAnchor = false;
    ImVec2 nametagAnchor;

    float pointerDelta = 0.0f;
    bool pointerOutOfFov = false;

    float radarX = 0.0f;
    float radarY = 0.0f;
};
```

Build options:

```cpp
struct PlayerRenderCacheOptions {
    bool needProjectedBox = false;
    bool needNametagAnchor = false;
    bool needPointerAngles = false;
    bool needRadarCoords = false;
    bool needHealth = false;
};
```

Consumers:

- ESP draws boxes/health/skeleton from this cache.
- Nametags draws labels from this cache.
- Radar draws dots from this cache.
- Pointers draws arrows from this cache.

Rules:

- If no visual player modules are enabled, do not build it.
- If no module needs projection, do not project boxes.
- If only Radar is enabled, do no projection at all.
- If only Pointers is enabled, do no 3D projection.
- Preserve module-specific ranges.

### Phase 4: Shared projection helper

Add one projection helper used by all visuals.

Functions:

```cpp
bool ProjectPoint(const RenderFrameContext& ctx, double x, double y, double z, ImVec2& out);
bool ProjectEntityBounds(const RenderFrameContext& ctx, double x, double y, double z, float width, float height, ProjectedBounds& out);
bool ProjectBlockBounds(const RenderFrameContext& ctx, double x, double y, double z, double w, double h, double d, ProjectedBounds& out);
```

Rules:

- Inputs must be camera-relative render coordinates.
- Use `ctx.model`, `ctx.projection`, and `ctx.viewport`.
- Reject behind-camera points.
- Reject invalid finite values.
- Reject boxes that are too small or absurdly large.
- Do not call JNI.
- Do not call `Math::WorldToScreen`.

Refactor modules:

- ESP removes local projection duplicate.
- Nametags removes local projection duplicate.
- ItemESP removes local projection duplicate.
- ChestESP removes local projection duplicate.
- Indicators stops calling `Math::WorldToScreen`.

Keep old draw helper functions only if used for settings preview/debug.

### Phase 5: Global world render batch

Change world render flow.

Current:

- Each module creates and flushes its own batch.

New:

- `ModuleManager::RenderWorld(context)` creates one shared batch.
- Each module adds draw primitives.
- Flush once after all world modules.

New optional interface:

```cpp
virtual void OnWorldRender(const RenderFrameContext& context, WorldRenderBatch& batch);
```

Fallback:

```cpp
virtual void OnWorldRender(const RenderFrameContext& context) {
    OnWorldRender();
}
```

Module updates:

- ESP:
  - add boxes/skeleton to shared batch
  - build overlay cache separately
- ItemESP:
  - add 3D boxes to shared batch
  - build item overlay cache separately
- ChestESP:
  - add chest boxes/fill to shared batch
  - build chest overlay cache separately
- Trajectories:
  - add line strip and landing marker to shared batch

World batch internals:

- Reuse vectors, do not allocate new groups every flush.
- Replace `std::vector<const Line*>` grouping with grouped ranges or direct grouped index vectors.
- Reserve based on previous frame peak.
- Keep filled boxes separate.
- Restore GL state exactly once.

### Phase 6: Overlay/text cache

Add text size caches in overlay cache structs.

Nametag cache stores:

- final label string
- text size
- scaled text size
- health color
- background rect

ItemESP cache stores:

- label string
- label size
- plate rect
- projected bounds

ChestESP cache stores:

- label string
- label size
- projected bounds

Pointers/Indicators cache stores:

- distance text
- text size
- arrow points if useful

Rules:

- No `ImGui::CalcTextSize` in per-entity loops unless cache miss.
- Cache invalidates on:
  - text changed
  - font size changed
  - module scale changed
  - display size changed for layout-sensitive elements

### Phase 7: Storage snapshot optimization

Update `StorageSnapshotManager`.

Changes:

- Keep current incremental scan model.
- Add non-storage tile class cache.
- Add fallback budget:
  - max `64` tile entities scanned per frame
  - max `8` block-name fallbacks per frame
- Use class checks first.
- Use block-name fallback only when class checks do not identify the tile and class is not known non-storage.
- Convert double chest merge to coordinate map.

Storage cache data:

```cpp
struct StorageSnapshot {
    int x, y, z;
    int w = 1;
    int h = 1;
    int d = 1;
    StorageType type;
    std::string label;
    uint32_t lastSeenScan = 0;
};
```

Rules:

- Remove stale entries only after a full scan pass.
- Keep rendering old cache while new scan is in progress.
- Never clear visible chests mid-scan.
- ChestESP should render from `g_storages` only.

### Phase 8: TargetManager rewrite

Add `TargetSnapshotManager`.

Data:

```cpp
struct TargetCandidate {
    std::string name;
    std::string normalizedName;

    double x, y, z;
    double eyeY;
    double distanceSq;

    float health;
    float yawDelta;
    float pitchDelta;
    float angleScore;

    bool friendPlayer;
    bool teamPlayer;
    bool bot;
    bool invisible;
    bool dead;
};
```

API:

```cpp
class TargetSnapshotManager {
public:
    static void BuildForTick(const TargetQuery& query);
    static bool FindBest(const TargetQuery& query, TargetCandidate& out);
};
```

TargetManager behavior:

- Prefer target snapshot data.
- Only resolve a `jobject` for the final selected target if the caller needs it.
- Cache Java list method IDs.
- Do distance culling before angle math.
- Do friend/team/name checks only if query requires them.
- Avoid `sqrt` unless needed for final display.

Rules:

- AimAssist output must feel the same.
- Friends middle-click must still toggle the intended nearby player.
- Target sorting modes must stay:
  - angle
  - distance
  - health

### Phase 9: Hotbar cache

Add `HotbarCache`.

Data:

```cpp
struct HotbarSlotInfo {
    std::string displayName;
    std::string lowerName;
    bool sword = false;
    bool axe = false;
    bool pickaxe = false;
    bool shovel = false;
    bool bow = false;
    bool pearl = false;
};
```

API:

```cpp
class HotbarCache {
public:
    static void Refresh(bool force = false);
    static int CurrentSlot();
    static const HotbarSlotInfo& Slot(int slot);
    static std::string ItemName(int slot);
};
```

Refresh rules:

- Refresh on first use.
- Refresh if `250ms` old.
- Refresh if current slot changed.
- Force refresh when AutoTool starts mining.
- Keep JNI inventory refs local only.

Update modules:

- AimAssist weapon-only uses cache.
- SprintReset weapon-only uses cache.
- Trajectories uses cache and only refreshes every few ticks.
- AutoTool scans cached hotbar names first.

### Phase 10: Render context cleanup

Update `BuildRenderFrameContext`.

Rules:

- It should be the only normal place reading:
  - world
  - local player
  - local position
  - local eye height
  - yaw/pitch
  - matrices
  - render origin
  - viewport
- Cache RenderManager field IDs.
- Cache Method.invoke method ID.
- Cache ActiveRenderInfo matrix access.
- No repeated reflection in render frames after first success.

Keep fallback behavior:

- ActiveRenderInfo first.
- Captured OpenGL matrices fallback.
- RenderManager camera fallback.
- Local player camera fallback.

### Phase 11: Performance debug upgrade

Update `RenderPerformance`.

Add:

- per-module average and max
- snapshot options logging
- player cache timing
- projection cache timing
- target snapshot timing
- hotbar cache timing
- text cache hit/miss
- world batch build/flush split
- storage fallback count

Output every `2s` only when enabled.

Config:

- Keep existing `performanceDebug` option.
- Default remains false.

No logging in hot loops when disabled.

## Detailed Module Behavior Requirements

### ESP

Must preserve:

- 3D boxes
- 2D boxes
- corner mode
- skeleton
- health bar
- dotted health
- color settings
- thickness settings
- max distance
- F5/zoom alignment

Optimization:

- Use `PlayerRenderCache`.
- Use shared world batch.
- Use shared projection cache.
- Skeleton should only request skeleton fields when enabled.
- Health should only request health when health bar enabled.
- Do not call `Math::WorldToScreen` in normal render path.

### Nametags

Must preserve:

- health text
- distance text
- background
- scale
- y offset
- max distance
- friend prefix/color
- target prefix/glow

Optimization:

- Use `PlayerRenderCache`.
- Store final label and text size in overlay cache.
- Recompute label only when:
  - name/friend/target changes
  - health display changes
  - rounded distance changes
  - settings change
- No per-frame JNI.
- No per-frame `CalcTextSize` for stable labels.

### Radar

Must preserve:

- draggable/resizable radar
- rotate-with-player setting
- distance labels
- current styling

Optimization:

- Use `PlayerRenderCache`.
- Use squared distance before `sqrt`.
- Only calculate `sqrt` when distance label is enabled or clamping requires it.
- Do not request names unless labels are changed to show names later.

### Pointers

Must preserve:

- out-of-FOV arrows
- range
- FOV
- radius
- size
- distance labels
- ignore friends
- ignore teams
- enemy/friend colors

Optimization:

- Use `PlayerRenderCache`.
- Only request friends if friend filter/color needs it.
- Only request teams if ignore teams is enabled.
- Cache arrow triangle points per player per frame.
- Cache distance label size.

### ItemESP

Must preserve:

- plate mode
- 2D box
- 3D box
- corner mode
- label
- count display
- highlight setting
- color/alpha
- range

Optimization:

- Use snapshot item data only.
- Use shared projection helper.
- Use shared world batch for 3D boxes.
- Cache item label text size.
- Item name format:
  - single item: `Name`
  - stack > 1: `Name [amount]`
- Do not request item label/count if only 3D box is enabled.

### ChestESP

Must preserve:

- normal chests
- trapped chests
- double chests
- ender chests
- 2D box
- 3D box
- fill alpha
- labels
- color/thickness/range

Optimization:

- Render only from storage cache.
- Improve storage scan fallback budget.
- Use shared projection helper.
- Use shared world batch.
- Cache label text sizes.
- Fix double chest merge with coordinate map.

### Indicators

Must preserve:

- fireball indicators
- pearl indicators
- arrow indicators
- incoming-only mode
- labels
- offscreen arrows
- color/alpha
- range

Optimization:

- Use projectile snapshots.
- Use shared projection helper.
- Use squared distance.
- Only request projectile motion if incoming-only is enabled.
- Cache label text sizes.

### Trajectories

Must preserve:

- bow path
- pearl path
- landing marker
- simulation ticks
- bow power
- color/thickness

Optimization:

- Use `HotbarCache`.
- Reuse path vector capacity.
- Use shared world batch.
- Do not query hotbar item name every render frame through JNI.

### AimAssist / Friends / TargetManager

Must preserve:

- AimAssist target choice
- mouse pressed setting
- weapon-only setting
- ignore teams
- ignore friends
- friend middle-click toggle
- friend notifications

Optimization:

- Use `TargetSnapshotManager`.
- Avoid duplicate `loadedEntityList` scans.
- Cache list method IDs.
- Avoid team/name calls unless needed.

## Acceptance Criteria

### Static checks

Run:

```powershell
rg -n "GetLoadedEntityList" DLL/src/core/modulehandler/modules DLL/src/core/rendering/menu DLL/src/core/managers
```

Expected:

- Direct scans only remain in:
  - snapshot managers
  - storage manager
  - target snapshot manager
  - optional playerlist cache
- Visual modules do not scan loaded entities directly.

Run:

```powershell
rg -n "Math::WorldToScreen" DLL/src/core/modulehandler/modules/visuals
```

Expected:

- No hot visual module uses it in normal render path.

Run:

```powershell
rg -n "WorldRenderBatch batch" DLL/src/core/modulehandler/modules/visuals
```

Expected:

- No visual module creates its own frame batch.
- Shared batch is used.

Run:

```powershell
rg -n "CalcTextSize" DLL/src/core/modulehandler/modules/visuals
```

Expected:

- No per-entity hot loop uses uncached text sizing.
- Any remaining calls are settings/UI or cache-miss paths.

### Build test

Run Release x64:

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" Mesh.sln /p:Configuration=Release /p:Platform=x64 /m
```

Expected:

- Build succeeds.
- No new warnings from changed code if avoidable.
- Debug config remains unchanged.

### In-game visual tests

Test in singleplayer and server lobby.

Required:

- Inject with no crash.
- Toggle all visual modules.
- ESP aligns in first person, F5, and zoom.
- Nametags stay above heads and do not drift.
- Radar dots match actual player positions.
- Pointers point to correct out-of-FOV players.
- ItemESP boxes stay glued to dropped items.
- ChestESP boxes stay glued to single and double chests.
- Indicators point to projectiles correctly.
- Trajectories still render path correctly.

### Lobby performance test

Scenario:

- 30+ players in lobby.
- Enable ESP, Nametags, Radar, Pointers.
- Enable performance debug.

Expected:

- Snapshot average below `1ms`.
- Player render cache average below `0.5ms`.
- Total visual average below `2ms`.
- No repeating spikes above `5ms`.

### Stress tests

Dropped items:

- 100 dropped items.
- ItemESP plate + label + box enabled.
- Expected overhead below `2ms`.

Storage:

- 200 tile entities.
- ChestESP enabled.
- Expected:
  - no scan spike above `3ms`
  - fallback budget respected
  - no visible chest flicker during scan refresh

Projectiles:

- Multiple arrows/pearls/fireballs.
- Indicators enabled.
- Expected:
  - no projection fallback spam
  - incoming-only works

Combat/update:

- AimAssist enabled with weapon-only.
- Friends middle-click enabled.
- 30+ player lobby.
- Expected:
  - no duplicate heavy scans per module
  - correct target selection
  - no stale friend/team state longer than cache TTL

## Implementation Order

1. Add improved perf instrumentation first so every later change can be measured.
2. Add snapshot tier options and remove unused `g_entities` duplication.
3. Add Entity SDK method/result caches.
4. Add shared projection helper.
5. Add `PlayerRenderCacheManager`.
6. Refactor ESP, Nametags, Radar, and Pointers to use player render cache.
7. Add global world render batch and refactor ESP/ItemESP/ChestESP/Trajectories.
8. Add overlay text-size caches.
9. Optimize StorageSnapshotManager fallback and double chest merge.
10. Add TargetSnapshotManager and update AimAssist/Friends.
11. Add HotbarCache and update hotbar-dependent modules.
12. Run full static/build/in-game performance tests.
13. Tune cache TTLs only if testing shows stale behavior or insufficient FPS gain.

## Files Expected To Change

Main systems:

- `DLL/src/core/managers/render_entity_snapshot_manager.*`
- `DLL/src/core/managers/storage_snapshot_manager.*`
- `DLL/src/core/managers/target_manager.h`
- `DLL/src/core/rendering/world_render_batch.*`
- `DLL/src/core/rendering/render_performance.*`
- `DLL/src/core/rendering/render_context.h`
- `DLL/src/core/modulehandler/modulebase.h`
- `DLL/src/core/modulehandler/modulehandler.cpp`
- `DLL/src/core/utilities/math/*`
- `DLL/src/core/utilities/item_utils.h`
- `DLL/src/core/sdk/net/minecraft/entity/Entity.*`

Visual modules:

- `ESP`
- `Nametags`
- `Radar`
- `Pointers`
- `ItemESP`
- `ChestESP`
- `Indicators`
- `Trajectories`

Combat/utility modules:

- `AimAssist`
- `Friends`
- `SprintReset`
- `AutoTool`

New files likely needed:

- `player_render_cache_manager.h/.cpp`
- `target_snapshot_manager.h/.cpp`
- `hotbar_cache.h/.cpp`
- `projection_helper.h/.cpp`
- optional `jni_entity_cache.h/.cpp`

## Safety Rules

- Do not change Velocity.
- Do not remove modules.
- Do not remove settings.
- Do not change default visual appearance unless needed to fix performance.
- Do not keep persistent local JNI refs.
- Do not keep Java entity objects inside C++ frame caches.
- Do not add per-frame reflection.
- Do not add per-frame logs unless performance debug is enabled.
- Do not use destructive git commands.
- Keep Debug build behavior unchanged.
- Keep Release x64 optimized settings.

## Assumptions

- The goal is optimizing the current C++ DLL, not continuing the old Forge rewrite plan.
- Current module behavior is considered functional and must be preserved.
- The priority is FPS stability in normal multiplayer lobbies with 30+ players.
- Visual accuracy is more important than removing features.
- Small cache TTLs are acceptable if they do not make friend/team/target updates feel stale.
- `plan.md` should become the implementation contract for this DLL performance rewrite.
