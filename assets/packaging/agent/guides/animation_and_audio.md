# Stakeforge Animation & Audio Systems Guide

---

## 1. Animation System

Managed per-world by `world.get_animation_processor()` (`sfg::animation_processor_t` in `<sfg/core/runtime/animation/animation_processor.hpp>`). Ticks inside `world_t::tick_animation_logic(scaled_dt)` (after physics, before camera refresh & `tick_post`).

### Core Components (`<sfg/core/runtime/world/engine_components.hpp>`)
- Put `component_skeleton_t` on the character and set its `skeleton` resource. Put the player or library, bone overrides and ragdoll on this same entity. It can animate without a mesh.
- `component_skinned_mesh_renderer_t` stores `mesh`, `materials` and `cast_shadows`. Each renderer uses the nearest skeleton on itself or an ancestor. Body and armor children share one pose and palette. A nested skeleton starts an independent rig.
- **`component_animation_player_t`**: Simple single-clip playback (`animation`, `mask`, `scrub_ratio`, `speed_multiplier`, `is_looping`, `is_scrub`, `in_place`).
- **`component_animation_library_t`**: Layered state machine + blend spaces (`animation_library`, distance throttling, frustum culling, `in_place`).
  - Hard limits (`common_animation.hpp`): max **6 layers** (`MAX_ANIMATION_LIBRARY_LAYERS`), max **8 clips per state** (`MAX_ANIMATION_LIBRARY_STATE_CLIPS`), max **8 notify events per clip** (`MAX_CLIP_EVENTS`).

### Controlling an Animation Library at Runtime

Obtain `animator_library_handle_t` from the entity's `component_system_animation_library_t` (note: allocated lazily on the first `tick_animation_logic()`, not inside `begin_play()`):

```cpp
const auto* sys = world.get_component_table<sfg::component_system_animation_library_t>()
                      .find_as_const<sfg::component_system_animation_library_t>(entity);
if (sys != nullptr && !sys->lib_alloc.is_null())
{
    const sfg::animator_library_handle_t lib_hdl{sys->lib_alloc.index, sys->lib_alloc.generation};
    sfg::animation_processor_t& anim = world.get_animation_processor();

    const sfg::animator_state_handle_t run_state = anim.find_state_handle(lib_hdl, "run"_hs, 0);
    if (!run_state.is_null())
    {
        anim.switch_layer_state(lib_hdl, 0, run_state, 0.2f); // 0.0f = instant switch
        anim.set_state_blend_value(run_state, {speed, strafe});
    }

    // Upper-body / overlay layers (layer_index must be 1 .. layer_count - 1; layer 0 is always 1.0)
    anim.set_layer_weight(lib_hdl, 1, aim_weight);
}
```

### Notify Events
- Authored on `animation_def_t::events` (`name`, `time` in seconds; quantized to ms ticks at cook time).
- Delivered while playing to `game_plugin_callbacks_t::animation_event(world_t&, entity_id_t, sid_t event_name_hash)`.
- Events still fire even when pose sampling is distance-throttled or frustum-culled.

### Bone Sockets (Slots) & `in_place` Motion
- Define sockets on `skeleton_def_t::slots` (`slot_name`, `slot_joint_index`, `local_position`, `local_rotation`).
- Attach/detach any entity at runtime:
  - `world.get_animation_processor().attach_entity_to_slot(animated_entity, "hand_r"_hs, weapon_entity)`
  - `world.get_animation_processor().detach_entity_from_slot(weapon_entity)`
- Pass the skeleton owner as `animated_entity`. During `tick_post_animation`, query `get_bone_transform_model` or `get_bone_transform_abs` with `bone_pose_source_e::animated` for pre-override transforms. The processor updates attachments from the final pose after that callback.
- **Root Motion**: Stakeforge does **not** automatically extract root-motion deltas to move the entity transform. Setting `in_place = true` on `component_animation_library_t` / `component_animation_player_t` cancels XZ translation of `skeleton_def_t::motion_joint_index` relative to its bind pose so movement stays driven by your physics / character mover.

