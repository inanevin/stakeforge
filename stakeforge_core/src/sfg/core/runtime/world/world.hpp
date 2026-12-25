/*
This file is a part of stakeforge_engine: https://github.com/inanevin/stakeforge
Copyright [2025-] Inan Evin

Stakeforge is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, version 3 of the License.

Stakeforge is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Stakeforge. If not, see <https://www.gnu.org/licenses/>.

As an additional permission under section 7 of GPLv3, the copyright
holders grant the Stakeforge Game Linking Exception, version 1.0,
in GAME-LINKING-EXCEPTION.md.
*/

#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/span.hpp"
#include "core/data/vector.hpp"
#include "core/data/string.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec3f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/resource_type.hpp"
#include "core/runtime/world/ecs_table.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/environment_debug_view.hpp"
#include "core/runtime/world/system_components.hpp"
#include "core/runtime/animation/animation_processor.hpp"
#include "core/runtime/world/world_audio_controller.hpp"
#include "core/runtime/world/world_canvas_controller.hpp"
#include "core/runtime/world/world_debug_draw.hpp"
#include "core/runtime/world/world_particle_simulation.hpp"
#include "core/runtime/world/world_screen.hpp"
#include "core/runtime/world/world_util.hpp"
#include "core/runtime/world/world_camera_controller.hpp"
#include "core/runtime/world/world_sequence_controller.hpp"
#include "core/runtime/physics/physics_world.hpp"

namespace sfg
{
	struct world_renderer_camera_t;
	class mat4x3_t;
	class istream_t;
	struct world_init_config_t;
	struct component_hierarchy_t;
	struct prefab_internals_t;
	struct sequence_event_t;

	/// <summary>Verbosity level of the on-screen performance stats HUD drawn by <see cref="world_t::draw_stats"/>.</summary>
	enum class world_stats_debug_type_e : u8
	{
		none,
		light,
		detailed,
	};

	/// <summary>Initial parent and local transform overrides passed when instantiating a prefab into a <see cref="world_t"/>.</summary>
	struct prefab_spawn_params_t
	{
		entity_id_t parent		= NULL_ENTITY_ID;
		vec3f_t		local_pos	= vec3f_t::zero;
		quat_t		local_rot	= {};
		vec3f_t		local_scale = vec3f_t::one;
	};

	/// <summary>
	/// Top-level simulation world owning the ECS component tables, entity hierarchy/transforms, physics, skeletal animation, audio, particles, UI canvases, screen/cursor state, and debug draw.
	/// </summary>
	class SFG_API world_t final
	{
		friend class world_component_util_t;

	public:
		world_t();
		~world_t();
		world_t(const world_t&)				= delete;
		world_t& operator=(const world_t&)	= delete;
		world_t(world_t&& other)			= delete;
		world_t& operator=(world_t&& other) = delete;

		/// <summary>Tracks a resource handle referenced by entities in this world and whether it has been loaded by the world.</summary>
		struct world_resource_t
		{
			resource_handle_t handle = NULL_RESOURCE_HANDLE;
			resource_type_e	  type	 = resource_type_e::invalid;
			bool			  loaded = false;
		};

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Initializes built-in/plugin component tables and all world subsystems from <paramref name="config"/>.</summary>
		void init(const world_init_config_t& config);

		/// <summary>[Engine Internal] Unloads tracked resources, tears down all subsystems, and frees all component tables.</summary>
		void uninit();

		/// <summary>[Engine Internal] Transitions the world into play mode (starts audio/particles, dispatches plugin <c>begin_play</c>).</summary>
		void begin_play();

		/// <summary>[Engine Internal] Exits play mode (dispatches plugin <c>end_play</c>, stops audio/particles, resets cursor and play-only resources).</summary>
		void end_play();

		/// <summary>Pauses all active audio voices owned by this world.</summary>
		void pause_audio();

		/// <summary>Resumes audio voices previously paused by <see cref="pause_audio"/>.</summary>
		void resume_audio();

		/// <summary>Sets the simulation time scale multiplier (0 pauses scaled simulation and world audio; negative values are clamped to 0).</summary>
		void set_time_scale(f32 time_scale);

		/// <summary>[Engine Internal] Clears all entities, component tables, and subsystem runtime state without uninitializing the world.</summary>
		void reset_world_state();

