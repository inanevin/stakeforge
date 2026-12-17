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

namespace sfg
{
	class vec2u_t;

	/// <summary>2D 32-bit signed integer vector.</summary>
	struct SFG_API vec2i_t
	{
		static vec2i_t zero;
		static vec2i_t one;

		/// <summary>Clamps each component of <paramref name="v"/> independently between <paramref name="min"/> and <paramref name="max"/>.</summary>
		static vec2i_t clamp(const vec2i_t& v, const vec2i_t& min, const vec2i_t& max);

		vec2i_t operator-(const vec2i_t& other) const
		{
			return {x - other.x, y - other.y};
		}

		vec2i_t operator+(const vec2i_t& other) const
		{
			return {x + other.x, y + other.y};
		}

		i32 x;
		i32 y;
	};

}
