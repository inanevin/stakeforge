# Stakeforge Physics, Character Mover, Ragdolls & Tick Ordering Guide

Stakeforge uses **Jolt Physics** exposed through `world.get_physics()` (`sfg::physics_world_t` in `<sfg/core/runtime/physics/physics_world.hpp>`) and ECS components in `<sfg/core/runtime/world/engine_components.hpp>`.

---

## 1. Exact World Tick & Transform Pipeline Order

Both standalone (`stakeforge_game`) and Play-in-Editor run a fixed-step accumulator (`dt = 1.0f / project_settings.world_tick_rate`, clamped to `max_sim_steps` per frame).

### `begin_play()` Order
1. `update_world_transforms()`
2. Audio, particle, sequence, and UI canvas controllers initialize.
3. `_physics_world.sync_body_create_destroy()` — creates rigid bodies and character movers already present in the scene (**not** constraints or ragdolls; those create on the first `tick_physics()`).
4. **`plugin.begin_play(world)`**

### Per Fixed Simulation Step (While Playing)

1. **`world.tick_logic(dt)`** (`scaled_dt = dt * time_scale`):
   - **`plugin.tick_logic(world, scaled_dt)`** — set velocities, apply impulses, issue character movement, move kinematic/dynamic targets.
   - `sync_destroyers(world, scaled_dt)` and `_audio_controller.tick(scaled_dt)`.
2. **`world.update_world_transforms_for_tick()`**:
   - Snapshots `prev_abs_* = abs_*` for render interpolation.
   - Propagates dirty transforms into `abs_*` and sets **`system_transform_flag_physics_pose_pending`** so physics picks up gameplay transform edits.
   - Applies & clears `system_transform_flag_snap_interpolation` (from `mark_entity_teleported`).
3. **`world.tick_physics(dt)`**:
   - `_physics_world.tick(scaled_dt)`:
     1. Clears contact events.
     2. `sync_ragdoll_create_destroy()` -> `sync_body_create_destroy()` -> `sync_constraint_create_destroy()` -> `sync_constraint_properties()`.
     3. `sync_bodies_to_physics()` — pushes `physics_pose_pending` transforms into Jolt via `SetPositionAndRotation`.
     4. Inner physics substep loop (`1.0f / world_physics_rate`, up to `max_sim_steps`):
        - `update_characters(fixed_delta)` (`JPH::CharacterVirtual::ExtendedUpdate`)
        - Jolt `_system->Update(...)`
        - `drain_contact_events()`
     5. If >= 1 physics step ran: writes Jolt poses back into ECS (`sync_dynamic_and_kinematics_bodies_into_ecs()` and `sync_ragdolls_into_world()`).
   - `update_world_transforms_from_physics()` — updates `abs_*` from physics without overwriting `prev_abs_*` or re-marking `physics_pose_pending`.
   - Dispatches every `physics_contact_event_t` to **`plugin.physics_contact(world, contact)`**.
   - Calls **`plugin.tick_post_physics(world, scaled_dt)`**.
4. **`world.update_world_transforms()`** — propagates transforms modified during `physics_contact` or `tick_post_physics`.
5. **`world.tick_animation_logic(dt)`**:
   - `_animation_processor.tick(scaled_dt, view)` synchronizes skeletons and samples animation sources.
   - `_sequence_controller.tick(scaled_dt)` applies sequence tracks and fires events.
   - `_animation_processor.evaluate_poses()` evaluates the animated model-space transforms.
   - **`plugin.tick_post_animation(world, scaled_dt)`** can read those transforms and set bone overrides.
   - `_animation_processor.finalize_poses()` writes the shared palette using bone overrides or ragdoll globals, then updates slot attachments.
6. **`world.update_world_transforms()`** -> `update_screen_camera()`.
7. **`world.tick_post(dt)`**:
   - `_particle_simulation.tick(scaled_dt)`
   - `_canvas_controller.tick(dt)` (**unscaled `dt`**) + `dispatch_events()` (`plugin.canvas_event`)
   - `sync_reflection_probes()`
   - **`plugin.tick_post(world, scaled_dt)`**

### Per Rendered Frame (After Fixed-Step Loop)
1. **Editor only**: **`plugin.editor_tick(world, frame_dt)`** *(Note: currently called every frame in the editor even during play mode — check `!world.is_playing()` inside `editor_tick` if you want edit-mode-only logic!)*
2. **`world.update()`**: syncs sprites & AABBs, then calls **`plugin.update(world)`** (variable-rate, once per rendered frame).
3. `produce_snapshot(...)` (render thread interpolates between `prev_abs_*` and `abs_*`).