		/// <summary>Requests an asynchronous transition to the packaged/project level identified by <paramref name="name_hash"/> (consumed by the host runtime).</summary>
		void load_level(sid_t name_hash);

		/// <summary>[Engine Internal] Returns and clears the pending level-load request hash (<c>NULL_SID</c> if none).</summary>
		sid_t consume_requested_level_load();

		/// <summary>[Engine Internal] Steps the physics simulation by <paramref name="dt"/> seconds, dispatches contact events, and syncs transforms from physics.</summary>
		void tick_physics(f32 dt);

		/// <summary>[Engine Internal] Advances skeletal animation players/libraries and slot attachments by <paramref name="dt"/> seconds.</summary>
		void tick_animation_logic(f32 dt);

		/// <summary>[Engine Internal] Forwards an animation notify event from <see cref="animation_processor_t"/> to the active game plugin.</summary>
		void on_animation_callback(entity_id_t entity, sid_t event);

		/// <summary>[Engine Internal] Forwards a sequence-started lifecycle notification from <see cref="world_sequence_controller_t"/> to the active game plugin.</summary>
		void on_sequence_started(entity_id_t entity);

		/// <summary>[Engine Internal] Forwards a sequence-finished lifecycle notification from <see cref="world_sequence_controller_t"/> to the active game plugin.</summary>
		void on_sequence_finished(entity_id_t entity);

		/// <summary>[Engine Internal] Forwards a custom sequence event from <see cref="world_sequence_controller_t"/> to the active game plugin.</summary>
		void on_sequence_callback(entity_id_t entity, const sequence_event_t& event);

		/// <summary>[Engine Internal] Advances fixed-step gameplay logic, audio, particles, destroyers, and UI canvases by <paramref name="dt"/> seconds.</summary>
		void tick_logic(f32 dt);

		/// <summary>[Engine Internal] Resolves the screen camera, records its pose for the next animation tick and suppresses interpolation across hard cuts.</summary>
		bool refresh_main_camera(world_renderer_camera_t& out_view, const camera_override_t* request = nullptr);

		/// <summary>[Engine Internal] Runs late fixed-step updates (plugin <c>tick_post</c>, skinning matrices, AABB/sprite/reflection-probe sync) by <paramref name="dt"/> seconds.</summary>
		void tick_post(f32 dt);

		/// <summary>[Engine Internal] Runs the per-frame variable-rate update (plugin <c>update</c>).</summary>
		void update();

		/// <summary>[Engine Internal] Draws the on-screen frame/GPU stats overlay into <see cref="get_debug_draw"/> using <paramref name="font"/> according to <see cref="get_stats_debug_type"/>.</summary>
		void draw_stats(resource_handle_t font);

		/// <summary>[Engine Internal] Routes a keyboard event to UI canvases and the active game plugin.</summary>
		void key_event(u16 key, u16 scan_code, u8 action);

		/// <summary>[Engine Internal] Routes a window focus event (flushing held keys on focus loss) to the active game plugin.</summary>
		void focus_event(bool focused);

		/// <summary>[Engine Internal] Routes a mouse button event to UI canvases and the active game plugin.</summary>
		void mouse_button_event(u8 button, u8 action, f32 position_x, f32 position_y);

		/// <summary>[Engine Internal] Routes a mouse move event to UI canvases and the active game plugin.</summary>
		void mouse_move_event(f32 position_x, f32 position_y, f32 delta_x, f32 delta_y);

		/// <summary>[Engine Internal] Routes a mouse wheel event to UI canvases and the active game plugin.</summary>
		void mouse_wheel_event(f32 position_x, f32 position_y, f32 delta);

		// -----------------------------------------------------------------------------
		// entity
		// -----------------------------------------------------------------------------

		/// <summary>Generates a new random 64-bit <see cref="entity_guid_t"/>.</summary>
		entity_guid_t generate_guid() const;

		/// <summary>Allocates a new entity with default transform, hierarchy, GUID (auto-generated if <c>NULL_ENTITY_GUID</c>), and optional <paramref name="name"/>.</summary>
		entity_id_t create_entity(const char* name = nullptr, entity_guid_t guid = NULL_ENTITY_GUID);

