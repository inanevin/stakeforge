# Stakeforge Gameplay Systems Guide (UI Canvas, Sequencer, Particles, Input & Level Loading)

---

## 1. UI Canvas Runtime (`world_canvas_controller_t`)

Headers: `<sfg/core/runtime/world/world_canvas_controller.hpp>`, `<sfg/core/runtime/world/world_canvas_types.hpp>`, `<sfg/core/runtime/ui/ui_context.hpp>`.

- Attach **`component_canvas_t`** to an entity and assign a `widget` asset (`widget_def_t`).
- Configure `canvas_size` (default `1000x600`), `ui_scale`, `sort_order`, `max_widgets` (default `256`), `render_stage` (`before_post_process` or `after_post_process`), `is_3d` (world-space canvas with `pixels_per_unit`), and `input_enabled`.
- **Runtime mutation**:
  ```cpp
  if (sfg::ui::ui_context_t* ui = world.get_canvas_controller().get_ui_context(canvas_entity))
  {
      const sfg::ui::widget_id_t hp_text = ui->find_widget_by_name("hp_label");
      if (hp_text != sfg::NULL_WIDGET)
          ui->set_widget_text(hp_text, "100 / 100");
  }
  ```
- **UI events**: Delivered during `world.tick_post()` to `game_plugin_callbacks_t::canvas_event(world_t&, const canvas_event_t&)` (`press`, `release`, `click`, `double_click`, `hover_enter`, `hover_exit`, `hover_move`, `drag_begin/drag/drag_end`, `focus_gain/lose`, `key`, `wheel`).
- **Gotchas**:
  - Canvas ticks with **unscaled `dt`** (UI remains responsive even when `time_scale == 0`).
  - Only widget nodes with `(layout.flags & (ui::wf_input | ui::wf_focusable)) != 0` auto-bind event listeners.
  - Changing `max_widgets`, `is_3d`, or any `*_pool_budget_mb` field destroys and recreates `ui_context_t` (wiping runtime widget changes). `max_widgets` includes the root widget (`max_user_widgets = max_widgets - 1`).
  - **Input priority**: 2D canvases always intercept input before 3D canvases, and consumed input events are **not** forwarded to gameplay input callbacks. 3D canvases raycast against physics (`static | kinematic | dynamic`, ignoring the canvas entity) for occlusion.

---

## 2. Sequencer Runtime (`world_sequence_controller_t`)

See **`guides/sequencer.md`** for the complete Sequencer guide (all 9 track kinds, camera cuts/blends, typed events, and MCP authoring/preview workflow).

Headers: `<sfg/core/runtime/world/world_sequence_controller.hpp>`, `<sfg/core/runtime/resources/sequence_def.hpp>`.

- Attach **`component_sequence_player_t`** (`sequence` asset, up to 64 `bindings` mapping `sid_t slot_id -> entity_guid_t`, `speed`, `play_on_start`, `loop`, `restore_on_stop`).
- **Runtime APIs** on `world.get_sequence_controller()`:
  - `play(entity, restart = false)`, `pause(entity)`, `stop(entity)`, `skip_to_end(entity, fire_remaining_events = false)`, `seek(entity, time, evaluate = true)`, `set_speed(entity, speed)`, `rebind_slot(entity, slot_id, target_entity)`, `evaluate_at_time(entity, time)`, `is_playing(entity)`, `get_time(entity)`, `get_camera_override()`.
- **Track kinds**: `transform_pos`, `transform_rot`, `transform_scale`, `look_at`, `animation_clip`, `reflected_property` (up to 4 nested reflected fields), `entity_enabled`, `audio_trigger` (duration-driven clip bars), `particle_trigger` (`play`/`stop`/`burst`), plus `camera_cuts` and `events`.
- **Callbacks**:
  - `game_plugin_callbacks_t::sequence_started(world_t&, entity_id_t player_entity)` when playback starts or restarts.
  - `game_plugin_callbacks_t::sequence_finished(world_t&, entity_id_t player_entity)` when a non-looping sequence completes naturally or via `skip_to_end()`.
  - `game_plugin_callbacks_t::sequence_event(world_t&, entity_id_t player_entity, const sequence_event_t& event)` for custom events in `(prev_time, curr_time]`.
- **Gotchas**:
  - Ticks inside `world.tick_animation_logic(scaled_dt)` (after physics, before camera refresh).
  - **No reverse playback**: `speed` is clamped to `>= 0.0f`.
  - **`seek()` / `evaluate_at_time()` do NOT fire triggers or events** (they only evaluate state tracks and camera cuts).
  - `audio_trigger` keys mutate the target entity's `component_audio_source_t` (`audio`, `volume`, `pitch`) in-place when overrides are set.
  - Step keyframes automatically call `world.mark_entity_teleported(entity)` so camera cuts / teleports do not streak.

