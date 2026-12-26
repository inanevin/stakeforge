# Stakeforge C++ Game Plugin Guide

Use this guide when writing or modifying C++ code under `Source/`. For exact signatures and XML doc comments, inspect the read-only engine headers located at the `engine_include_and_sources` path in `Intermediate/Agent/sdk_paths.txt`.

---

## 1. Plugin Entry Point & Lifecycle

`Source/game_plugin.cpp` exports `sfg_get_game_plugin_callbacks(u32 api_version, sfg::game_plugin_callbacks_t& callbacks)` using `SFG_GAME_PLUGIN_ENTRY`:

- Must check `api_version != sfg::GAME_PLUGIN_API_VERSION` and return `false` on mismatch.
- All callbacks in `sfg::game_plugin_callbacks_t` must be non-null except `cook_custom_shader`, `get_world_config`, and the optional paired `create_world_renderer` / `destroy_world_renderer`.
- `load()` runs once when the plugin DLL activates (including after hot-reload).
- `unload()` runs immediately before unload or hot-reload. Always mirror `load()` cleanup here (e.g., unregistering custom editor panels).

### World Lifecycle & Tick Order

Implemented on `game::game_world_t` (`Source/game_world.hpp` / `.cpp`):

1. `get_world_config(type, render_resolution, config)` — Optional hook before world creation (`world_config_type_e::main` or `preview`). `config` is pre-filled with engine defaults. Return `true` to apply edits (must keep `config.world.render_resolution == config.render_context.size`), or `false` to keep defaults.
2. `begin_play(world)` — Called once when play starts.
3. **Per fixed simulation step** (`dt` in seconds):
   - `tick_logic(world, dt)` — Gameplay logic before physics.
   - *(Engine steps physics)*
   - `tick_post_physics(world, dt)` — Read physics transforms, velocities, contacts.
   - *(Engine evaluates skeletal animations)*
   - `tick_post_animation(world, dt)` — Post-animation logic (e.g., bone sockets).
   - *(Engine dispatches `physics_contact`, `animation_event`, `sequence_started`, `sequence_finished`, `sequence_event`, `canvas_event`)*
   - `tick_post(world, dt)` — Late fixed-step tick.
4. **Per rendered frame**: `update(world)` — Variable-rate update (camera smoothing, HUD, debug draw).
5. `end_play(world)` — Called once when play stops.
6. **Input callbacks**: `key_event`, `mouse_button_event`, `mouse_move_event`, `mouse_wheel_event`, `focus_event`.

---

## 2. Working With `sfg::world_t` & ECS

Include `<sfg/core/runtime/world/world.hpp>` and `<sfg/core/runtime/world/engine_components.hpp>` (and `<sfg/core/runtime/world/ecs.hpp>` for queries).

### Entities, GUIDs & Transforms

- `sfg::entity_id_t` (`u32`) is a runtime slot ID within a `world_t` (invalid sentinel: `sfg::NULL_ENTITY_ID`).
- `sfg::entity_guid_t` (`u64`) persists for ordinary world entities and prefab instance roots. Children get fresh GUIDs on spawn (invalid sentinel: `sfg::NULL_ENTITY_GUID`).
- Lookup: `world.find_by_guid(guid)`, `world.get_entity_guid(entity)`, `world.is_alive(entity)`.
- Creation/destruction: `world.create_entity("name")`, `world.destroy_entity(entity)`.
- Hierarchy: `world.attach_to(child, parent)`, `world.detach_from_parent(child)`, `world.get_entity_parent(entity)`.
- Transforms: `world.get_entity_pos_local` / `set_entity_pos_local`, `get_entity_rot_local` / `set_entity_rot_local`, `get_entity_scale_local` / `set_entity_scale_local`, `get_entity_pos_abs` / `set_entity_pos_abs`, `get_entity_rot_abs` / `set_entity_rot_abs`, `get_entity_scale_abs` / `set_entity_scale_abs`.
- Include `<sfg/core/runtime/resources/world_cook.hpp>` and use `sfg::world_cooker_t::spawn_prefab(world, prefab_handle)` to instantiate a linked prefab. The call loads the prefab and synchronizes its component resources.
- Call `sfg::world_util_t::sync_resources(world)` on the main thread once after a batch that adds, edits or removes resource-bearing components, including entity deletion.

### Component Tables & Queries

Access typed component tables from `world_t`:

```cpp
sfg::ecs_component_table_t&       my_table        = world.get_component_table<game::component_example_t>();
const sfg::ecs_component_table_t& transform_table = world.get_component_table<sfg::component_system_transform_t>();
const sfg::ecs_component_table_t& alive_table     = world.get_component_table<sfg::component_alive_t>();
const sfg::ecs_component_table_t& disabled_table  = world.get_component_table<sfg::component_disabled_t>();
```

- **Const-correctness**:
  - Use `get_as<T>(id)` / `find_as<T>(id)` on a **non-const** `ecs_component_table_t&` when mutating.
  - Use `get_as_const<T>(id)` / `find_as_const<T>(id)` on a `const ecs_component_table_t&` when reading.
  - Adding/removing: `table.add_as<T>(id)`, `table.add_or_get_as<T>(id)`, `table.remove(id)`, `table.has(id)`.

- **Multi-table query (`ecs_t::inner_join`)**:
  - Prefix a table ref with `!` to exclude entities having that component (e.g., `!disabled_table.ref()`).
  - Prefix with `~` for an optional component table (`row.has(idx)` / `row.find<T>(idx)`).
  - For read-only iteration use `for (const sfg::ecs_query_row_t& row : ...)` and `row.get<T>(index)`.
  - For mutating iteration use `for (sfg::ecs_query_row_t row : ...)` (non-const) and `row.get_mutable<T>(index)`.

