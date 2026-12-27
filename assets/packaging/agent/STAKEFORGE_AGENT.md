# Stakeforge Engine — Agent Guide

This workspace is a **Stakeforge Engine** game project. Your game code compiles into a C++ plugin DLL loaded by the Stakeforge editor (with hot-reload) and by the standalone game runtime.

Read `Intermediate/Agent/sdk_paths.txt` to find the exact local paths for this machine's Stakeforge SDK, including the read-only engine headers and sources (`stakeforge_sdk/include/sfg/`).

---

## Project Layout

| Path | Committed to Git? | Purpose |
| --- | --- | --- |
| `<Project>.sfg_proj` | Yes | Project settings, rendering/physics defaults, editor layout |
| `Source/` | Yes | Game plugin C++ sources (`CMakeLists.txt`, components, gameplay, reflection) |
| `Source/editor/` | Yes | Editor-only C++ code (panels, edit-time tools) — automatically stripped from `Packaged` builds |
| `assets/` | Yes | Project assets (`.sfg_asset` descriptors, `.hlsl` shaders, imported source files) |
| `AGENTS.md` | Yes | Project-specific agent instructions (owned by the game developer) |
| `.mcp.json` | No | Machine-local MCP server registration (`stakeforge`) auto-updated by the editor (Claude Code / Cursor) |
| `.codex/config.toml` | No | Machine-local Codex CLI MCP server registration (`[mcp_servers.stakeforge]`) auto-updated by the editor |
| `Intermediate/` | No | Generated VS solution, CMake/compiler logs (`generation.log`, `build.log`), MCP discovery (`editor_mcp.json`), and synced `Agent/` docs |
| `Cache/` | No | Cooked binary asset cache managed by the editor — **never edit directly** |
| `Cooked/` | No | Packaged game build output — **never edit directly** |
| `Library/` | No | Compiled game plugin DLL outputs — **never edit directly** |

---

## Non-Negotiable Engine Rules

1. **Coordinate System & Units**: Right-handed Y-up: `right = (+1, 0, 0)`, `up = (0, +1, 0)`, `forward = (0, 0, -1)`. Distances are in meters, rotations are quaternions (`sfg::quat_t`), angles in API parameters are labeled (`*_degrees` vs radians).
2. **ECS Components Must Be POD**: Any component or nested struct registered with `plugin_type_schema_t` must be `std::is_trivially_copyable_v<T>` and `std::is_standard_layout_v<T>`, and must declare `SFG_DEFINE_TYPE_ID(game::my_type_t)` inside `namespace sfg`.
3. **Null Sentinels**: Use `sfg::NULL_ENTITY_ID`, `sfg::NULL_ENTITY_GUID`, `sfg::NULL_RESOURCE_HANDLE`, and `NULL_SID` (they are `static inline constexpr` inside `namespace sfg`, except `NULL_SID` which is a macro).
4. **Fixed-Step vs. Per-Frame Ticks**:
   - Fixed-step order per simulation step: `tick_logic` -> physics -> `tick_post_physics` -> skeletal animation -> `tick_post_animation` -> world events -> `tick_post`.
   - Variable-rate per-frame update: `update(world)` (once per rendered frame).
   - Edit-time tick (not playing): `editor_tick(world, dt)` (editor builds only).
5. **Editor-Only Isolation**: Keep editor-only headers and `.cpp` files under `Source/editor/` and guard any editor calls in shared files with `#ifdef SFG_EDITOR`. `Packaged` builds do not define `SFG_EDITOR`, do not compile `Source/editor/*`, and do not link `Stakeforge::editor`.
6. **Hot-Reload Hygiene**: Register editor panels, hooks, or plugin-wide state in `game::load()` and unregister/clean them up symmetrically in `game::unload()`.
7. **Logging**: Use `SFG_GAME_INFO(...)`, `SFG_GAME_WARN(...)`, `SFG_GAME_ERR(...)` (fmt-style `{0}`, `{1}` placeholders) from `<sfg/core/io/log.hpp>`.
8. **Asset Safety**:
   - Do **not** invent random `.sfg_asset` files for binary/imported types (`.glb` models, `.png`/`.jpg` textures, `.hdr` cubemaps, `.mp3` audio, `.ttf` fonts) without running through the editor importer.
   - Do **not** manually edit `Cache/`, `Cooked/`, `Library/`, or binary blobs (`.sfg_mesh`, `.sfg_anim`, `.sfg_col`).
   - Do **not** break or duplicate 64-bit asset/entity GUIDs when editing JSON assets.

---

## Detailed Guides (Read Only What You Need)

All guides are synced into `Intermediate/Agent/guides/` alongside this file (and exposed as MCP resources `stakeforge://agent/guides/<name>`):

- **`guides/cpp_plugin.md`** — Plugin callbacks, `world_t` & ECS queries (`ecs_t::inner_join`), reflection registration (`plugin_type_schema_t`), math/containers, and starter plugin layout.
- **`guides/assets_and_formats.md`** — `.sfg_asset` envelope, all 19 built-in asset types, world/prefab JSON contracts, UI widget JSON layout/paint schema, and default asset GUIDs.
- **`guides/editor_and_workflows.md`** — `Debug` vs. `Packaged` builds, Stakeforge MCP server (`.mcp.json` / `.codex/config.toml`) & full live tool index, reading build logs, and SDK header paths.
- **`guides/shaders_and_materials.md`** — DXC SM 6.6 / HLSL 2021 rules, global root constants & static samplers, bindless helpers, `SFG_MATERIAL_*` macros & cbuffer packing, pass hooks (GBuffer, forward, decals, sprites, particles, lines, skybox), and `custom_shader` cooking (`cook_custom_shader`).
- **`guides/rendering_and_postprocess.md`** — `world_renderer_t` vs. `stock_world_renderer_t` pipeline, extending the stock renderer via composition, injecting pre-tonemap / post-tonemap / post-finalize post-process passes, exact render target states & view indices, and threading/GPU lifetime rules.
- **`guides/physics_and_characters.md`** — Exact fixed-step & per-frame tick ordering, `physics_world_t` & Jolt components, `component_character_mover_t` rotation/position ownership rules, kinematic moving platforms, sensor & query filter traps, constraints, vehicles, ragdolls, and collider scaling rules.
- **`guides/animation_and_audio.md`** — `animation_processor_t` state machines, layers, 1D/2D blend spaces, notifies, bone sockets, `in_place` motion & ragdoll takeover; `audio_engine_t` & `world_audio_controller_t`, buses, resident vs. streamed audio, 3D listeners, and `time_scale`/pause rules.
- **`guides/sequencer.md`** — World Sequencer asset & binding model, all 9 track kinds (transforms, spline paths, look-at, animation clips, reflected properties, audio/particle triggers), camera cuts & blends, typed custom events, runtime C++ callbacks, and end-to-end MCP authoring + preview workflows.
- **`guides/editor_extensions_and_assets.md`** — Custom dockable editor panels (`editor_panel_t`), reusable editor widgets, draw-order batching, custom asset types & importers (`cook_fn`, 256×144 thumbnails), undo/redo commands, and mandatory hot-reload cleanup.
- **`guides/gameplay_systems.md`** — UI Canvas runtime (`world_canvas_controller_t`), Sequencer runtime (`world_sequence_controller_t`), Particles (`world_particle_simulation_t`), event-driven Input & `world_screen_t`, and deferred `world_t::load_level`.
