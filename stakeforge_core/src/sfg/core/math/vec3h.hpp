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

#include "core/math/math_common.hpp"
#include "core/vendor/um/umHalf.h"

namespace sfg
{

	/// <summary>3D 16-bit half-precision floating-point vector for compact GPU/vertex storage.</summary>
	struct SFG_API vec3h_t
	{
		half x;
		half y;
		half z;

		static const vec3h_t zero;
		static const vec3h_t one;
		static const vec3h_t up;
		static const vec3h_t forward;
		static const vec3h_t right;
	};

}