		/// <summary>Destroys a single entity <paramref name="id"/>, detaching its children and removing all of its components and subsystem state.</summary>
		void destroy_entity(entity_id_t id);

		/// <summary>Recursively destroys entity <paramref name="id"/> and all of its descendants.</summary>
		void destroy_entity_tree(entity_id_t id);

		/// <summary>Updates the display name of entity <paramref name="id"/> (truncates/copies into its 64-byte name buffer).</summary>
		void set_entity_name(entity_id_t id, const char* name);

		/// <summary>Enables or disables entity <paramref name="id"/> (and optionally all descendants when <paramref name="recurse_children"/> is true) via <see cref="component_disabled_t"/>.</summary>
		void set_entity_enabled(entity_id_t id, bool enabled, bool recurse_children = true);

		/// <summary>Returns the parent entity ID of <paramref name="id"/>, or <c>NULL_ENTITY_ID</c> if it is a root entity.</summary>
		entity_id_t get_entity_parent(entity_id_t id) const;

		/// <summary>Returns the persistent 64-bit <see cref="entity_guid_t"/> of entity <paramref name="id"/>.</summary>
		entity_guid_t get_entity_guid(entity_id_t id) const;

		/// <summary>Finds the alive entity matching <paramref name="guid"/>, or returns <c>NULL_ENTITY_ID</c> if not found.</summary>
		entity_id_t find_by_guid(entity_guid_t guid) const;

		/// <summary>Finds the first alive entity whose name equals <paramref name="name"/>, or returns <c>NULL_ENTITY_ID</c>.</summary>
		entity_id_t find_by_name(const char* name) const;

		/// <summary>Finds the first alive entity carrying project tag bit <paramref name="tag_index"/>, or returns <c>NULL_ENTITY_ID</c>.</summary>
		entity_id_t find_by_tag(u32 tag_index) const;

		/// <summary>Finds the first alive entity owning component table <paramref name="type_id"/>, or returns <c>NULL_ENTITY_ID</c>.</summary>
		entity_id_t find_by_component(sid_t type_id) const;

		/// <summary>Typed overload of <see cref="find_by_component(sid_t)"/> searching for the first alive entity with component <typeparamref name="T"/>.</summary>
		template <typename T> entity_id_t find_by_component() const
		{
			return find_by_component(type_id_t<T>::value);
		}

		/// <summary>Parents entity <paramref name="id"/> under <paramref name="parent"/> (detaching from any previous parent), optionally recalculating its local transform to preserve its world-space transform, and marks transforms dirty.</summary>
		void attach_to(entity_id_t id, entity_id_t parent, bool keep_world_transform = true);

		/// <summary>Detaches entity <paramref name="id"/> from its current parent so it becomes a root entity, optionally recalculating its local transform to preserve its world-space transform, and marks transforms dirty.</summary>
		void detach(entity_id_t id, bool keep_world_transform = true);

		// -----------------------------------------------------------------------------
		// resource
		// -----------------------------------------------------------------------------

		/// <summary>Registers <paramref name="handle"/> (<paramref name="type"/>) in the world's tracked resource list (loading it immediately if already in play mode). Returns true if newly added.</summary>
		bool add_resource(resource_type_e type, resource_handle_t handle);

		/// <summary>Reflects over all components on <paramref name="entity"/> (and its descendants unless <paramref name="omit_children"/> is true) and registers every referenced resource via <see cref="add_resource"/>.</summary>
		void scan_for_resources(entity_id_t entity, bool omit_children = false);

		/// <summary>Registers and loads references from just the edited component on each target entity.</summary>
		void scan_component_resources(sid_t component_type, span_t<const entity_id_t> entities);

		/// <summary>[Engine Internal] Loads all registered resources in <see cref="get_used_resources"/> through <see cref="resource_manager_t"/>.</summary>
		void load_all_used_resources();

		/// <summary>[Engine Internal] Unloads all loaded resources in <see cref="get_used_resources"/> through <see cref="resource_manager_t"/>.</summary>
		void unload_all_used_resources();

		/// <summary>[Engine Internal] Unloads and clears the world's tracked resource list.</summary>
		void clear_used_resources();

		/// <summary>Returns the list of resources tracked by this world.</summary>
		inline const vector_t<world_resource_t>& get_used_resources() const
		{
			return _used_resources;
		}

