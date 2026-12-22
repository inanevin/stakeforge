# Stakeforge World Rendering & Post-Process Guide

Stakeforge separates simulation (`world_t`, main thread) from GPU rendering (`world_renderer_t`, render thread) using a lock-free triple-buffered snapshot mailbox.

---

## 1. Frame Lifecycle & `stock_world_renderer_t` Pipeline

Every host drives a `world_renderer_t` in this exact sequence:

1. **Main thread (simulation tick)**:
   - `produce_snapshot(world, project_settings, timing)` -> fills the producer snapshot slot (`SNAPSHOT_SLOT_COUNT = 3`).
   - `publish_snapshot()` -> retains every `render_resource_handle_t` referenced by the snapshot and atomically swaps it into the mailbox.
2. **Render thread (per frame, indexed by `frame_index` in `0 .. BACK_BUFFER_COUNT - 1`, where `BACK_BUFFER_COUNT = 3`)**:
   - `collect_timings(frame_index)` (after host waits on the frame semaphore).
   - `acquire_snapshot()` -> swaps the latest published snapshot into the consumer slot and calls `tick_optional_contexts()` (lazy-creating or GPU-fence-retiring SMAA, SSAO, Bloom, GI, Auto-Exposure).
   - Host drains `render_resources_t::get().drain_requests(frame_index, cmd_resources)` and submits texture uploads.
   - `render_scene(alpha, frame_index, global_cbv_index, global_layout)`:
     - Uploads GPU scene/view/entity/bone/material/light buffers (`cmd_prepare` on `queue_gfx`).
     - Parallel-records (`std::execution::par` with `render_access_scope_t`) depth prepass + shadows, GBuffer + decals, clustered light culling (`queue_compute`), optional SSAO (`queue_compute`), and reflection probe capture/prefilter.
     - Runs optional Brixelizer GI, deferred lighting (`lighting_texture`), forward pass (skybox, transparent objects, view-models, `canvas.before_post_process`), and optional 5-mip compute bloom (`queue_compute`).
   - `render_post_process(frame_index, global_cbv_index, global_layout)`:
     - Optional auto-exposure histogram/reduce compute -> `post_combiner` fullscreen triangle (exposure, white balance, saturation, Reinhard/ACES2/LPM tonemap, optional 3D LUT) -> optional 3-pass SMAA into `world_texture`.
   - `render_finalize(frame_index, global_cbv_index, global_layout)`:
     - Draws `canvas.after_post_process` and debug draw overlays into `world_texture`, then transitions `world_texture` from `resource_state_render_target` -> `resource_state_ps_resource`.
   - Host blits/presents `get_world_texture_final(frame_index)`.

---

## 2. Extending `stock_world_renderer_t` (Composition Pattern)

`stock_world_renderer_t` (`<sfg/core/runtime/stock_world_renderer/stock_world_renderer.hpp>`) is `final` and has no internal callback registry. The intended extension mechanism is **composition**: subclass `sfg::world_renderer_t`, own a `stock_world_renderer_t _stock;` member, forward lifecycle/snapshot methods to `_stock`, and inject your own passes around or between its stages.

`stock_world_renderer_t` exposes everything you need for composition:
- `_stock.get_core_context()` (`stock_world_renderer_core_context_t&`) — all render targets, buffers, command lists, canvas renderers, and sub-contexts (`get_post_context()`, `get_ssao_context()`, `get_gi_context()`, `get_shadow_context()`, `get_reflection_context()`).
- `_stock.get_prepare()` (`stock_world_renderer_prepare_t&`) — culled batches and views.
- `_stock.get_shaders()` (`const stock_world_renderer_shaders_t&`) — all built-in pipeline handles.
- `_stock.get_render_snapshot()` (`const stock_world_renderer_snapshot_t&`) — active consumer snapshot (camera, post-process settings, lights, entities).
- `stock_world_renderer_passes_t::record_*` (`<sfg/core/runtime/stock_world_renderer/stock_world_renderer_passes.hpp>`) — every individual pass (`record_prepare`, `record_depth_prepass`, `record_gbuffer`, `record_lighting`, `record_forward`, `record_bloom`, `record_post_process`, `record_finalize`, etc.) as a public static function so you can rebuild `render_scene` with custom passes in the middle.

### Registering Your Custom Renderer in the Game Plugin