---

## 2. Physics Components & `physics_world_t` APIs

### Components
- **`component_physical_t`**: rigid body (`shape`: `box`, `sphere`, `capsule`, `cylinder`, `mesh`, `compound`; `motion_type`: `static_body`, `kinematic_body`, `dynamic_body`; `collision_layer` `0..31`; `is_sensor`; `motion_quality_continuous`; `physical_material`; `collision_mesh`; `mass`, `gravity_factor`, `linear_damping`, `angular_damping`, `allow_sleep`).
- **`component_compound_shape_t`**: attached to immediate child entities under a parent with `shape = compound`.
- **`component_character_mover_t`**: Jolt `CharacterVirtual` capsule (`radius`, `half_height`, `shape_offset`, `max_slope_degrees`, `step_up`, `step_down`, `min_step_forward`, `step_forward_test`, `mass`, `max_strength`, `padding`, `collision_layer`).
- Put `component_ragdoll_t` (`ragdoll`, `collision_layer`) on the entity with `component_skeleton_t`. The rig must match the ragdoll's target skeleton.
- **Constraints**: `component_fixed_constraint_t`, `distance`, `point`, `hinge`, `cone`, `slider`, `swing_twist`, `six_dof`, `pulley`, and `component_vehicle_constraint_t` (connect `entity` to `target_entity` GUID, or world when `NULL_ENTITY_GUID`).

### Key `physics_world_t` Calls
- **Bodies**: `set_body_linear_velocity`, `set_body_angular_velocity`, `add_body_impulse` (also works on active ragdolls), `wake_body`, `get_body_state(entity, out_state)`, `is_body(entity)`. *(No `add_force`, `add_torque`, or `add_impulse_at_position` APIs exist — scale impulse by `dt` in `tick_logic` for continuous forces.)*
- **Character Mover**: `is_character(entity)`, `set_character_velocity`, `add_character_velocity`, `jump_character(entity, speed)` (only fires when `OnGround`), `teleport_character(entity, pos)`, `get_character_state(entity, out_state)` (`velocity`, `ground_normal`, `ground_velocity`, `ground_entity`, `is_grounded`).
- **Spatial Queries** (`physics_query_filter_t`):
  - `raycast_any`, `raycast_closest`, `raycast_all`
  - `linecast_closest`, `linecast_closest_batch`
  - `spherecast_any`, `spherecast_closest`, `spherecast_all`
  - *(No boxcast, capsulecast, or overlap queries exist yet.)*
- **Ragdolls**: Primarily ECS-driven (add/enable `component_ragdoll_t` to activate; remove/disable to return to animation). Explicit helpers: `create_ragdoll`, `destroy_ragdoll`, `begin_ragdoll_drag` / `update_ragdoll_drag` / `end_ragdoll_drag`, `get_ragdoll_joint_globals`.
- **Contacts**: `get_contact_events()` or `game_plugin_callbacks_t::physics_contact(world, event)` (`begin`, `persist`, `end`).

---

## 3. Critical Gotchas (Read Carefully!)

### 1. Character Mover Rotation & Position Overwrite
`JPH::CharacterVirtual` owns its own internal pose AND an inner kinematic body, and `sync_dynamic_and_kinematics_bodies_into_ecs()` writes that inner body's position **and rotation** back to ECS every physics step:
- **Never rotate a `component_character_mover_t` entity directly** via `set_entity_rot_local()` — physics will overwrite it back to its spawn rotation on the next step! Put your character mesh, camera pivot, and yaw/pitch rotation on a **child entity** instead.
- **Never teleport a character with `set_entity_pos_local()`** — it will snap back! Always call `physics.teleport_character(e, new_pos)` AND `world.mark_entity_teleported(e)` (because `teleport_character` does not set the interpolation snap flag).
- **Preserve vertical velocity when setting horizontal movement**: `set_character_velocity(e, vel)` overwrites gravity-accumulated `velocity.y`. Read `get_character_state(e, state)` first and keep `vel.y = state.velocity.y` unless jumping/overriding.
- **Always guard mid-session spawns with `is_character(e)`**: `set_character_velocity`, `add_character_velocity`, `jump_character`, and `teleport_character` **`SFG_ASSERT`** that the character is already created (which happens on the first `tick_physics()` after spawn).
- **Runtime edits to character mover fields**: Only `step_up`, `step_down`, `min_step_forward`, `step_forward_test`, and sweep `collision_layer` update live; changing `radius`, `half_height`, `shape_offset`, `max_slope_degrees`, `mass`, or `padding` has no effect after creation.

