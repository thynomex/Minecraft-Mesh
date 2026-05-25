# Mesh-JNI

Mesh-JNI is a native C++ research client for Minecraft 1.8.9. It is built as a Windows DLL with a small injector project and focuses on runtime SDK mapping, OpenGL/ImGui rendering, module management, and client compatibility across vanilla, Lunar, and Badlion-style 1.8.9 environments.

This repository is intended for educational reverse-engineering and client-mod architecture study.

<img width="1382" height="780" alt="image" src="https://github.com/user-attachments/assets/d531e824-26f1-4541-ac60-de85a5433c75" />

## Technical Overview

The solution contains two Visual Studio projects:

- `DLL/`: the main Mesh runtime, compiled as `Mesh.dll`.
- `Injector/`: a launcher/injection helper, compiled as `MeshInj.exe`.

The DLL attaches to the running JVM, resolves Minecraft classes and fields through JNI, hooks the OpenGL swap path, and renders an ImGui-based menu and overlay. Gameplay and visual modules are registered through a central module manager and operate against copied frame snapshots where possible to reduce JNI work in hot render paths.

## Core Architecture

### JVM and SDK Layer

The SDK layer lives under `DLL/src/core/sdk/`. It wraps Minecraft and Java objects behind small C++ helper APIs:

- `Minecraft`: client instance, world, player, timer, current screen, mouse-over target, game settings.
- `World`: loaded entity and tile-entity lists.
- `Entity`, `EntityLivingBase`, `EntityPlayer`, `EntityPlayerSP`: position, rotation, health, state, team/name data.
- `Vec3`: vector access for ray and mouse-over calculations.
- `GameSettings`: keybind and option access.

`mapping_resolver.cpp` is the central compatibility layer. It stores known class aliases and resolves fields/methods through multiple naming schemes, including MCP/deobfuscated names, vanilla 1.8.9 obfuscated names, and fallback reflective lookups. This avoids scattering hardcoded mappings across modules.

### Rendering Pipeline

Rendering is handled in `DLL/src/core/rendering/`:

- `uirendering.cpp` hooks `wglSwapBuffers` and captures frame state.
- `render_context.h` defines `RenderFrameContext`, shared by render modules.
- `world_render_batch.cpp` batches world-space primitives such as boxes, lines, filled boxes, and line strips.
- `projection_helper.cpp` projects cached 3D data into screen-space bounds.
- `notification_manager.cpp` handles global UI notifications.

World visuals use camera-relative OpenGL state and cached matrices where possible. Overlay visuals use projected bounds built from the same frame context, which keeps ESP, nametags, item labels, and other overlays aligned during movement, F5, and zoom.

### Snapshot Managers

The manager layer under `DLL/src/core/managers/` reduces repeated JNI scans:

- `RenderEntitySnapshotManager`: scans `loadedEntityList` once per frame and copies player, item, and projectile data into C++ structs.
- `PlayerRenderCacheManager`: caches projected player bounds and label data for overlay modules.
- `StorageSnapshotManager`: incrementally scans tile entities for chests and ender chests instead of doing a full scan every render call.
- `TargetSnapshotManager`: tracks target/friend state used by visual modules.
- `AntiBot`, `Friends`, `Teams`, and target managers provide shared filtering state.

Modules should prefer these snapshots over direct per-frame JNI entity scans.

## Modules

Registered modules are defined in `DLL/src/core/modulehandler/register_modules.cpp`.

### Combat

- `Velocity`
- `AutoClicker`
- `AimAssist`
- `SprintReset`
- `HitSelect`

### Movement

- `Sprint`
- `FastPlace`
- `SnapTap`
- `BridgeAssist`

### Visuals

- `ArrayList`
- `FullBright`
- `Watermark`
- `ESP`
- `Nametags`
- `Radar`
- `ItemESP`
- `ChestESP`
- `BlockESP`
- `Pointers`
- `Indicators`
- `Trajectories`

### Utility

- `Friends`
- `Teams`
- `AutoTool`
- `AntiBot`

## Compatibility Notes

Mesh targets Minecraft 1.8.9-era clients. Compatibility is handled by resolving runtime names dynamically instead of assuming one fixed mapping set. The resolver currently covers key Minecraft, entity, world, inventory, item, render, tile entity, networking, and projectile classes.

Important compatibility goals:

- Vanilla 1.8.9 mappings remain supported.
- Lunar-style remapped environments are handled through alias resolution.
- Badlion-style differences are handled through broader class/member lookup and reflection fallbacks.
- Visual modules rely on shared render snapshots so compatibility fixes in the SDK propagate across ESP, nametags, radar, pointers, item/chest/block ESP, indicators, and trajectories.

## Build

Open `Mesh.sln` in Visual Studio and build `Release|x64`, or use MSBuild:

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" Mesh.sln /p:Configuration=Release /p:Platform=x64 /m
```

Release output:

- `bin/Release/Mesh.dll`
- `bin/Release/MeshInj.exe`

The project expects a Windows C++ toolchain and a Java 8 JDK with JNI headers available.

## Runtime Files

Mesh writes runtime logs and configuration data under:

```text
%APPDATA%\MeshClient\
```

The main log file is:

```text
%APPDATA%\MeshClient\Mesh.log
```

This log is important for diagnosing mapping failures, render-context failures, module load state, and client-specific behavior.

## Development Notes

- Keep mapping logic centralized in `mapping_resolver.*`.
- Avoid direct `FindClass`, `GetFieldID`, and `GetMethodID` calls inside hot render loops.
- Prefer shared snapshots for visual modules.
- Use `WorldRenderBatch` for world-space render primitives instead of per-entity OpenGL state changes.
- Keep cursor and input ownership isolated to the menu path so Minecraft screens keep normal mouse behavior.
- Preserve Release x64 build health after mapping or render changes.

## Repository Layout

```text
DLL/                         Main native runtime
Injector/                    Injection helper project
ext/                         Third-party dependencies
bin/                         Build output
obj/                         Intermediate build output
mesh_*.png, mesh.svg         Mesh icon assets
Mesh.sln                     Visual Studio solution
plan.md                      Current technical planning notes
```
