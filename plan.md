# Mesh Forge Rewrite Plan

## Summary

Rewrite Mesh from the current C++ injector/DLL into a pure Minecraft Forge 1.8.9 Java mod.

Target Forge `1.8.9-11.15.1.2318`, using the official 1.8.9 MDK and Gradle setup from Forge downloads. Keep newer server protocol support through optional ViaForge integration, not Lunar or Badlion injection.

Forge 1.8.9 latest/recommended is `11.15.1.2318` per Forge downloads. ViaForge documents Forge client support for `1.8.9 / 1.12.2`, but the repo is archived, so treat it as optional compatibility.

Sources:

- https://files.minecraftforge.net/net/minecraftforge/forge/index_1.8.9.html
- https://github.com/ViaVersion/ViaForge

## Key Architecture

- Add a new Java Forge mod workspace, preferably `ForgeMod/`.
- Leave current `DLL/` and `Injector/` untouched until the Java mod reaches feature parity.
- Use Java 8.
- Use ForgeGradle and the Forge 1.8.9 MDK.
- Use package `mesh.client`.
- Use mod id `mesh`.
- Use mod name `Mesh Client`.
- Use version `1.0`.
- Replace JNI and mapping code with direct Forge/Minecraft APIs:
  - `Minecraft.getMinecraft()`
  - `mc.theWorld`
  - `mc.thePlayer`
  - `world.loadedEntityList`
  - Forge events:
    - `ClientTickEvent`
    - `RenderGameOverlayEvent`
    - `RenderWorldLastEvent`
    - `GuiScreenEvent`
    - `InputEvent.KeyInputEvent`
- Use Forge events first.
- Only add Netty channel handlers for packet-level modules that cannot be done safely through Forge APIs.
- Drop Lunar and Badlion support completely.
- Compatibility target is vanilla Forge 1.8.9 plus normal Forge mods.

## Module System

Implement a `Module` base class with:

- `name`
- `description`
- `category`
- `enabled`
- `keybind`
- lifecycle methods:
  - `onEnable`
  - `onDisable`
  - `onTick`
  - `onRender2D`
  - `onRender3D`
  - `onPacketSend`
  - `onPacketReceive`
- settings list:
  - `BooleanSetting`
  - `NumberSetting`
  - `ModeSetting`
  - `ColorSetting`
  - `BindSetting`

Categories:

- `Combat`
  - Velocity
  - AutoClicker
- `Movement`
  - Sprint
  - FastPlace
  - BridgeAssist
  - SnapTap
- `Visuals`
  - ESP
  - Nametags
  - Radar
  - FullBright
  - Watermark
  - ArrayList
- `Config`
  - config UI
  - save/load controls

Keybind rules:

- Keybinds are global client config only.
- Module setting configs must not save keybinds.
- Disable keybind toggles while the click GUI is open.

## Rendering And HUD

Replace injected ImGui/OpenGL hooks with Forge rendering:

- 2D UI/HUD: `RenderGameOverlayEvent.Post`
- ESP/world render: `RenderWorldLastEvent`
- Use `partialTicks` from the event.
- Use `RenderManager.viewerPosX`, `viewerPosY`, and `viewerPosZ` for camera-relative rendering.

ESP should render in-world first:

- 3D boxes with corner option.
- Skeleton using player model rotation fields and limb swing fields.
- Health bar on the left side, normal or dotted.
- 2D projected box/nametag derived from the same `RenderWorldLastEvent` camera state.

Rendering rules:

- Avoid custom world-to-screen matrix hacks where possible.
- Use camera-relative OpenGL world drawing for boxes and skeletons.
- Only project to 2D for HUD elements that must be screen-space.

HUD elements:

- Draggable and resizable while click GUI is open.
- Watermark uses Mesh PNG/SVG asset converted to texture.
- Radar uses player yaw-corrected coordinates and supports drag/resize.

## Click GUI

Implement a Forge `GuiScreen` click GUI, not an overlay input hook.

