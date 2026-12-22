# Stakeforge Editor Extensions, Custom Panels & Custom Assets Guide

Game plugins can extend the Stakeforge Editor with dockable panels, custom asset types, custom importers, and undoable commands.

> **Packaged Build Isolation Rule**: Place all editor-only `.hpp`/`.cpp` files under `Source/editor/` and guard any editor includes/calls in shared files with `#ifdef SFG_EDITOR`. The `Packaged` build configuration automatically excludes `Source/editor/`, omits `SFG_EDITOR`, and does not link `Stakeforge::editor`.

---

## 1. Writing & Registering Custom Editor Panels

### Subclass `sfg::editor_panel_t` (`<sfg/editor/ui/panels/editor_panel.hpp>`)

- **`init(ui::ui_context_t& ui, ui::widget_id_t parent)`**: Call `sfg::editor_panel_t::init(ui, parent)` first (allocates `_root` attached to `parent` with `parent_relative {1, 1}` size and `wf_visible`). Build child widgets under `_root`.
- **`uninit()`**: Guard teardown with `if (is_inited())`, call `.uninit()` on owned composite widgets, clear listeners/commands, reset `widget_id_t` members to `NULL_WIDGET`, and call `sfg::editor_panel_t::uninit()` last.
- **`serialize(nlohmann::json& j) const` / `deserialize(const nlohmann::json& j)`**: Persists panel state across editor restarts **and** C++ plugin hot-reloads! On restore, `deserialize()` runs *before* `init()` — store restored values in member fields and apply them inside `init()`.
- **Title/Tab helpers**: `set_title(...)`, `set_icon(...)`, `refresh_title(detail, detail_prefix, dirty)`.

### Register in `game::load()` / Unregister in `game::unload()`

```cpp
// In Source/editor/game_editor.cpp (init)
sfg::editor_panel_descriptor_t desc = {};
desc.type_id        = my_panel_t::PANEL_TYPE_ID; // stable sid_t across hot-reloads!
desc.menu_placement = sfg::editor_panel_menu_placement_e::dropdown; // none | raw | dropdown
desc.menu_order     = 100;
desc.create_fn      = [](void*) -> sfg::editor_panel_t* { return new my_panel_t(); };
desc.destroy_fn     = [](sfg::editor_panel_t* p, void*) { delete p; }; // always provide!
std::snprintf(desc.display_name,  sizeof(desc.display_name),  "My Tool");
std::snprintf(desc.menu_category, sizeof(desc.menu_category), "Game"); // required when dropdown
sfg::editor_panel_registry_t::get().register_descriptor(desc);

// In Source/editor/game_editor.cpp (uninit / unload)
sfg::editor_panel_registry_t::get().unregister_descriptor(my_panel_t::PANEL_TYPE_ID);
```

- `unregister_descriptor()` automatically closes all live instances of that panel (calling `uninit()` and `destroy_fn`).
- Always provide `destroy_fn` so plugin-allocated panels are deleted by the plugin DLL.
- **Hot-reload preservation**: Keep `PANEL_TYPE_ID` constant across reloads — the editor automatically serializes open panels before unloading the old DLL and re-docks + deserializes them after `load()`.

### UI Layout, Theme & Draw-Order Batching Rule
- Read styling constants from `sfg::editor_theme_t::get()` (`<sfg/editor/ui/panels/editor_theme.hpp>`): linear colors (`color_panel`, `color_frame`, `color_text0..2`, `color_accent0..2`), fonts (`font_default`, `font_default_mono`, `font_title`, `font_icons`), spacing (`margin_horizontal`, `item_height`, `item_spacing`, `item_rounding`).
- Text rasterization: pass `sfg::editor_text_rasterization_t::get_rasterization_type()` (`<sfg/editor/ui/editor_text_rasterization.hpp>`).
- **Draw-Order Batching Rule**: Do **not** assign a child widget a higher draw order (`parent_draw_order + 1`) unless layering strictly requires it (overlays/clipped scroll content). Keeping children on their parent's draw order preserves GPU draw-call batching.