		// -----------------------------------------------------------------------------
		// transformation
		// -----------------------------------------------------------------------------

		/// <summary>Sets the local position of entity <paramref name="id"/> and marks its world transform dirty.</summary>
		void set_entity_pos_local(entity_id_t id, const vec3f_t& pos);

		/// <summary>Sets the local rotation of entity <paramref name="id"/> and marks its world transform dirty.</summary>
		void set_entity_rot_local(entity_id_t id, const quat_t& rot);

		/// <summary>Sets the local scale of entity <paramref name="id"/> and marks its world transform dirty.</summary>
		void set_entity_scale_local(entity_id_t id, const vec3f_t& scale);

		/// <summary>Snaps previous-frame transforms to current transforms on <paramref name="id"/> and its subtree to prevent motion-blur/interpolation streaks after teleporting.</summary>
		void mark_entity_teleported(entity_id_t id);

		/// <summary>Returns entity <paramref name="id"/>'s local-space position.</summary>
		const vec3f_t& get_entity_pos_local(entity_id_t id) const;

		/// <summary>Returns entity <paramref name="id"/>'s local-space rotation quaternion.</summary>
		const quat_t& get_entity_rot_local(entity_id_t id) const;

		/// <summary>Returns entity <paramref name="id"/>'s local-space scale.</summary>
		const vec3f_t& get_entity_scale_local(entity_id_t id) const;

		/// <summary>Returns the cached world-space position from the most recent transform sync (fast, but does not recompute dirty ancestors).</summary>
		inline const vec3f_t& get_entity_pos_last_abs(entity_id_t id) const
		{
			return _system_components.transform_table->get_as_const<component_system_transform_t>(id).abs_pos;
		}

		/// <summary>Returns the cached world-space rotation from the most recent transform sync.</summary>
		inline const quat_t& get_entity_rot_last_abs(entity_id_t id) const
		{
			return _system_components.transform_table->get_as_const<component_system_transform_t>(id).abs_rot;
		}

		/// <summary>Returns the cached world-space scale from the most recent transform sync.</summary>
		inline const vec3f_t& get_entity_scale_last_abs(entity_id_t id) const
		{
			return _system_components.transform_table->get_as_const<component_system_transform_t>(id).abs_scale;
		}

		/// <summary>Converts a world-space position <paramref name="pos"/> into local space relative to <paramref name="parent_abs_matrix"/>.</summary>
		static inline vec3f_t abs_pos_to_local(const vec3f_t& pos, const mat4x3_t& parent_abs_matrix)
		{
			return parent_abs_matrix.inverse() * pos;
		}

		/// <summary>Converts a world-space rotation <paramref name="rot"/> into local space relative to <paramref name="parent_abs_rot"/>.</summary>
		static inline quat_t abs_rot_to_local(const quat_t& rot, const quat_t& parent_abs_rot)
		{
			return parent_abs_rot.inverse() * rot;
		}

		/// <summary>Converts a world-space scale <paramref name="scale"/> into local space relative to <paramref name="parent_abs_scale"/>.</summary>
		static inline vec3f_t abs_scale_to_local(const vec3f_t& scale, const vec3f_t& parent_abs_scale)
		{
			return {
				parent_abs_scale.x != 0.0f ? scale.x / parent_abs_scale.x : 0.0f,
				parent_abs_scale.y != 0.0f ? scale.y / parent_abs_scale.y : 0.0f,
				parent_abs_scale.z != 0.0f ? scale.z / parent_abs_scale.z : 0.0f,
			};
		}

		/// <summary>Walks the ancestor chain to compute the up-to-date world-space position, rotation, scale, and 4x3 matrix of <paramref name="id"/>.</summary>
		void calculate_entity_abs_transform(entity_id_t id, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, mat4x3_t& out_matrix) const;

		/// <summary>Walks the ancestor chain to compute the up-to-date world-space transform of <paramref name="id"/>'s parent (identity if root).</summary>
		void calculate_entity_parent_abs_transform(entity_id_t id, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, mat4x3_t& out_matrix) const;

		/// <summary>Computes and returns the up-to-date world-space 4x3 transform matrix of entity <paramref name="id"/>.</summary>
		mat4x3_t calculate_entity_abs_matrix(entity_id_t id) const;

