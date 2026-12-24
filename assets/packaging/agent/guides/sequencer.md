# Stakeforge Sequencer & Cinematics Guide

The **World Sequencer** authors and plays cutscenes, camera moves, animated lights/properties, skeletal animation clips, duration-driven audio clips, particle triggers, and custom gameplay events inside any Stakeforge world.

Headers:
- `<sfg/core/runtime/resources/sequence_def.hpp>` — Authored asset structs (`sequence_def_t`, `sequence_slot_t`, `sequence_track_def_t`, `sequence_key_t`, `sequence_camera_cut_t`, `sequence_event_t`, easing/track/event enums).
- `<sfg/core/runtime/world/world_sequence_controller.hpp>` — Runtime playback controller (`world.get_sequence_controller()`).
- `<sfg/core/runtime/world/engine_components.hpp>` — `component_sequence_player_t` and `sequence_slot_binding_t`.

---

## 1. Architecture: Reusable Asset + Per-World Bindings

Sequences split **reusable choreography** from **scene entity references**:

1. **Sequence Asset (`.sfg_asset`, `type: "sequence"`, schema `"sfg.schema.sequence"`)**
   - Stores `duration` (seconds), `fps`, `slots` (named actor slots with `sid_t slot_id = hashing_t::to_sid(name)`), `tracks`, `camera_cuts`, and `events`.
   - Cooked into a flat contiguous binary `sequence_runtime_t`.
2. **Player Component (`component_sequence_player_t`)**
   - Placed on any entity in a world (or prefab).
   - Holds `sequence` (asset GUID), `bindings` (up to **64** `slot_id -> target_entity_guid` pairs), `speed` (`>= 0.0f`), `play_on_start`, `loop`, and `restore_on_stop`.
   - Slots with `bind_to_self = true` implicitly resolve to the player entity itself (ideal for self-contained animated prefabs).

---

## 2. Track Kinds, Camera Cuts & Custom Events

### All 9 Track Kinds (`sequence_track_kind_e`)

| Kind | Value Representation | Notes |
| --- | --- | --- |
| `transform_pos` | `vec3f` (`float_value.xyz`) | Local entity position. Set `use_spline = true` on the track for centripetal Catmull-Rom smooth camera/actor paths (respects per-key easing and step segments). |
| `transform_rot` | `quat` (`float_value.xyzw`) | Local entity rotation (shortest-path slerp). MCP accepts `euler_deg: [pitch, yaw, roll]` (degrees, Z-Y-X) or `[x, y, z, w]`. |
| `transform_scale` | `vec3f` (`float_value.xyz`) | Local entity scale. |
| `look_at` | `raw_value = target_slot_index`, `float_value = (off_x, off_y, off_z, weight)` | Overrides actor orientation in world space to aim `-Z` at another slot's world position + offset, blended by `weight` (`0..1`). Evaluated **after** transform tracks update world transforms. Use `SEQUENCE_CAMERA_CUT_NONE_SLOT` (`65535`) to release. |
| `animation_clip` | `raw_value = animation_guid`, `float_value = (duration, speed, blend_in, blend_out)`, `param_ms = start_trim_ms`, `flags = LOOP \| IN_PLACE` | Drives a skinned entity's pose directly via `animation_processor_t::apply_sequence_pose()`. Supports cross-fading overlapping clips, speed scaling, start trim, looping (`SEQUENCE_ANIM_CLIP_FLAG_LOOP`), and in-place root pinning (`SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE`). `duration <= 0` uses natural clip length. |
| `reflected_property` | `component_type_id`, `field_path[4]`, `field_path_depth`, `value_type`, `resource_sub_type_id` | Animates any reflected engine or game-plugin component field (up to 4 nested structs deep): `f32`, `vec2f`, `vec3f`, `vec4f`, `color`, `quat`, `boolean`, `i8..i64`, `u8..u64`, and `resource_handle`. |
| `entity_enabled` | `raw_value = 0 \| 1` (step) | Enables or disables the target entity (and its hierarchy) during playback. |
| `audio_trigger` | `raw_value = audio_guid` (optional override), `float_value = (duration, volume, pitch, 0)` | Duration-driven clip span on an entity with `component_audio_source_t`. If `duration > natural_length`, loops seamlessly until clip end; if `duration <= natural_length`, plays one-shot and cuts off cleanly on clip exit. `duration <= 0` uses natural audio length. |
| `particle_trigger` | `flags = sequence_trigger_action_e::{stop, play, burst}`, `raw_value = burst_count \| immediate_bool` | Fires discrete `play`, `stop` (`raw_value != 0` clears live particles), or `burst` (overrides `burst_count` if `raw_value > 0` and restarts emitter) on `component_particle_emitter_t`. |