In `sfg_get_game_plugin_callbacks` (`<sfg/core/runtime/plugin/game_plugin_api.hpp>`):
- Set **both** `callbacks.create_world_renderer` and `callbacks.destroy_world_renderer` (staging rejects setting only one!).
- If `create_world_renderer` is set and returns `nullptr`, world initialization fails (it does not fall back to stock).

> **Important Host Caveat**: `create_world_renderer` / `destroy_world_renderer` is currently invoked by the standalone game runtime (`stakeforge_game`). The editor viewport (`stakeforge_editor`) instantiates `stock_world_renderer_t` directly, so custom `world_renderer_t` subclasses run in packaged/standalone builds rather than inside the editor viewport.

---

## 3. Injecting Custom Post-Process Passes

Know the exact view indices and resting states of `stock_world_renderer_core_context_t` targets before writing barriers:

| Target | Format | View Indices | Resting State Notes |
| --- | --- | --- | --- |
| `depth_texture` | `r32_sfloat` / `d32_sfloat` | `[0]=DSV`, `[1]=RO-DSV`, `[2]=SRV` | `depth_read \| non_ps_resource \| ps_resource` (Reversed-Z: `clear = 0.0f`) |
| `gbuffer_albedo` | `r8g8b8a8_srgb` | `[0]=RTV`, `[1]=SRV` | `ps_resource` |
| `gbuffer_normal` | `r10g10b10a2_unorm` | `[0]=RTV`, `[1]=SRV` | `non_ps_resource \| ps_resource` |
| `gbuffer_orm` | `r8g8b8a8_unorm` | `[0]=RTV`, `[1]=SRV` | `ps_resource` (`non_ps_resource` when GI active) |
| `gbuffer_emissive` | `r11g11b10_sfloat` | `[0]=RTV`, `[1]=SRV` | `ps_resource` |
| `lighting_texture` | `r16g16b16a16_sfloat` | **`[0]=SRV`, `[1]=RTV`** | After `render_scene`: **`non_ps_resource` if bloom active, else `ps_resource`**. After `render_post_process`: `ps_resource`. |
| `world_texture` | `r8g8b8a8_srgb` | **`[0]=SRV`, `[1]=RTV`** | **After `render_post_process`: `render_target`**. **After `render_finalize`: `ps_resource`**. |

*(Watch the reversed view order: G-buffer textures use `[0]=RTV, [1]=SRV`, while `lighting_texture` and `world_texture` use `[0]=SRV, [1]=RTV`!)*

### Three Clean Injection Points

1. **Pre-tonemap HDR pass** (before exposure/tonemap, sampling HDR `lighting_texture` + `depth_texture` + G-buffer):
   - Inject inside your `render_post_process(...)` **before** calling `_stock.render_post_process(...)`.
   - Check whether bloom ran (which leaves `lighting_texture` in `resource_state_non_ps_resource` vs `resource_state_ps_resource`), transition into your pass, write your modified HDR result back to `lighting_texture`, and leave it in its expected input state before calling `_stock.render_post_process(...)`.
   - *(If your HDR pass must also feed into bloom, invoke `stock_world_renderer_passes_t` steps directly instead of `_stock.render_scene(...)`.)*
2. **Post-tonemap / Post-SMAA LDR pass** (before post-process UI & debug overlays):
   - Call `_stock.render_post_process(...)`. At this moment `world_texture` is in `resource_state_render_target`.
   - Transition `world_texture` (`render_target -> ps_resource`), draw a fullscreen triangle (`vertex_count_per_instance = 3, instance_count = 1`) into a per-frame scratch `r8g8b8a8_srgb` target, then copy/blit back into `world_texture` and leave `world_texture` in **`resource_state_render_target`** for `_stock.render_finalize(...)`.
3. **Post-finalize pass** (after UI & debug overlays):
   - Call `_stock.render_finalize(...)`. `world_texture` is now in `resource_state_ps_resource`.
   - Sample `world_texture` into your own per-frame final target (leaving your target in `resource_state_ps_resource`) and return its SRV `gpu_index_t` from your overridden `get_world_texture_final(frame_index)`.

### Minimal Fullscreen Graphics Pass Pattern

