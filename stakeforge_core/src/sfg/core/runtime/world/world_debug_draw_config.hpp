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

#include "core/common/size_definitions.hpp"

namespace sfg
{
	/// <summary>
	/// Per-frame capacity budgets for <see cref="world_debug_draw_t"/> geometry, text, and texture commands.
	/// </summary>
	/// <remarks>Setting a vertex/index pair (or all text budgets) to <c>0</c> disables that primitive category.</remarks>
	struct world_debug_draw_config_t
	{
		u32 line_vertex_max_count	  = 0;
		u32 line_index_max_count	  = 0;
		u32 triangle_vertex_max_count = 0;
		u32 triangle_index_max_count  = 0;
		u32 text_command_max_count	  = 0;
		u32 text_budget_bytes		  = 0;
		u32 text_vertex_max_count	  = 0;
		u32 text_index_max_count	  = 0;
		u32 texture_max_count		  = 0;
	};
}
