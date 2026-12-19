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

#include "core/data/span.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/quat.hpp"
#include "core/runtime/physics/physics_config.hpp"
#include "core/runtime/physics/physics_types.hpp"

namespace sfg
{
	class world_t;
	class world_debug_draw_t;

	/// <summary>Runtime kinematic/grounding state snapshot of a character controller entity.</summary>
	struct character_mover_state_t
	{
		vec3f_t		velocity			= vec3f_t::zero;
		vec3f_t		ground_normal		= vec3f_t::up;
		vec3f_t		ground_velocity		= vec3f_t::zero;
		entity_id_t ground_entity		= NULL_ENTITY_ID;
		u32			ground_sub_shape_id = 0;
		bool		is_grounded			= false;
	};

	/// <summary>Runtime transform, velocity, and sleep state snapshot of a simulated rigid body.</summary>
	struct physics_body_state_t
	{
		vec3f_t position		 = vec3f_t::zero;
		quat_t	rotation		 = quat_t::identity;
		vec3f_t linear_velocity	 = vec3f_t::zero;
		vec3f_t angular_velocity = vec3f_t::zero;
		bool	is_active		 = false;
	};

	struct ragdoll_def_t;

	/// <summary>
	/// Per-world Jolt Physics simulation owning rigid bodies, constraints, virtual characters, ragdolls, spatial queries, and contact events.
	/// Accessible from gameplay code via <see cref="world_t::get_physics_world"/>.
	/// </summary>
	class SFG_API physics_world_t final
	{
	public:
		physics_world_t();
		~physics_world_t();
		physics_world_t(const physics_world_t&)			   = delete;
		physics_world_t& operator=(const physics_world_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Initializes the Jolt PhysicsSystem bound to <paramref name="world"/> with <paramref name="config"/>.</summary>
		void init(world_t& world, const world_physics_config_t& config);

		/// <summary>[Engine Internal] Destroys all bodies, characters, ragdolls, and the underlying Jolt PhysicsSystem.</summary>
		void uninit();

		/// <summary>[Engine Internal] Removes all active bodies, constraints, characters, ragdolls, and contact events without destroying the Jolt system.</summary>
		void clear();

		/// <summary>[Engine Internal] Synchronizes ECS bodies/constraints, steps the simulation by <paramref name="delta_time"/> seconds, and writes simulated transforms back to the world.</summary>
		void tick(f32 delta_time);

		/// <summary>[Engine Internal] Draws active physics shapes, bodies, and constraints into <paramref name="debug_draw"/>.</summary>
		void draw_debug(world_debug_draw_t& debug_draw);

		// -----------------------------------------------------------------------------
		// bodies
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Flushes pending ECS physical/character/constraint component creations and removals into Jolt.</summary>
		void sync_body_create_destroy();

		/// <summary>[Engine Internal] Destroys any rigid body, character, constraint, or ragdoll associated with <paramref name="entity"/>.</summary>
		void destroy_entity(entity_id_t entity);

		/// <summary>[Engine Internal] Destroys the rigid body attached to <paramref name="entity"/> without destroying the entity itself.</summary>
		void destroy_body(entity_id_t entity);

		/// <summary>Sets the linear velocity (m/s) of the rigid body on <paramref name="entity"/> and wakes it. Returns false if <paramref name="entity"/> has no body.</summary>
		bool set_body_linear_velocity(entity_id_t entity, const vec3f_t& velocity);

		/// <summary>Sets the angular velocity (rad/s) of the rigid body on <paramref name="entity"/> and wakes it. Returns false if <paramref name="entity"/> has no non-static rigid body.</summary>
		bool set_body_angular_velocity(entity_id_t entity, const vec3f_t& velocity);

		/// <summary>Applies an instantaneous world-space linear impulse (kg*m/s) to the dynamic body on <paramref name="entity"/>. Returns false if not a dynamic body.</summary>
		bool add_body_impulse(entity_id_t entity, const vec3f_t& impulse);

		/// <summary>Wakes a sleeping rigid body on <paramref name="entity"/> so it participates in simulation.</summary>
		void wake_body(entity_id_t entity);

		/// <summary>Reads the current simulated transform, velocity, and active state of <paramref name="entity"/> into <paramref name="out_state"/>. Returns false if no body exists.</summary>
		bool get_body_state(entity_id_t entity, physics_body_state_t& out_state) const;

		/// <summary>Returns true if <paramref name="entity"/> currently has a live Jolt rigid body.</summary>
		bool is_body(entity_id_t entity) const;

		/// <summary>Spawns a simulated ragdoll for <paramref name="entity"/> from <paramref name="definition"/> initialized to its current skeletal pose. Returns false on failure.</summary>
		bool create_ragdoll(entity_id_t entity, const ragdoll_def_t& definition);

		/// <summary>Destroys any active ragdoll on <paramref name="entity"/>.</summary>
		void destroy_ragdoll(entity_id_t entity);

		/// <summary>Starts dragging ragdoll body part <paramref name="part_index"/> on <paramref name="entity"/> toward world-space <paramref name="position"/> (used by editor/preview tools).</summary>
		bool begin_ragdoll_drag(entity_id_t entity, u32 part_index, const vec3f_t& position);

		/// <summary>Updates the target world-space <paramref name="position"/> of the active ragdoll drag.</summary>
		bool update_ragdoll_drag(const vec3f_t& position);

		/// <summary>Ends any active ragdoll drag started by <see cref="begin_ragdoll_drag"/>.</summary>
		void end_ragdoll_drag();

		/// <summary>Returns the current world-space joint transforms of the active ragdoll on <paramref name="entity"/> (empty span if none).</summary>
		span_t<const mat4x3_t> get_ragdoll_joint_globals(entity_id_t entity) const;

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Returns true if <paramref name="ray"/> hits any collider matching <paramref name="filter"/>.</summary>
		bool raycast_any(const physics_raycast_t& ray, const physics_query_filter_t& filter = {}) const;

		/// <summary>Casts <paramref name="ray"/> against bodies matching <paramref name="filter"/> and writes the closest hit into <paramref name="out_hit"/>. Returns true on hit.</summary>
		bool raycast_closest(const physics_raycast_t& ray, physics_hit_t& out_hit, const physics_query_filter_t& filter = {}) const;

		/// <summary>Collects all hits along <paramref name="ray"/> matching <paramref name="filter"/> into <paramref name="out_hits"/> (sets <c>overflow</c> if truncated).</summary>
		physics_query_result_t raycast_all(const physics_raycast_t& ray, span_t<physics_hit_t> out_hits, const physics_query_filter_t& filter = {}) const;

		/// <summary>Casts a line segment <paramref name="line"/> and writes the closest hit matching <paramref name="filter"/> into <paramref name="out_hit"/>. Returns true on hit.</summary>
		bool linecast_closest(const physics_linecast_t& line, physics_hit_t& out_hit, const physics_query_filter_t& filter = {}) const;

		/// <summary>Performs closest-hit linecasts for every segment in <paramref name="lines"/>, writing one result per segment into <paramref name="out_hits"/> (<c>entity == NULL_ENTITY_ID</c> on miss).</summary>
		void linecast_closest_batch(span_t<const physics_linecast_t> lines, span_t<physics_hit_t> out_hits, const physics_query_filter_t& filter = {}) const;

		/// <summary>Returns true if sweeping <paramref name="sphere"/> intersects any collider matching <paramref name="filter"/>.</summary>
		bool spherecast_any(const physics_spherecast_t& sphere, const physics_query_filter_t& filter = {}) const;

		/// <summary>Sweeps <paramref name="sphere"/> against bodies matching <paramref name="filter"/> and writes the closest hit into <paramref name="out_hit"/>. Returns true on hit.</summary>
		bool spherecast_closest(const physics_spherecast_t& sphere, physics_hit_t& out_hit, const physics_query_filter_t& filter = {}) const;

		/// <summary>Collects all hits along sphere sweep <paramref name="sphere"/> matching <paramref name="filter"/> into <paramref name="out_hits"/>.</summary>
		physics_query_result_t spherecast_all(const physics_spherecast_t& sphere, span_t<physics_hit_t> out_hits, const physics_query_filter_t& filter = {}) const;

		// -----------------------------------------------------------------------------
		// character
		// -----------------------------------------------------------------------------

		/// <summary>Sets the desired horizontal/world velocity (m/s) of the virtual character controller on <paramref name="entity"/>.</summary>
		void set_character_velocity(entity_id_t entity, const vec3f_t& velocity);

		/// <summary>Adds <paramref name="velocity"/> (m/s) to the current velocity of the virtual character controller on <paramref name="entity"/>.</summary>
		void add_character_velocity(entity_id_t entity, const vec3f_t& velocity);

		/// <summary>Applies an upward jump velocity of <paramref name="speed"/> (m/s) to the character controller on <paramref name="entity"/>.</summary>
		void jump_character(entity_id_t entity, f32 speed);

		/// <summary>Instantly moves the virtual character controller on <paramref name="entity"/> to world-space <paramref name="position"/>.</summary>
		void teleport_character(entity_id_t entity, const vec3f_t& position);

		/// <summary>Reads the character controller's velocity and grounding state into <paramref name="out_state"/>. Returns false if <paramref name="entity"/> has no character controller.</summary>
		bool get_character_state(entity_id_t entity, character_mover_state_t& out_state) const;

		/// <summary>Returns true if <paramref name="entity"/> currently owns a live virtual character controller.</summary>
		bool is_character(entity_id_t entity) const;

		// -----------------------------------------------------------------------------
		// settings
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Replaces the runtime collision layer masks and active-layer bitmask.</summary>
		void update_collision_masks(const u64 masks[PHYSICS_COLLISION_LAYER_MAX], u64 active_layers);

		/// <summary>[Engine Internal] Updates the simulation frequency (Hz) and maximum substeps per tick.</summary>
		void update_step_settings(u32 physics_rate, u32 max_sub_steps);

		/// <summary>[Engine Internal] Toggles whether kinematic sensor bodies generate contacts against static and other kinematic bodies.</summary>
		void update_kinematic_sensors_collide_with_non_dynamic(bool enabled);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns all contact events generated during the most recent <see cref="tick"/>.</summary>
		span_t<const physics_contact_event_t> get_contact_events() const;

		/// <summary>Returns true if this physics world has been initialized with simulation enabled.</summary>
		inline bool is_init() const
		{
			return _impl != nullptr;
		}

	private:
		class impl_t;
		impl_t* _impl = nullptr;
	};
}