		/// <summary>Computes and returns the up-to-date world-space 4x3 transform matrix of entity <paramref name="id"/>'s parent (identity if root).</summary>
		mat4x3_t calculate_entity_parent_abs_matrix(entity_id_t id) const;

		/// <summary>Propagates dirty local transforms down the hierarchy into cached world-space transforms without advancing previous-frame interpolation state.</summary>
		void update_world_transforms();

		/// <summary>[Engine Internal] Snapshots previous-frame world transforms and propagates dirty local transforms for a simulation tick.</summary>
		void update_world_transforms_for_tick();

		// -----------------------------------------------------------------------------
		// tables
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Registers and initializes a new <see cref="ecs_component_table_t"/> for <paramref name="desc"/>.</summary>
		ecs_component_table_t& add_component_table(const ecs_component_type_desc_t& desc);

		/// <summary>[Engine Internal] Rebinds cached pointers to core engine/system component tables after table storage grows or migrates.</summary>
		void refresh_component_table_cache();

		/// <summary>Changes whenever cached component table addresses or layouts must be resolved again.</summary>
		inline u32 get_component_table_revision() const
		{
			return _component_table_revision;
		}

		/// <summary>Returns a const pointer to the component table for <paramref name="type_id"/>, or nullptr if not registered.</summary>
		const ecs_component_table_t* find_component_table(sid_t type_id) const;

		/// <summary>Returns a mutable pointer to the component table for <paramref name="type_id"/>, or nullptr if not registered.</summary>
		ecs_component_table_t* find_component_table(sid_t type_id);

		/// <summary>Returns a const reference to the component table for <paramref name="type_id"/>. Asserts the table exists.</summary>
		const ecs_component_table_t& get_component_table(sid_t type_id) const;

		/// <summary>Returns a mutable reference to the component table for <paramref name="type_id"/>. Asserts the table exists.</summary>
		ecs_component_table_t& get_component_table(sid_t type_id);

		/// <summary>Returns all component tables registered in this world.</summary>
		const vector_t<ecs_component_table_t>& get_component_tables() const;

		/// <summary>Returns the null-terminated display name of entity <paramref name="id"/>.</summary>
		const char* get_entity_name(entity_id_t id) const;

		/// <summary>Returns true if entity <paramref name="id"/> is currently alive.</summary>
		inline bool is_alive(entity_id_t id) const
		{
			return _engine_components.alive_table->has(id);
		}

		/// <summary>Returns true if entity <paramref name="id"/> does not carry <see cref="component_disabled_t"/>.</summary>
		inline bool is_entity_enabled(entity_id_t id) const
		{
			return !_engine_components.disabled_table->has(id);
		}

		/// <summary>Returns a const reference to the component table for <typeparamref name="T"/>. Asserts the table exists.</summary>
		template <typename T> const ecs_component_table_t& get_component_table() const
		{
			return get_component_table(type_id_t<T>::value);
		}

		/// <summary>Returns a mutable reference to the component table for <typeparamref name="T"/>. Asserts the table exists.</summary>
		template <typename T> ecs_component_table_t& get_component_table()
		{
			return get_component_table(type_id_t<T>::value);
		}

		/// <summary>Returns a const pointer to the component table for <typeparamref name="T"/>, or nullptr if not registered.</summary>
		template <typename T> const ecs_component_table_t* find_component_table() const
		{
			return find_component_table(type_id_t<T>::value);
		}

		/// <summary>Returns a mutable pointer to the component table for <typeparamref name="T"/>, or nullptr if not registered.</summary>
		template <typename T> ecs_component_table_t* find_component_table()
		{
			return find_component_table(type_id_t<T>::value);
		}

		/// <summary>[Engine Internal] Returns true if one or more guarded component queries are currently active.</summary>
		inline bool is_component_query_active() const
		{
			return _active_component_query_count != 0;
		}

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the world's immediate-mode 3D/2D debug drawing interface.</summary>
		inline world_debug_draw_t& get_debug_draw()
		{
			return _debug_draw;
		}

		/// <summary>Returns a const reference to the world's debug drawing interface.</summary>
		inline const world_debug_draw_t& get_debug_draw() const
		{
			return _debug_draw;
		}

		/// <summary>Returns the world's Jolt <see cref="physics_world_t"/> simulation and spatial query interface.</summary>
		inline physics_world_t& get_physics()
		{
			return _physics_world;
		}

