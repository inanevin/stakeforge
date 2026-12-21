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