Opening the menu calls:

```java
mc.displayGuiScreen(new MeshClickGui());
```

Minecraft then owns cursor behavior correctly.

GUI layout:

- Left icon category bar.
- Center module list.
- Right settings panel.
- Bottom/config panel for config actions.
- Use Mesh green as primary accent.
- Category icons are actual icon textures/glyphs, not letter circles.

Bind system:

- Small bind box beside module name.
- Middle click or bind box starts listening.
- Escape clears bind.
- No default binds except the menu key if needed.

## Config System

Store config under:

```text
.minecraft/config/mesh/
```

`client.json` stores:

- keybinds
- HUD positions/sizes
- GUI size/position
- global client options

`configs/*.json` stores:

- module enabled states
- module setting values
- server base address metadata
- no keybinds

Config GUI:

- List configs.
- Create with custom name.
- Save current config.
- Overwrite existing only after confirmation.
- Load selected config.
- Toggle between general configs and server-filtered configs.

Server base address:

- Read from `mc.getCurrentServerData().serverIP`.
- Normalize by:
  - lowercase
  - strip path
  - strip port

## Protocol Support

- Default protocol target is normal Forge 1.8.9.
- Add optional ViaForge integration:
  - detect ViaForge classes at runtime
  - if present, expose selected protocol version in config/menu
  - if missing, show `ViaForge not installed` and keep normal 1.8.9 behavior
- Do not bundle ViaForge by default because ViaForge is GPL-3.0 and archived.
- Do not implement a custom protocol translator in Mesh v1.

## Feature Port Notes

FastPlace:

- Set `Minecraft.rightClickDelayTimer = configuredDelay` on client tick when enabled.

BridgeAssist:

- Use block checks below/around player.
- Control `KeyBinding.setKeyBindState(sneakKey, true/false)`.

Sprint/SnapTap:

- Use key states and player movement fields through Forge tick events.

Velocity Delayed:

- Use a Netty pipeline handler on the Forge client network channel.
- Delay confirm transaction packets only.

FullBright:

- Manage gamma setting.
- Restore previous gamma on disable.

AutoClicker:

- Keep Windows message clicking out of the Forge rewrite if possible.
- Prefer Minecraft click methods/keybind state.
- Use clear cooldown/randomization settings.

## Build And Migration

New Gradle tasks:

```powershell
gradlew setupDecompWorkspace
gradlew build
```

Output jar:

```text
ForgeMod/build/libs/
```

Keep the current C++ project buildable during migration.

Port in phases:

1. Forge workspace boots in 1.8.9 and shows watermark.
2. Module/config system works.
3. Click GUI works with cursor capture solved.
4. Visual modules ported and stable.
5. Movement/combat modules ported.
6. Optional ViaForge detection/config added.
7. Old injector/DLL archived only after feature parity.

## Test Plan

- Launch Forge 1.8.9 clean profile with only Mesh.
- Launch Forge 1.8.9 with ViaForge installed.
- Join local/singleplayer world:
  - no crash
  - modules load
  - config saves
- Join 1.8.9 server:
  - ESP/Nametags/Radar align while moving
  - F5 works
  - zoom works
  - GUI open/closed works
- Join newer server through ViaForge:
  - movement stays stable
  - ESP stays stable
  - nametags stay stable
  - inventory stays stable
  - packets stay stable
- GUI test:
  - cursor visible
  - clicks captured
  - keybinds do not toggle modules while menu is open
- Config test:
  - client keybinds persist globally
  - module configs save/load values and enabled states without overwriting binds
- Performance test:
  - ESP with 50+ entities should not cause major FPS drop
  - avoid per-frame reflection in render loops

## Assumptions

- Rewrite preserves all current modules.
- Forge events are preferred over mixins/reflection.
- ViaForge is optional, not bundled.
- Lunar/Badlion support is intentionally removed.
- `plan.md` is the migration contract for the Forge rewrite.