```cpp
gfx_backend_t&     backend   = gfx_backend_t::get();
const gfx_handle_t cmd       = _pfd[frame_index].cmd_post_custom;
const gfx_handle_t queue_gfx = backend.get_queue_gfx();

backend.reset_command_buffer(cmd);
backend.cmd_bind_layout(cmd, {.layout = global_layout});
backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

const barrier_t begin_barriers[] = {
    {.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = dst_tex, .flags = barrier_flags_e::baf_is_texture},
};
backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = 1});

const render_pass_color_attachment_t att{.texture = dst_tex, .load_op = load_op_e::dont_care, .store_op = store_op_e::store, .view_index = 1};
backend.cmd_begin_render_pass(cmd, {.color_attachments = &att, .color_attachment_count = 1});
backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

const u32 pass_constants[] = {src_srv_index, my_params_cbv_index};
backend.cmd_bind_constants(cmd, {.data = pass_constants, .offset = constant_rp3, .count = 2, .param_index = 0});
backend.cmd_bind_pipeline(cmd, {.pipeline = custom_pipeline});
backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1});
backend.cmd_end_render_pass(cmd, {});

const barrier_t end_barriers[] = {
    {.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = dst_tex, .flags = barrier_flags_e::baf_is_texture},
};
backend.cmd_barrier(cmd, {.barriers = end_barriers, .barrier_count = 1});
backend.close_command_buffer(cmd);
backend.submit_commands(queue_gfx, &cmd, 1);
```

- Sequential submissions on `queue_gfx` execute in order without semaphores; cross-queue work with `queue_compute` requires explicit `queue_signal` / `queue_wait` with a per-frame timeline semaphore.
- Use `buffer_gpu_t` (`<sfg/core/gfx/buffer.hpp>`) for persistently mapped per-frame CBVs/SSBOs (`get_index()` returns its bindless `gpu_index_t`), and `buffer_t` for staging + GPU-only buffers.

---

## 4. Writing a Completely Custom `world_renderer_t`

Implement all pure virtual methods of `sfg::world_renderer_t` (`<sfg/core/runtime/world_renderer/world_renderer.hpp>`):
- **Lifetime**: `init(world_render_context_config_t, world_debug_draw_config_t)`, `uninit()`, `resize(vec2u16_t)` (sanitize zero/minimized sizes via `render_util_t::ensure_world_resolution(size)`).
- **Snapshot**: `produce_snapshot`, `publish_snapshot`, `acquire_snapshot`, `get_render_snapshot_timing`, `get_render_snapshot_slot`.
- **Rendering**: `collect_timings`, `build_render_view`, `render_scene`, `render_post_process`, `render_finalize`.
- **Outputs**: `get_size`, `get_render_view`, `get_world_texture_final` (must be in `resource_state_ps_resource` after `render_finalize`), `get_world_texture_unlit`, `get_depth_texture` (may return `{}`), `get_depth_texture_index`.
- **Editor stubs**: `draw_selection`, `draw_entity_ids` (no-op if editor picking is unused).

---

## 5. Threading, Lifetime & Synchronization Gotchas

1. **Strict thread assertions (`<sfg/core/runtime/engine/engine_threads.hpp>`)**:
   - `render_resources_t::enqueue_*`, `retain_*`, `release_*`, `recycle_handles` are **main-thread only** (or while `!SFG_IS_RENDER_RUNNING()`).
   - `render_resources_t::get_*_hw`, `get_*_gpu_index`, `acquire_snapshot`, and `render_*` require **render-thread access**. Parallel worker threads recording command buffers must construct an `sfg::render_access_scope_t` on the stack.
   - `init`, `uninit`, and `resize` always run with the render thread stopped and all `BACK_BUFFER_COUNT` frame semaphores drained.
2. **Retain/Release snapshot resources**: Any `render_resource_handle_t` copied into a snapshot must be `retain_*`'d in `publish_snapshot()` and `release_*`'d when that producer slot is reused or during `uninit()`.
3. **Never destroy in-flight GPU resources immediately**: When toggling optional passes or recreating buffers dynamically while rendering is active, signal a retirement timeline semaphore on `queue_gfx` and only call `backend.destroy_*` once `backend.get_completed_semaphore_value(sem) >= retire_value` (mirroring `stock_world_renderer_core_context_t::tick_optional_contexts`).
4. **Always index per-frame data by `frame_index`**: Use the `frame_index` (`0 .. BACK_BUFFER_COUNT - 1`) passed into `render_*` / `collect_timings` for all command buffers, semaphores, CBVs, and transient targets.
5. **Plugin unload assertion**: `game_plugin_runtime_t::deactivate` asserts zero live plugin-created `world_renderer_t` instances; all custom renderers must be `uninit()`'d and destroyed via `destroy_world_renderer` while the render thread is stopped.