```cpp
const sfg::ecs_component_table_ref_t refs[] = {
    my_table.ref(),
    transform_table.ref(),
    alive_table.ref(),
    !disabled_table.ref(),
};

for (sfg::ecs_query_row_t row : sfg::ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
{
    game::component_example_t&              comp = row.get_mutable<game::component_example_t>(0);
    const sfg::component_system_transform_t& xform = row.get<sfg::component_system_transform_t>(1);
    // ...
}
```

### World Subsystems (Accessible From `world_t`)

- Physics: `world.get_physics_world()` (raycasts, shape casts, forces/impulses, character movement, ragdoll activation).
- Audio: `world.get_audio_controller()` and `sfg::audio_engine_t::get()`.
- Animation: `world.get_animation_processor()` (animation library parameters, triggers, clip playback).
- Canvas UI: `world.get_canvas_controller()` (in-world and screen-space UI canvases & widget queries).
- Sequences: `world.get_sequence_controller()` (timeline playback control).
- Debug Draw: `world.get_debug_draw()` (lines, boxes, spheres, capsules, text — visible in editor and debug builds).
- Screen / Cursor: `world.get_screen()` (viewport size, cursor confinement/visibility, screen-to-world rays).

---

## 3. Defining & Registering Components (Reflection)

See `Source/game_components.hpp` and `Source/game_plugin_type_registry.cpp` for a complete working example of every supported field type.

### Requirements

1. **POD layout**: Structs must satisfy `std::is_trivially_copyable_v<T>` and `std::is_standard_layout_v<T>`.
   - Do **not** put `sfg::string_t` or `sfg::vector_t` inside an ECS component!
   - Use fixed `char label[N] = "";` (`reflected_value_type_e::char_array`) for strings.
   - Use fixed arrays `T items[N] = {};` (`reflection_container_ops_t::array_ops<T, N>(...)`) or inline sized arrays `{ size_t count; T values[CAPACITY]; }` (`reflection_container_ops_t::sized_array_ops<...>(...)`) for lists.
2. **Type ID**: Declare `SFG_DEFINE_TYPE_ID(game::my_type_t);` inside `namespace sfg { ... }` for every reflected enum, nested struct, and component.
3. **Registration order** in `game_plugin_type_registry_t::register_types(sfg::plugin_type_schema_t& schema)`:
   - Register enums (`reflected_type_flag_enum`) and nested structs **before** components that reference them.
   - Register ECS components with `.flags = sfg::reflected_type_flag_component`.
   - Use `.sub_type_id = sfg::REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID` (`u64`) for entity references (automatically remapped on prefab instantiation and gets an entity picker in the inspector).
   - Use `.sub_type_id = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_*` (`u64`, from `<sfg/core/runtime/resources/resource_type.hpp>`) for asset handles (gets a typed asset picker and automatic dependency scanning).

---

## 4. Editor Extensions & Custom Shaders

### Custom Editor Panels (`Source/editor/`)

See `Source/editor/game_editor.cpp` and `Source/editor/game_editor_example_panel.hpp` / `.cpp`:

- Place editor-only sources under `Source/editor/` — `CMakeLists.txt` automatically excludes `Source/editor/*` from `Packaged` builds.
- Subclass `sfg::editor_panel_t`, define a stable `PANEL_TYPE_ID = sfg::hashing_t::to_sid("game::my_panel")`.
- Register in `game_editor_t::init()` (called from `game::load()` under `#ifdef SFG_EDITOR`) with `sfg::editor_panel_registry_t::get().register_descriptor(...)`, providing both `create_fn` and `destroy_fn` so allocation/deallocation stays inside the plugin DLL.
- Unregister in `game_editor_t::uninit()` (called from `game::unload()` under `#ifdef SFG_EDITOR`) so editor hot-reload snapshots, closes, and restores open panels cleanly.

### Custom Shaders (`cook_custom_shader`)

- In a shader asset's cook config, set `type` to `shader_type_e::custom_shader` and set `custom_type_name` (e.g., `"my_custom_pass"`).
- Handle `request.type_name` inside `game::cook_custom_shader(request, result)` in `Source/game_plugin.cpp` (either delegating to `sfg::shader_cook_variants_t::cook_*` or compiling custom HLSL stages via `sfg::gfx_backend_t::compile_shader_vertex_pixel` / `compile_shader_compute` and populating `result.compiles` + `result.psos`).
- Return `result.is_valid()` when handled, or `false` to fall back to the engine's custom fallback shader.

---

## 5. Common Engine Primitives & Conventions

- **Integer & float aliases** (`<sfg/core/common/size_definitions.hpp>`): `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `f32`, `sfg::sid_t`.
- **Compile-time string hashes** (`<sfg/core/common/hashing.hpp>`): `sfg::hashing_t::to_sid("literal")` (works in any namespace) or `"literal"_hs` (when `using namespace sfg;`).
- **Containers**: `sfg::vector_t<T>`, `sfg::frame_vector_t<T>` (per-frame linear scratch allocator — valid only for the current frame/tick!), `sfg::inplace_vector_t<T, N>`, `sfg::fixed_vector_t<T, N>`, `sfg::hash_map_t<K, V>`, `sfg::string_t`.
- **Math** (`<sfg/core/math/*.hpp>`): `vec2f_t`, `vec3f_t`, `vec4f_t`, `vec2u16_t`, `quat_t`, `mat3x3_t`, `mat4x3_t`, `mat4x4_t`, `aabb_t`, `color_t`, `math::*`, `easing::*`, `random::*`.
- **Asserts & Logging**: `SFG_ASSERT(expr)`, `SFG_GAME_INFO(...)`, `SFG_GAME_WARN(...)`, `SFG_GAME_ERR(...)`.
