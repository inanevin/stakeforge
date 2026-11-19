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
	struct world_renderer_snapshot_timing_t
	{
		i64 last_fixed_step_us = 0; // sim boundary microseconds
		i64 fixed_step_us	   = 0; // zero no interp

		f32 calculate_alpha(i64 now_us) const
		{
			if (fixed_step_us == 0)
				return 1.0f;

			const f32 alpha = static_cast<f32>(static_cast<double>(now_us - last_fixed_step_us) / static_cast<double>(fixed_step_us));
			if (alpha < 0.0f)
				return 0.0f;
			if (alpha > 1.0f)
				return 1.0f;

			return alpha;
		}
	};
}