		/// <summary>Returns a const reference to the world's <see cref="physics_world_t"/>.</summary>
		inline const physics_world_t& get_physics() const
		{
			return _physics_world;
		}

		/// <summary>Returns the world's skeletal <see cref="animation_processor_t"/>.</summary>
		inline animation_processor_t& get_animation_processor()
		{
			return _animation_processor;
		}

		/// <summary>Returns a const reference to the world's <see cref="animation_processor_t"/>.</summary>
		inline const animation_processor_t& get_animation_processor() const
		{
			return _animation_processor;
		}

		/// <summary>Returns the world's <see cref="world_audio_controller_t"/> for controlling entity audio sources.</summary>
		inline world_audio_controller_t& get_audio_controller()
		{
			return _audio_controller;
		}

		/// <summary>Returns a const reference to the world's <see cref="world_audio_controller_t"/>.</summary>
		inline const world_audio_controller_t& get_audio_controller() const
		{
			return _audio_controller;
		}

		/// <summary>Returns the world's <see cref="world_canvas_controller_t"/> managing 2D/3D UI canvases.</summary>
		inline world_canvas_controller_t& get_canvas_controller()
		{
			return _canvas_controller;
		}

		/// <summary>Returns a const reference to the world's <see cref="world_canvas_controller_t"/>.</summary>
		inline const world_canvas_controller_t& get_canvas_controller() const
		{
			return _canvas_controller;
		}

		/// <summary>Returns the active on-screen stats overlay verbosity level.</summary>
		inline world_stats_debug_type_e get_stats_debug_type() const
		{
			return _stats_debug_type;
		}

		/// <summary>Sets the on-screen stats overlay verbosity level and schedules an immediate refresh.</summary>
		inline void set_stats_debug_type(world_stats_debug_type_e type)
		{
			_stats_debug_type			 = type;
			_stats_debug.next_refresh_us = 0;
		}

		/// <summary>Returns the active G-buffer / GI / lighting debug visualization mode.</summary>
		inline environment_debug_view_e get_debug_view() const
		{
			return _debug_view;
		}

		/// <summary>Sets the G-buffer / GI / lighting debug visualization mode.</summary>
		inline void set_debug_view(environment_debug_view_e debug_view)
		{
			_debug_view = debug_view;
		}

		/// <summary>Returns true if wireframe rendering is enabled for this world.</summary>
		inline bool is_wireframe() const
		{
			return _wireframe;
		}

		/// <summary>Enables or disables wireframe rendering for this world.</summary>
		inline void set_wireframe(bool wireframe)
		{
			_wireframe = wireframe;
		}

		/// <summary>Returns the world's <see cref="world_screen_t"/> for screen/world projection and cursor control.</summary>
		inline world_screen_t& get_screen()
		{
			return _screen;
		}

		/// <summary>Returns a const reference to the world's <see cref="world_screen_t"/>.</summary>
		inline const world_screen_t& get_screen() const
		{
			return _screen;
		}

		/// <summary>Returns the world's <see cref="world_particle_simulation_t"/>.</summary>
		inline world_particle_simulation_t& get_particle_simulation()
		{
			return _particle_simulation;
		}

		/// <summary>Returns a const reference to the world's <see cref="world_particle_simulation_t"/>.</summary>
		inline const world_particle_simulation_t& get_particle_simulation() const
		{
			return _particle_simulation;
		}

		/// <summary>Returns the world's <see cref="world_sequence_controller_t"/> managing sequence playback and camera cut overrides.</summary>
		inline world_sequence_controller_t& get_sequence_controller()
		{
			return _sequence_controller;
		}

		/// <summary>Returns a const reference to the world's <see cref="world_sequence_controller_t"/>.</summary>
		inline const world_sequence_controller_t& get_sequence_controller() const
		{
			return _sequence_controller;
		}

		/// <summary>Owns the camera overrides for this world.</summary>
		inline world_camera_controller_t& get_camera_controller()
		{
			return _camera_controller;
		}

		inline const world_camera_controller_t& get_camera_controller() const
		{
			return _camera_controller;
		}

		/// <summary>Returns the primary entity of the last resolved screen view. Use the camera controller for a live gameplay query.</summary>
		inline entity_id_t get_main_camera_entity() const
		{
			return _main_camera_entity;
		}

