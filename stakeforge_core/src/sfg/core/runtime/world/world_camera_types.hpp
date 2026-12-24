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

#include "core/memory/pool_handle.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	struct camera_override_tag_t;
	using camera_override_handle_t = pool_handle_t<u32, camera_override_tag_t>;

	/// <summary>None leaves the override registered but inactive. A cut selects the destination immediately.</summary>
	enum class camera_override_mode_e : u8
	{
		none,
		cut,
		blend,
	};

	/// <summary>Camera selection request. A null blend endpoint uses the current default camera.</summary>
	struct camera_override_t
	{
		entity_id_t from = NULL_ENTITY_ID;
		entity_id_t to	 = NULL_ENTITY_ID;

		/// <summary>Current and previous simulation weights in [0, 1], where 1 selects the destination.</summary>
		f32 alpha	   = 1.0f;
		f32 prev_alpha = 1.0f;

		/// <summary>Higher values win. Equal priorities prefer the lowest live pool slot.</summary>
		i16					   priority = 0;
		camera_override_mode_e mode		= camera_override_mode_e::none;
	};
}