---

## 3. Particles (`world_particle_simulation_t`)

Headers: `<sfg/core/runtime/world/world_particle_simulation.hpp>`, `<sfg/core/runtime/world/engine_components.hpp>`.

- Attach **`component_particle_emitter_t`** (`shape`: `point/box/sphere/cone`; `simulation_space`: `local/world`; `alignment`: `camera/velocity/vertical/horizontal`; `loop_mode`: `once/loop/loop_count`; lifetime curve assets; `max_particles`, `burst_count`, `play_on_create`, `prewarm`).
- Fixed-step CPU simulation (`1/60s`, max 4 steps/tick), ticked in `world.tick_post(scaled_dt)`.
- Set `velocity_mode` to `xyz` (0) for independent axis ranges or `directional` (1) for a uniform solid-angle cone around local `velocity_direction`. Use `velocity_cone_angle_degrees` for the half angle and `speed_min` and `speed_max` for meters per second. The spawn shape controls positions independently.
- Use `seed_mode` of `fixed` (0) to share an authored `random_seed` across instances. Use `random_per_instance` (1) for a seed derived from the entity GUID and a random world seed. Restart and seek preserve that sequence.
- On `world.get_particle_simulation()`, use `play(entity)`, `stop(entity, clear_particles)`, `restart(entity)`, `set_paused(entity, paused)`, `seek(entity, time_seconds)` and `find_bounds(entity)`. Seek replays from a restart at the current transform, rounds to the nearest fixed step and pauses. Resume with `set_paused(entity, false)` to preserve the state of a burst that has finished emitting.
- **Gotchas**:
  - **`play()` and `stop()` assert** that `component_system_particle_emitter_t` already exists — calling them on a freshly spawned or disabled entity before `sync_emitters()` runs will crash! Use **`restart(entity)`** if the emitter may not have ticked yet (it auto-allocates if missing).
  - Changing `max_particles` reallocates the particle buffer and resets all live particles.
  - `prewarm` only runs when `loop_mode != particle_loop_mode_e::once && play_on_create`.

---

## 4. Input & Screen Projection (`world_screen_t`)

Headers: `<sfg/core/input/input_common.hpp>`, `<sfg/core/runtime/world/world_screen.hpp>`, `<sfg/core/runtime/plugin/game_plugin_api.hpp>`.

- **Event-driven input callbacks** (`game_plugin_callbacks_t`): `key_event`, `mouse_button_event`, `mouse_move_event`, `mouse_wheel_event`, `focus_event`.
  - `input_action_e`: `pressed`, `released`, `repeated`.
  - `input_code_e`: always compare enum constants (`key_w`, `key_space`, `mouse_left`, `gamepad_a`, etc.), never raw integers (underlying codes are platform-specific).
- **Screen / Ray projection & Cursor** (`world.get_screen()`):
  - `world_to_screen`, `screen_to_world`, `screen_to_render_position`, `relative_position_to_world_ray` (**Reversed-Z NDC**: near = `1.0f`, far = `0.0f`; top-left screen origin).
  - `set_cursor_confinement(window_cursor_confinement_e::{none, window, pointer, position, center})`, `set_cursor_visible(bool)`, `reset_cursor()`.
- **Gotchas**:
  - **No polling state on `world_t`**: track held keys/buttons in your own game state struct from the callbacks.
  - **UI canvases consume input first**: events handled by an active canvas never reach your plugin input callbacks.
  - **Synthesized key releases**: `world_t` synthesizes `input_action_e::released` for held keys on focus loss, `end_play()`, or when a UI canvas takes keyboard focus — but its internal `_key_states[256]` array only tracks codes `< 256` (Windows XInput gamepad codes `>= 256` are not auto-released).
  - **`mouse_button_event` supports buttons `0..4`** (`mouse_0..mouse_4`); higher button indices assert.

---

## 5. Level / World Loading (`world_t::load_level`)

- Call `world.load_level(TO_SID("level_02"))` (from `<sfg/core/common/hashing.hpp>`).
- **Gotchas**:
  1. **Argument is the world asset's filename stem hash (`TO_SID("level_02")`), NOT its 64-bit resource GUID!**
  2. **Strictly deferred**: executes between frames after the current tick completes (stops render thread -> `end_play()` -> clears resources & world state -> loads the cooked world stream -> `begin_play()` -> resumes render thread). The current world remains valid for the rest of the tick.
  3. **Last call wins**: calling `load_level()` twice in one tick overwrites the first request; `end_play()` clears pending requests.
  4. **Unique world filenames**: In Play-in-Editor, two world assets in different folders with the same filename cause a load error.