		/// <summary>Returns the hashed name identifier of the currently loaded world/level.</summary>
		inline sid_t get_world_name() const
		{
			return _world_name;
		}

		/// <summary>[Engine Internal] Sets the hashed name identifier of the loaded world/level.</summary>
		inline void set_world_name(sid_t world_name)
		{
			_world_name = world_name;
		}

		/// <summary>[Engine Internal] Returns the pending level-load request hash without clearing it.</summary>
		inline sid_t get_requested_level_load() const
		{
			return _requested_level_load;
		}

		/// <summary>Returns true if the world is currently in play mode.</summary>
		inline bool is_playing() const
		{
			return _is_playing;
		}

		/// <summary>Returns the current simulation time scale multiplier.</summary>
		inline f32 get_time_scale() const
		{
			return _time_scale;
		}

		/// <summary>Returns time-scaled elapsed play time in seconds.</summary>
		inline f32 get_elapsed_time() const
		{
			return _elapsed_time;
		}

		/// <summary>Returns unscaled wall-clock elapsed play time in seconds.</summary>
		inline f32 get_real_elapsed_time() const
		{
			return _real_elapsed_time;
		}

	private:
		void update_world_transforms_from_physics();
		void flush_pressed_keys();
		void update_key_state(u16 key, u16 scan_code, u8 action);
		void update_entity_transform(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty);
		void update_entity_transform_for_tick(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty);
		void update_entity_transform_from_physics(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty);
		void set_entity_snap_interpolation_recursive(entity_id_t id);

	private:
		struct stats_debug_state_t
		{
			string_t text			 = {};
			i64		 next_refresh_us = 0;
		};

		struct engine_components_t
		{
			ecs_component_table_t* hierarchy_table = nullptr;
			ecs_component_table_t* guid_table	   = nullptr;
			ecs_component_table_t* transform_table = nullptr;
			ecs_component_table_t* name_table	   = nullptr;
			ecs_component_table_t* alive_table	   = nullptr;
			ecs_component_table_t* disabled_table  = nullptr;
			ecs_component_table_t* prefab_table	   = nullptr;
		};

		struct system_components_t
		{
			ecs_component_table_t* transform_table = nullptr;
			ecs_component_table_t* aabb_table	   = nullptr;
		};

		struct key_state_t
		{
			u16	 scan_code = 0;
			bool pressed   = false;
		};

	private:
		stats_debug_state_t				_stats_debug = {};
		vector_t<ecs_component_table_t> _component_tables;
		vector_t<entity_id_t>			_entity_free_list;
		vector_t<world_resource_t>		_used_resources;
		world_screen_t					_screen						  = {};
		world_debug_draw_t				_debug_draw					  = {};
		physics_world_t					_physics_world				  = {};
		animation_processor_t			_animation_processor		  = {};
		animation_view_t				_animation_view				  = {};
		world_audio_controller_t		_audio_controller			  = {};
		world_canvas_controller_t		_canvas_controller			  = {};
		world_particle_simulation_t		_particle_simulation		  = {};
		u32								_component_table_revision	  = 0;
		world_camera_controller_t		_camera_controller			  = {};
		world_sequence_controller_t		_sequence_controller		  = {};
		engine_components_t				_engine_components			  = {};
		system_components_t				_system_components			  = {};
		key_state_t						_key_states[256]			  = {};
		sid_t							_world_name					  = NULL_SID;
		sid_t							_requested_level_load		  = NULL_SID;
		f32								_elapsed_time				  = 0.0f;
		f32								_real_elapsed_time			  = 0.0f;
		u64								_tick_count					  = 0;
		f32								_time_scale					  = 1.0f;
		entity_id_t						_entity_head				  = 0;
		entity_id_t						_main_camera_entity			  = NULL_ENTITY_ID;
		u32								_play_resource_count		  = 0;
		u32								_active_component_query_count = 0;
		world_stats_debug_type_e		_stats_debug_type			  = world_stats_debug_type_e::none;
		environment_debug_view_e		_debug_view					  = environment_debug_view_e::none;
		bool							_wireframe					  = false;
		bool							_is_playing					  = false;
		bool							_camera_cut					  = false;
	};

}
