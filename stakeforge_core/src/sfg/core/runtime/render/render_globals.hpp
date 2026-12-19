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

#include "core/gfx/common/gfx_constants.hpp"

namespace sfg
{
	class engine_runtime_t;

	/// <summary>Provides access to the engine's shared bindless graphics and compute root layouts initialized by <see cref="engine_runtime_t"/>.</summary>
	class SFG_API render_globals_t
	{
	public:
		/// <summary>Returns the global bindless graphics root layout handle (root constants + immutable samplers).</summary>
		static gfx_handle_t get_global_bind_layout()
		{
			return s_global_bind_layout;
		}

		/// <summary>Returns the global bindless compute root layout handle (root constants + compute immutable samplers).</summary>
		static gfx_handle_t get_global_compute_bind_layout()
		{
			return s_global_compute_bind_layout;
		}

	private:
		friend class engine_runtime_t;

		static gfx_handle_t s_global_bind_layout;
		static gfx_handle_t s_global_compute_bind_layout;
	};
}