### Per-Keyframe Easing Presets (`sequence_ease_e`)
Applied to the outgoing segment from a keyframe to the next keyframe:
`linear`, `step`, `ease_in_quad`, `ease_out_quad`, `ease_in_out_quad`, `ease_in_cubic`, `ease_out_cubic`, `ease_in_out_cubic`, `ease_in_sine`, `ease_out_sine`, `ease_in_out_sine`, `ease_in_expo`, `ease_out_expo`, `ease_in_out_expo`, `ease_in_back`, `ease_out_back`, `ease_in_out_back`, `ease_out_bounce`.

- `step` keyframes on transform tracks automatically call `world.mark_entity_teleported(entity)` to avoid motion-vector streaking.
- `boolean` and `resource_handle` tracks always step.

### Sequence-Level Camera Cuts (`sequence_camera_cut_t`)
- Switches the active main world camera override to `slot_index` at `time`, or releases back to the gameplay camera when `slot_index == SEQUENCE_CAMERA_CUT_NONE_SLOT` (`65535`).
- Set `blend_duration > 0` (seconds) and `blend_ease` (default `ease_in_out_cubic`) for smooth position/rotation/FOV camera transitions between the previous camera (or active gameplay camera) and the destination camera.
- Instant cuts (`blend_duration == 0`) call `world.mark_entity_teleported()` so TAA/motion blur stay crisp.

### Sequence-Level Custom Events (`sequence_event_t`)
- Carries `name`, `event_id = hashing_t::to_sid(name)`, `time`, and a typed payload (`param_type`: `none`, `boolean`, `f32`, `u32`, `string` with `param_bool` / `param_f32` / `param_u32` / `param_string[128]`).
- Dispatched in `(prev_time, curr_time]` during playback to `game_plugin_callbacks_t::sequence_event`.

---

## 3. Runtime C++ Control & Lifecycle Callbacks

Access the controller via `world.get_sequence_controller()`:

```cpp
sfg::world_sequence_controller_t& seq = world.get_sequence_controller();

// Bind a dynamically spawned actor before playing
seq.rebind_slot(player_entity, "Hero"_hs, hero_entity);

// Start / pause / stop / skip / scrub
seq.play(player_entity, true);                       // restart = true
seq.set_speed(player_entity, 1.0f);                  // >= 0.0f
seq.seek(player_entity, 2.5f, true);                 // evaluate state tracks without firing events
seq.skip_to_end(player_entity, false);               // snap to final pose, clear camera, fire sequence_finished
seq.stop(player_entity);                             // stop playback (restores snapshot if restore_on_stop = true)

const bool playing = seq.is_playing(player_entity);
const f32  t       = seq.get_time(player_entity);
```

### Game Plugin Callbacks (`game_plugin_callbacks_t`)

Implement all three in your game world (`game_world_t`):

```cpp
void game_world_t::on_sequence_started(sfg::world_t& world, sfg::entity_id_t player_entity)
{
    // Disable player input / hide HUD when a cutscene starts
}

void game_world_t::on_sequence_finished(sfg::world_t& world, sfg::entity_id_t player_entity)
{
    // Restore player control / trigger next beat when a non-looping cutscene finishes or is skipped
}

void game_world_t::on_sequence_event(sfg::world_t& world, sfg::entity_id_t player_entity, const sfg::sequence_event_t& event)
{
    if (event.event_id == "ShowSubtitle"_hs && event.param_type == sfg::sequence_event_param_type_e::string)
        show_subtitle(event.param_string);
    else if (event.event_id == "CameraShake"_hs && event.param_type == sfg::sequence_event_param_type_e::f32)
        trigger_shake(event.param_f32);
}
```

### Runtime Gotchas
1. **Tick order**: `world_sequence_controller_t::tick()` runs inside `world.tick_animation_logic(scaled_dt)` (after physics, before skeletal animation and camera refresh). `play_on_start` sequences begin right after `game_plugin_runtime_t::begin_play()` so `sequence_started` always arrives in an initialized plugin.
2. **Resume does not re-fire `sequence_started`**: Only initial start or `play(entity, true)` fires `sequence_started`.
3. **No reverse playback**: `speed` is clamped to `>= 0.0f`.
4. **`seek()` / `evaluate_at_time()` do not fire triggers/events**: Only `tick()` (and `skip_to_end(..., true)` for events) dispatches events/particle triggers.
5. **Audio component requirement**: `audio_trigger` tracks require a `component_audio_source_t` on the bound entity and update its `audio`/`volume`/`pitch`/`looping` fields in place when playing.
6. **Skeletal clip cleanup**: Stopping or finishing a sequence automatically clears any `animation_clip` pose override via `animation_processor_t::clear_sequence_pose()`.

