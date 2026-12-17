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

#include "core/common/type_id.hpp"

#include "core/common/size_definitions.hpp"

namespace sfg
{

	class istream_t;
	class ostream_t;

	/// <summary>2D 16-bit unsigned integer vector (commonly used for render/texture/window dimensions).</summary>
	struct SFG_API vec2u16_t
	{
	public:
		static vec2u16_t zero;
		static vec2u16_t one;

		/// <summary>Writes <c>x</c> and <c>y</c> to <paramref name="out"/>.</summary>
		void serialize(ostream_t& out) const;

		/// <summary>Reads <c>x</c> and <c>y</c> from <paramref name="in"/>.</summary>
		void deserialize(istream_t& in);

		inline bool operator==(const vec2u16_t& other) const
		{
			return x == other.x && y == other.y;
		}

		u16 x;
		u16 y;
	};

	SFG_DEFINE_TYPE_ID(vec2u16_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="vec2u16_t"/>.</summary>
	struct vec2u16_reflection_t
	{
		vec2u16_reflection_t();
	};

}