### Reusable Editor Widgets (`<sfg/editor/ui/widgets/...>`)

All follow `init(ui, parent, config)` / `uninit()` / `get_root()`:

| Widget / Helper | Header | Purpose |
| --- | --- | --- |
| `editor_widget_button_t`, `editor_icon_button_t` | `editor_widget_button.hpp`, `editor_widgets_icon_button.hpp` | Standard/accent buttons and toggleable icon buttons (`ICON_*` from `editor_widgets_icons.hpp`) |
| `editor_input_field_t`, `editor_checkbox_t`, `editor_slider_t`, `editor_dropdown_t` | `editor_widget_input_field.hpp`, `editor_widget_checkbox.hpp`, `editor_widget_slider.hpp`, `editor_widgets_dropdown.hpp` | Text/number/drag inputs, bools, sliders, single/bitmask dropdowns |
| `editor_vec2/3/4/quat_field_t`, `editor_color_field_t`, `editor_widget_curve_edit_t` | `editor_widgets_vec_fields.hpp`, `editor_widgets_color_field.hpp`, `editor_widget_curve_edit.hpp` | Math vectors, Euler/quat, HDR color picker, curve editor |
| `editor_widget_reflection_t` | `editor_widget_reflection.hpp` | Auto-generated inspector UI for any reflected `type_id` + `span_t<void*>` objects |
| `editor_widget_reference_t`, `editor_widget_thumbnail_t` | `editor_widget_reference.hpp`, `editor_widget_thumbnail.hpp` | Asset/entity picker with drag-drop & async thumbnails |
| `editor_widget_fold_t`, `editor_scrollbar_t`, `editor_split_border_t`, `editor_tab_area_t` | `editor_widget_fold.hpp`, `editor_widgets_scrollbar.hpp`, `editor_split_border.hpp`, `editor_tab_area.hpp` | Collapsible sections, scrollbars (`wf_scroll_y` + `scissor_rect`), splits, tabs |
| `editor_widget_world_view_t` | `editor_widget_world_view.hpp` | Interactive 3D viewport bound to main or preview `editor_world_handle_t` |
| `editor_misc_widgets_t`, `editor_dividers_t` | `editor_widgets_misc.hpp`, `editor_widgets_dividers.hpp` | Property rows, notice boxes, footers, alternating row backgrounds, dividers |
| `editor_modal_controller_t`, `editor_notification_controller_t`, `editor_tooltip_controller_t` | `editor/ui/editor_modal_controller.hpp`, `editor/editor_notification_controller.hpp`, `editor/ui/editor_tooltip_controller.hpp` | Modals, toast/progress notifications, tooltips |

---

## 2. Custom Asset Types & Custom Importers

Headers: `<sfg/editor/assets/editor_asset_manager.hpp>`, `editor_asset_descriptions.hpp`, `editor_asset_operations.hpp`, `editor_asset_importer.hpp`.

### Registering a Custom Asset Type
Call `editor_asset_manager_t::get().register_descriptor(editor_asset_descriptor_t)`:
- **Identity**: unique `asset_type` (`sid_t`), `display_name[64]`, `color`, `extension[64]` (`;`-separated without `.`), `file_source` (`false` = data lives in `embedded_source`; `true` = companion source file), `wire_version`, `raw_blob_version`.
- **Create menu**: populate `create_menu_items` (`{title, id}`) and `on_create_menu(descriptor, item_id, parent_folder_guid, name, user_data)`, calling `editor_asset_manager_t::get().get_operations().create_asset(editor_asset_create_desc_t{...})`.
- **Cooking (`cook_fn`)**: `bool (*)(const editor_asset_cook_context_t& ctx, resource_header_t& out_header, ostream_t& out_payload)`.
  - Runs on the **background importer worker thread** (never touch editor UI or main-thread controllers inside `cook_fn`!).
  - `editor_asset_cooker_t::cook_to_cache` automatically writes debug name + cache fingerprint and saves `<Cache>/<guid>.sfg_bin`.