---

## 4. Authoring & Verifying Cutscenes via Stakeforge MCP

Use the 6 undo-safe Sequencer MCP tools to build, bind, scrub, and visually verify cutscenes end-to-end:

| Tool | Purpose |
| --- | --- |
| `sequencer_get` | Inspect panel state, all `component_sequence_player_t` entities & slot bindings in the world, human-readable `resolved_tracks`, and `sequence_def`. |
| `sequencer_control` | Open/close panel, select active player/sequence, scrub `cursor_time`, toggle `preview_camera` (viewport camera lock), `playing`, `loop`, `snap`, `auto_key`, `inspector_visible`, or `restore_base_state`. |
| `sequencer_bind_slot` | Upsert, rename, or remove actor slots (auto-hashing `slot_id`) and sync `component_sequence_player_t::bindings` on the player entity. |
| `sequencer_track` | Create/update/remove tracks and keys across all 9 track kinds — resolves `reflected_property` by `component` + `field_path` names (e.g. `component: "component_light_t"`, `field_path: "intensity"`) and supports `euler_deg` rotations, spline paths, animation/audio clips, look-at, and particle triggers. |
| `sequencer_markers` | Upsert/replace/remove/clear `camera_cuts` (with `blend_duration`, `blend_ease`, `release`) and `events` (with typed payload and auto-hashed `event_id`). |
| `sequencer_edit` | Full/partial raw `sequence_def_t` JSON edit (e.g. `duration`, `fps`) with automatic `slot_id`/`event_id` hashing and timestamp sorting. |

### Recommended MCP Authoring Loop

1. **Create asset & player entity**:
   - `asset_create` (`type: "sequence"`, `name: "IntroCutscene"`).
   - `entity_create` (`name: "IntroDirector"`) + `component_add` (`component: "component_sequence_player_t"`, `fields: { sequence: <guid>, play_on_start: true, loop: false }`).
   - `sequencer_edit` (`guid: <guid>`, `sequence_def: { duration: 8.0, fps: 30.0 }`, `open_panel: true`).
2. **Bind actors**:
   - `sequencer_bind_slot` (`slot_name: "CamA"`, `target_entity_name: "CutsceneCamA"`).
   - `sequencer_bind_slot` (`slot_name: "Hero"`, `target_entity_name: "Player"`).
   - `sequencer_bind_slot` (`slot_name: "KeyLight"`, `target_entity_name: "SpotLight_01"`).
3. **Author tracks & markers**:
   - Smooth spline camera push-in (`sequencer_track`, `slot_name: "CamA"`, `kind: "transform_pos"`, `use_spline: true`, `keys: [{ time: 0, value: [0, 2, 8], ease: "ease_in_out_cubic" }, { time: 4, value: [2, 1.8, 3] }]`).
   - Aim camera at hero (`sequencer_track`, `slot_name: "CamA"`, `kind: "look_at"`, `keys: [{ time: 0, target_slot_name: "Hero", offset: [0, 1.5, 0], weight: 1.0 }]`).
   - Animate light intensity (`sequencer_track`, `slot_name: "KeyLight"`, `kind: "reflected_property"`, `component: "component_light_t"`, `field_path: "intensity"`, `keys: [{ time: 0, value: 0.0, ease: "ease_out_quad" }, { time: 2.0, value: 8.0 }]`).
   - Camera cuts & custom events (`sequencer_markers`, `target: "camera_cuts"`, `items: [{ time: 0, slot_name: "CamA" }, { time: 6.5, release: true, blend_duration: 1.0, blend_ease: "ease_in_out_cubic" }]`).
4. **Visually verify keyframes**:
   - `sequencer_control` (`open_panel: true`, `sequence_guid: <guid>`, `preview_camera: true`, `cursor_time: 2.0`) -> `viewport_capture`.
   - Scrub `cursor_time` to key beats (`0.0`, `2.0`, `4.0`, `6.5`) and inspect captures, then call `world_save`.
