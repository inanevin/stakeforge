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

namespace JPH
{
	class JobSystem;
	class PhysicsSystem;
}

namespace sfg
{
	class world_debug_draw_t;

	/// <summary>[Engine Internal] Process-wide Jolt Physics factory, job system, and debug renderer lifecycle managed by <see cref="engine_runtime_t"/>.</summary>
	class SFG_API physics_runtime_t final
	{
	public:
		physics_runtime_t() = delete;

		/// <summary>[Engine Internal] Initializes Jolt global allocator, type registry, and worker job system.</summary>
		static void init();

		/// <summary>[Engine Internal] Shuts down the Jolt job system and releases global Jolt type registrations.</summary>
		static void uninit();

		/// <summary>[Engine Internal] Returns the shared Jolt <c>JobSystem</c> used by all <see cref="physics_world_t"/> instances.</summary>
		static JPH::JobSystem& get_job_system();

		/// <summary>[Engine Internal] Renders Jolt bodies, shapes, and constraints of <paramref name="system"/> into <paramref name="debug_draw"/>.</summary>
		static void draw_debug(JPH::PhysicsSystem& system, world_debug_draw_t& debug_draw);
	};
}
