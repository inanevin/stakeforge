# Stakeforge Build, SDK & Workflow Guide

---

## 1. Locating Engine Headers & Sources

Read `Intermediate/Agent/sdk_paths.txt` in this project to find:

- **`sdk_root`**: Root of the installed Stakeforge SDK matching this project's editor build.
- **`engine_include_and_sources`**: Read-only copy of all `stakeforge_core` and `stakeforge_editor` headers and `.cpp` files (`<sdk_root>/include/sfg/`).
  - Public core APIs live under `core/` (`core/runtime/world/`, `core/runtime/resources/`, `core/runtime/physics/`, `core/runtime/ui/`, `core/audio/`, `core/math/`, `core/data/`, `core/reflection/`, `core/input/`, `core/io/`).
  - Public headers are documented with XML `/// <summary>` comments. Functions tagged `[Engine Internal]` are intended for engine internals rather than game code.
  - Editor APIs (for `Source/editor/`) live under `editor/` (`editor/ui/panels/editor_panel_registry.hpp`, `editor/ui/panels/editor_panel.hpp`, `editor/ui/panels/editor_theme.hpp`, `editor/ui/widgets/`).
- **`plugin_build_dir`**: The CMake build directory (`Intermediate/Plugin/<build_id>/<config>/`) containing:
  - `generation.log` — CMake configuration output.
  - `build.log` — Most recent MSVC build output from the editor's plugin compiler.
- **`mcp_exe`**: Path to the standalone `stakeforge_mcp.exe` stdio MCP bridge bundled in the SDK (`<sdk_root>/tools/mcp/stakeforge_mcp.exe`).

---

## 1.5 Stakeforge MCP Server (`.mcp.json` & `.codex/config.toml`)

Whenever Stakeforge Editor opens a project, it:
1. Registers `"stakeforge"` inside `<Project>/.mcp.json` (Claude Code / Cursor) and `[mcp_servers.stakeforge]` inside `<Project>/.codex/config.toml` (OpenAI Codex CLI), pointing to `stakeforge_mcp.exe --project <ProjectDir>` while preserving any other MCP servers or settings you already configured.
2. Starts a local Named Pipe server and writes `<Project>/Intermediate/editor_mcp.json` while the project is open (automatically cleaned up on close).

### Offline Capabilities (Editor Closed)
- **MCP Resources**: `stakeforge://agent/overview`, `stakeforge://agent/sdk_paths`, `stakeforge://agent/guides/*`, and `stakeforge://project/agents_md`.
- **`project_info`**: Returns local project/SDK paths with `editor_running: false`.

### Live Editor Tools (Editor Open)
- **Project, Settings, Plugin & Runtime Loop**:
  - `project_info` — Active main world, play session status, plugin state, and project/SDK paths.
  - `project_settings_get` / `project_settings_set` — Read and edit project settings (entity tags, physics collision layers & symmetric collision matrix, tick rates, shadow budgets, and rendering/GI settings).
  - `reflection_list_types` / `reflection_get_type` — Inspect all registered engine and game-plugin ECS components, resources, enums, and field schemas.
  - `logs_read` — Read recent engine/editor/game logs with sequence cursor and level/source/text filters.
  - `plugin_compile` / `plugin_reload` — Compile and hot-reload the C++ game plugin directly inside the running editor and retrieve full diagnostics + `build.log`.
  - `play_control` — Start, stop, pause, resume, deterministically step (`step`), or toggle `edit_mode` on Play-in-Editor.
  - `particle_control` — Target a root by `guid` or `name` with `action` set to `status`, `restart`, `pause`, `resume`, `seek` or `stop`. Descendants are included unless `include_children` is false. Use `seek` with `time_seconds` from 0 to 60 to pause on a fixed step before `viewport_capture`. Stop clears particles unless `clear_particles` is false. Results include per-emitter state, time, seed, live count and world-space bounds.
  - `viewport_capture` — Capture the main world viewport to a PNG under `Intermediate/Agent/captures/` for visual verification.
  - `project_cook` — Compile the `Packaged` plugin and cook a standalone game package into `Cooked/`.
- **Scene, Entities, Components & Prefabs (Undo-Safe)**:
  - `world_load` / `world_save` — Switch active worlds and save the main world.
  - `entity_list` / `entity_get` / `entity_create` / `entity_delete` / `entity_duplicate` / `entity_reparent` / `entity_set_transform` — Full scene-graph authoring with local/world transforms, presets, and initial components.
  - `component_add` / `component_remove` / `component_get` / `component_set` — Inspect and patch any reflected engine or game-plugin ECS component via JSON.
  - `prefab_spawn` / `prefab_create` — Instantiate prefabs into the scene or turn an entity hierarchy into a prefab asset.
