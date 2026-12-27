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

#include "core/runtime/world/world_particle_simulation_config.hpp"
#include "core/math/aabb.hpp"
#include "core/math/color.hpp"
#include "core/memory/chunk_allocator.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	class world_t;
	struct component_particle_emitter_t;
	struct component_system_particle_emitter_t;
	struct component_system_transform_t;

	/// <summary>
	/// [Engine Internal] Runtime simulation state for a single live CPU particle.
	/// </summary>
	struct particle_state_t
	{
		color_t start_color		  = color_t::white;
		vec3f_t position		  = vec3f_t::zero;
		vec3f_t previous_position = vec3f_t::zero;
		vec3f_t velocity		  = vec3f_t::zero;
		f32		age				  = 0.0f;
		f32		lifetime		  = 1.0f;
		f32		start_size		  = 1.0f;
		f32		rotation		  = 0.0f;
		f32		angular_velocity  = 0.0f;
		u32		random			  = 0;
	};

	/// <summary>
	/// Fixed-timestep CPU particle simulation and playback controller for all <see cref="component_particle_emitter_t"/> entities in a <see cref="world_t"/>.
	/// </summary>
	class SFG_API world_particle_simulation_t final
	{
	public:
		world_particle_simulation_t()											   = default;
		~world_particle_simulation_t()											   = default;
		world_particle_simulation_t(const world_particle_simulation_t&)			   = delete;
		world_particle_simulation_t& operator=(const world_particle_simulation_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Binds this simulation to <paramref name="world"/> and initializes its particle chunk pool using <paramref name="config"/>.</summary>
		void init(world_t& world, const world_particle_simulation_config_t& config);

		/// <summary>[Engine Internal] Releases all emitter allocations and particle pool pages.</summary>
		void uninit();

		/// <summary>[Engine Internal] Clears all system particle emitter state and resets the particle pool.</summary>
		void clear();

		/// <summary>[Engine Internal] Resets emitters when entering play mode.</summary>
		void begin_play();

		/// <summary>[Engine Internal] Resets emitters when exiting play mode.</summary>
		void end_play();

		/// <summary>[Engine Internal] Releases any particle buffer allocated for <paramref name="entity"/>.</summary>
		void destroy_entity(entity_id_t entity);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Advances active particle emitters using fixed-timestep accumulation and refreshes emitter bounds.</summary>
		/// <param name="delta_time">Elapsed frame time in seconds.</param>
		void tick(f32 delta_time);

		/// <summary>Starts or resumes emission on <paramref name="entity"/>.</summary>
		void play(entity_id_t entity);

		/// <summary>Stops emission on <paramref name="entity"/>.</summary>
		/// <param name="clear_particles">If <c>true</c>, immediately kills all live particles; otherwise lets existing particles finish their lifetime.</param>
		void stop(entity_id_t entity, bool clear_particles);

		/// <summary>Resets and restarts the particle emitter on <paramref name="entity"/> from elapsed time zero.</summary>
		/// <param name="burst_count">Overrides the first burst only. Zero uses the emitter setting.</param>
		void restart(entity_id_t entity, u32 burst_count = 0);

		/// <summary>Freezes or resumes emission and live particles without changing the emission state.</summary>
		void set_paused(entity_id_t entity, bool paused);

		/// <summary>Replays from restart at the current transform and pauses on the nearest fixed step. Time must be nonnegative and is in seconds.</summary>
		void seek(entity_id_t entity, f32 time_seconds);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Returns the current world-space bounding box of live particles for <paramref name="entity"/>, or <c>nullptr</c> if the entity has no active emitter runtime.</summary>
		const aabb_t* find_bounds(entity_id_t entity) const;

		/// <summary>Duration of one particle simulation step in seconds.</summary>
		inline f32 get_fixed_step_seconds() const
		{
			return _config.fixed_step_seconds;
		}

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Returns the backing chunk allocator storing per-emitter <see cref="particle_state_t"/> arrays.</summary>
		inline const chunk_allocator_t& get_memory() const
		{
			return _particles;
		}

	private:
		void	alloc_for_entity(entity_id_t entity);
		void	dealloc_for_entity(entity_id_t entity);
		void	reset_emitter(component_system_particle_emitter_t& system, const component_particle_emitter_t& emitter, const component_system_transform_t& transform);
		void	reset_emitters();
		void	sync_emitters();
		void	simulate_step(f32 delta_time);
		void	simulate_emitter(component_system_particle_emitter_t& system, const component_particle_emitter_t& emitter, const component_system_transform_t& transform, f32 delta_time);
		void	emit_particles(component_system_particle_emitter_t& system, const component_particle_emitter_t& emitter, const component_system_transform_t& transform, u32 count);
		void	update_bounds(component_system_particle_emitter_t& system, const component_particle_emitter_t& emitter, const component_system_transform_t& transform);
		vec3f_t random_spawn_position(u32& random_state, const component_particle_emitter_t& emitter) const;

	private:
		chunk_allocator_t				   _particles		  = {};
		world_t*						   _world			  = nullptr;
		world_particle_simulation_config_t _config			  = {};
		f32								   _fixed_accumulator = 0.0f;
		u32								   _world_seed		  = 0;
	};
}