### 2. Kinematic Bodies & Moving Platforms
- Moving a kinematic body via `set_entity_pos_local()` / `set_entity_rot_local()` teleports it in Jolt (`SetPositionAndRotation`) with **zero velocity**. Dynamic objects resting on it won't receive friction, and `CharacterVirtual::ground_velocity` will be zero.
- For moving platforms or sweeping doors, drive kinematic bodies with `set_body_linear_velocity()` / `set_body_angular_velocity()` so Jolt integrates continuous velocity.

### 3. Mutual Exclusion of Physics Components
- **Never put both `component_physical_t` and `component_character_mover_t` on the same entity** — both creation queries exclude the other, so **neither** will be created!
- Adding `component_ragdoll_t` destroys any existing `component_system_physics_t` on that entity and takes exclusive physics ownership.
- A new ragdoll can enter physics on the first physics tick after animation initializes the owner's `component_system_skeleton_t` and finalizes its pose.

### 4. Sensors, Collision Layers & Query Filter Traps
- **`physics_query_filter_t` hits sensors by default!** `physics_query_flag_all` includes `static | kinematic | dynamic | sensor | character`. Explicitly clear `physics_query_flag_sensor` (e.g., `flags = physics_query_flag_static | physics_query_flag_kinematic | physics_query_flag_dynamic`) if gameplay raycasts shouldn't stop on trigger volumes.
- **Never pass ONLY `physics_query_flag_sensor`** — the broadphase filter only matches `static` or `kinematic | dynamic | character`, so sensor-only flags match zero broadphase layers. Always combine `sensor` with `static`/`kinematic`/`dynamic`.
- **Static vs Static never collides** (so a static sensor only detects kinematic/dynamic bodies).
- **Kinematic sensors vs Static/Kinematic**: disabled by default unless `project_settings.physics.kinematic_sensors_collide_with_non_dynamic = true`.
- **Collision matrix is strictly symmetric**: Both `(mask[a] & (1 << b))` and `(mask[b] & (1 << a))` must be set. Configure layers via `project_settings_set` MCP tool or Project Settings.
- **`physics_contact_type_e::end` events** have zeroed `position`, `normal`, and `penetration`. Destroying a body before `drain_contact_events()` drops its `end` event.

### 5. Scale, Compound Shapes & Runtime Component Mutation
- **Entity scale is baked into colliders ONLY at body creation time** — calling `set_entity_scale_local()` at runtime does NOT resize Jolt shapes.
- **`component_character_mover_t` ignores entity scale completely** (uses raw `radius` and `half_height`).
- **`mesh` colliders only support `static_body`** (dynamic/kinematic mesh colliders fail creation).
- **Mutating any field of `component_physical_t` destroys and recreates the Jolt body**, resetting its current velocity and recreating attached constraints.
- **Compound shapes** collect immediate `component_compound_shape_t` children only when the parent body is created; editing child compound transforms later does not rebuild the parent shape.
- **Constraints**: Adding/removing extra constraint components on an entity that already has `component_system_constraints_t` is not detected dynamically at runtime; configure all constraints before the first `tick_physics()`.
- **`component_vehicle_constraint_t` validation**: Requires `dynamic_body`, non-empty `wheels` and `differentials`, `differential_limited_slip_ratio > 1.0f`, every differential's `limited_slip_ratio > 1.0f` and `differential_ratio > 0.0f`, valid distinct wheel indices, and `sum(engine_torque_ratio) == 1.0f` (within `1e-6f`).
- **Dual-accumulator beat**: When `world_physics_rate != world_tick_rate` (or `time_scale < 1`), some world ticks execute 0 physics steps (skipping ECS pose sync) while others execute 2+. Keep `world_physics_rate == world_tick_rate` unless you specifically need higher physics frequency.
- **`attach_to()` transform dirtying**: `world.attach_to(child, parent, keep_world_transform)` does not set `system_transform_flag_dirty` if `keep_world_transform == false` and no setter follows; call a transform setter or `update_world_transforms()` after reparenting.
