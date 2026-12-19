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

#include "core/math/vec3f.hpp"

namespace sfg
{
	/// <summary>
	/// Simulation parameters and memory pool sizing for <see cref="world_particle_simulation_t"/>.
	/// </summary>
	struct world_particle_simulation_config_t
	{
		/// <summary>World-space gravity vector applied to particles (units/s^2).</summary>
		vec3f_t gravity = {0.0f, -9.81f, 0.0f};

		/// <summary>Fixed simulation step duration in seconds (must be greater than zero).</summary>
		f32 fixed_step_seconds = 1.0f / 60.0f;

		/// <summary>Chunk allocator page size in bytes for particle state storage.</summary>
		u32 page_size = 512 * 1024;

		/// <summary>Maximum number of fixed simulation steps executed per tick to prevent spiral-of-death catch-up.</summary>
		u32 max_steps_per_tick = 4;

		/// <summary>Maximum number of fixed steps simulated when prewarming an emitter.</summary>
		u32 prewarm_max_steps = 240;
	};
}