- **Assets, Import, Ragdoll & Sequencer**:
  - `asset_list` / `asset_get` / `asset_create` / `asset_update` / `asset_move` / `asset_rename` / `asset_delete` / `asset_recook` — Manage folders and all built-in assets (materials, shaders, worlds, physics materials, animation libraries, data tables, curves, widgets, etc.) with automatic re-cook/reload.
  - `asset_import` — Import external source files (`.glb`, `.png`, `.hdr`, `.mp3`, `.wav`, `.ttf`, etc.) through the editor importer.
  - `ragdoll_create` — Auto-generate a ragdoll from a skeleton asset (returning the generated `ragdoll_def_t` + skeleton joint table for subsequent edits via `asset_update`).
  - `sequencer_get` / `sequencer_control` / `sequencer_edit` / `sequencer_bind_slot` / `sequencer_track` / `sequencer_markers` — Inspect and control the live Sequencer panel (open/close, select player, scrub `cursor_time`, toggle `preview_camera`, play/pause, loop, snap, auto-key) and author sequence assets end-to-end (actor slot bindings, all 9 track kinds including reflected properties by component/field name, animation/audio clips, particle triggers, look-at, spline paths, camera cuts with smooth blends, and typed custom events).
  - `widget_get` / `widget_add_node` / `widget_set_node` / `widget_reparent_node` / `widget_delete_node` — Author UI widget asset hierarchies using built-in control templates (`container`, `rect`, `text`, `image`, `button`, `checkbox`, `slider`, `progress_bar`, `scroll_area`, with recursive `children` support and undo-safe live Widget Editor sync).
- **World Blockout Brushes (Undo-Safe)**:
  - `blockout_list` / `blockout_get` — Inspect all parametric blockout brushes with shapes, materials, derived mesh/collision GUIDs, and evaluated mesh/collider statistics.
  - `blockout_create_brush` / `blockout_update` — Create and edit parametric whitebox brushes (`box`, `ramp`, `stairs`, `cylinder`, `arch`, `poly_extrude`) with transforms, UVs, material slots, and auto-colliders.
  - `blockout_bake` — Bake a blockout brush into permanent `.sfg_mesh` / `.sfg_col` / `.sfg_asset` files under `assets/blockout/`.
  - `blockout_tool_state` — Read or toggle interactive viewport Blockout Mode and active brush placement tool.

---

## 2. Build Configurations (`Debug` vs. `Packaged`)

The generated Visual Studio solution has two configurations:

| Configuration | `SFG_EDITOR` Defined? | `Source/editor/*` Compiled? | Links `Stakeforge::editor`? | Used By |
| --- | --- | --- | --- | --- |
| `<SDK Config>` (e.g. `Debug`, `RelWithDebInfo`, `Release`) | Yes | Yes | Yes | Running Stakeforge Editor (hot-reload) |
| `Packaged` | No | No (excluded) | No | Standalone cooked game build |

**Always verify both mental models when writing C++**:
- Any code referencing `<sfg/editor/...>` headers must live under `Source/editor/` or inside `#ifdef SFG_EDITOR`.
- Do not include `<sfg/editor/...>` from gameplay headers under `Source/` without `#ifdef SFG_EDITOR`.

---

## 3. Building & Diagnosing C++ Changes

- **CMake auto-discovery**: `Source/CMakeLists.txt` uses `file(GLOB_RECURSE ... CONFIGURE_DEPENDS ...)`, so adding new `.hpp`/`.cpp` files under `Source/` or `Source/editor/` is picked up automatically on the next build.
- **Building from CLI** (when verifying compilation outside the editor):
  Use the `cmake_exe` and `plugin_build_dir` from `Intermediate/Agent/sdk_paths.txt`:
  ```powershell
  & "<cmake_exe>" --build "<plugin_build_dir>" --config <configuration> -- /m
  ```
  *(Note: If the editor currently has the game plugin DLL loaded, trigger Compile/Reload from the editor so it unloads and hot-reloads cleanly rather than hitting a DLL file lock.)*
- **Reading errors**: If a plugin compile fails inside the editor, inspect `<plugin_build_dir>/build.log` for full MSVC diagnostics.

---

## 4. Recommended Git Ignore Entries for Game Projects

Keep generated and machine-local directories out of source control:

```gitignore
.codex/
.mcp.json
Cache/
Cooked/
Intermediate/
Library/
```

`Intermediate/Agent/` is automatically refreshed by the editor whenever the project opens on a new machine or after a Stakeforge SDK upgrade.

---

## 5. Verification Checklist After C++ Edits

1. Every new ECS component or reflected struct is trivially copyable, standard layout, has `SFG_DEFINE_TYPE_ID(...)` in `namespace sfg`, and is registered in `game_plugin_type_registry_t::register_types` (or `game_editor_type_registry_t::register_types` for editor-only types).
2. All `sfg::` null sentinels (`sfg::NULL_ENTITY_ID`, `sfg::NULL_ENTITY_GUID`, `sfg::NULL_RESOURCE_HANDLE`) are properly namespace-qualified inside `namespace game`.
3. Any editor-only code is under `Source/editor/` or guarded by `#ifdef SFG_EDITOR`, and any panel/resource registered in `load()` is unregistered in `unload()`.
4. `Packaged` configuration remains free of `Stakeforge::editor` dependencies.