- **Extra fingerprint (`fingerprint_extra_fn`)**: Optional `u64 (*)(source_full_path, cook_options, user_data)` for external dependency hashes (e.g., `#include`d files).
- **Thumbnails**:
  - `builtin`: supply `builtin_thumbnail_guid`.
  - `cpu_generated`: supply `thumbnail_fn(ctx, vector_t<u8>& out_rgba)` running on the worker thread; output **exact `256 × 144` RGBA8** (`256 * 144 * 4` bytes, `editor_asset_thumbnailer_t::THUMBNAIL_WIDTH x THUMBNAIL_HEIGHT`).

### Registering a Custom Importer
Call `editor_asset_manager_t::get().register_import_descriptor(editor_asset_import_descriptor_t)` with unique `id`, `;`-separated `extensions[64]` (no `.`), `display_name[64]`, and optional `options_type_id` (reflected struct shown in the import dialog) + `validate_options`:
- **Single-asset mode**: set `target_asset_type` and optional `build_embedded_source(staged_source_full_path, options_json, out_embedded_source, user_data)`.
- **Multi-asset / custom mode**: set `custom_import(const editor_asset_import_context_t& ctx)` and emit assets via `editor_asset_importer_t::stage_source_file`, `resolve_or_generate_asset_guid`, and `write_asset_and_emit`.

---

## 3. Undo/Redo Commands, World Controller & Selection

### Custom Undo/Redo (`<sfg/editor/editor_command_system.hpp>`)
Issue POD payloads (`std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>`) via `editor_command_system_t::get().issue_command<my_payload_t>(desc, payload)`:
- Provide `undo`, `redo` (runs immediately when `run_redo == true`), optional `cleanup` (free any variable-size buffers allocated from `system.get_aux_data()`), and a stable `user_data` tag.
- Use built-in undoable helpers (`<sfg/editor/commands/...>`) whenever modifying standard scene data: `editor_commands_entity_t`, `editor_commands_entity_info_t`, `editor_commands_component_t`, `editor_command_component_edit_t`.

### World, Selection & Inspector
- Check `editor_world_controller_t::is_initialized()`, then read `get_main_world_handle()` -> `get_editor_world(handle)`.
- You can spin up isolated preview worlds via `editor_world_controller_t::create_world(...)` / `destroy_world(handle)` and render them inside `editor_widget_world_view_t`.
- Read/modify selection via `editor_world->get_edit_context()`: `get_selected_entities()`, `issue_entity_selection(...)`, `add_selection_listener(...)` / `remove_selection_listener(...)`.
- Refresh open inspector via `editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR)` -> `refresh_display()` / `refresh_component_reflection(type_id)`.

---

## 4. Hot-Reload Cleanup Checklist (Critical!)

On plugin hot-reload, the old DLL is unloaded via `FreeLibrary`. **Any surviving function pointer, vtable, or callback pointing into the old DLL will crash the editor.** In `game_editor_t::uninit()` (invoked from `game::unload()`), symmetrically undo everything registered in `init()`:

1. **Flush importer worker first**: `editor_asset_manager_t::get().get_importer().flush()` (ensures no background `cook_fn`/`thumbnail_fn`/`custom_import` is still executing).
2. **Unregister custom assets & importers**: `unregister_import_descriptor(id)` and `unregister_descriptor(asset_type)`.
3. **Unregister panel descriptors**: `editor_panel_registry_t::get().unregister_descriptor(type_id)`.
4. **Purge plugin undo/redo commands**: `editor_command_system_t::get().clear_user_data(my_owner_tag)` — surviving commands on the undo stack hold raw `undo`/`redo`/`cleanup` pointers into the unloaded DLL!
5. **Remove all listeners**: command system listeners, asset action listeners (`remove_action_listener`), and selection listeners (`remove_selection_listener`).
6. **Destroy plugin preview worlds & dismiss modals/notifications** that hold plugin callbacks.