### Animation Gotchas
1. Library culling and distance throttling use the last resolved camera view. Without a view, only the fixed sampling interval can skip samples.
2. **Skeleton mask polarity**: `skeleton_mask_t` bits **exclude** joints (a zeroed mask animates every joint).
3. **1D blend space coordinate range**: `process_state()` initializes brackets at `[-10.0f, +10.0f]`; keep 1D `blend_position.x` values strictly inside `(-10.0f, 10.0f)`.
4. **Library overrides Player**: If an entity has both `component_animation_library_t` and `component_animation_player_t`, the library takes precedence and the player is ignored/torn down.
5. While a ragdoll is active, `finalize_poses()` builds the shared palette from the physics joint transforms.
6. **Hot-reload invalidates handles**: Reloading an `animation_library`, `animation`, or `skeleton` asset deallocates `component_system_animation_library_t`; never cache `animator_library_handle_t` or `animator_state_handle_t` across reloads without re-fetching from the system component.

---

## 2. Audio System

Backed by miniaudio (`audio_engine_t::get()`, 48 kHz 16-bit PCM) with per-world management via `world.get_audio_controller()` (`sfg::world_audio_controller_t` in `<sfg/core/runtime/world/world_audio_controller.hpp>`).

### Components & Playback APIs
- **`component_audio_source_t`**: `audio`, `volume`, `pitch`, `min_distance` (1m), `max_distance` (100m), `rolloff`, `doppler_factor`, `attenuation` (`none`, `inverse`, `linear`, `exponential`), `bus` (`sfx`, `music`, `voice`, `ui`), `play_on_start` (default `true`), `looping`, `spatialized` (default `true`).
- **`component_audio_listener_t`**: `i8 priority = 0` (highest-priority enabled listener drives listener 0).
- **World playback**: `world.get_audio_controller().play(entity)`, `pause(entity)`, `stop(entity)`, `pause_all()`, `resume_all()` (also accessible via `world.pause_audio()` / `world.resume_audio()`).
- **Bus mixing**: `sfg::audio_engine_t::get().set_bus_volume(sfg::audio_bus_e::sfx, 0.8f)` / `get_bus_volume(bus)` (linear gain across `sfx`, `music`, `voice`, `ui`).

### Resident vs. Streamed (`cook_options.storage`)
- **`resident`**: Decoded to raw PCM s16 at cook time and played zero-copy from memory. Use for short, frequent SFX.
- **`streamed`**: Kept as `.mp3` and streamed asynchronously via miniaudio VFS. Use for music and long dialogue (default pool limit: `streamed_voice_max_count = 16`, `voice_max_count = 256`).

### `time_scale` & Pause Behavior
- `world.set_time_scale(scale)` scales pitch on **every** entity `component_audio_source_t` (`source.pitch * time_scale`), including `music` and `ui` buses.
- Setting `time_scale == 0.0f` pauses all playing world voices independently of `pause_all()`, and resumes them when `time_scale > 0.0f` and explicit pause is cleared.

### Audio Gotchas
1. **No automatic camera fallback for the listener**: If a world has no enabled `component_audio_listener_t`, listener 0 resets to `(0, 0, 0)` facing `-Z` (it does NOT follow the main camera automatically). Attach `component_audio_listener_t` to your camera or player entity!
2. **Play-mode assertions**: `world_audio_controller_t::play`, `pause`, `stop`, `pause_all`, and `resume_all` all `SFG_ASSERT(_is_playing)` — only call them during play mode (`begin_play` .. `end_play`).
3. **`stop(entity)` rewinds, does not destroy**: `stop()` rewinds the voice to frame 0 and keeps `component_system_audio_source_t` alive. Calling `pause(e)` or `stop(e)` on a freshly spawned/disabled entity before its voice has synced logs an error and no-ops.
4. **Changing `audio` or `bus` at runtime**: Recreates the underlying voice on the next tick, auto-starting only if playback was previously requested.
5. **Doppler at low `time_scale`**: Source/listener velocity is computed as `(abs_pos - prev_abs_pos) / scaled_dt`, which inflates Doppler shift during slow-motion (`time_scale < 1`). Set `doppler_factor = 0.0f` on sources if you use slow-motion heavily.
6. **Direct `audio_engine_t` calls**: Always guard direct voice handle calls with `audio_engine_t::get().is_voice_valid(handle)` (every other voice API asserts validity, and unloading an audio asset destroys all voices referencing it).
