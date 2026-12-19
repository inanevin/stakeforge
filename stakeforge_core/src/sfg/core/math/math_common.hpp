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

#include <limits>

namespace sfg
{
	namespace math
	{
		/// <summary>Degrees-to-radians conversion multiplier (<c>pi / 180</c>).</summary>
#define DEG_2_RAD 0.0174533f

		/// <summary>Radians-to-degrees conversion multiplier (<c>180 / pi</c>).</summary>
#define RAD_2_DEG 57.2958f

#define MATH_PI		   3.1415926535897932f
#define MATH_TWO_PI	   6.28318530717959f
#define MATH_HALF_PI   1.57079632679f
#define MATH_R_PI	   0.31830988618f
#define MATH_R_TWO_PI  0.159154943091895f
#define MATH_R_HALF_PI 0.636619772367581f
#define MATH_E		   2.71828182845904523536f
#define MATH_R_LN_2	   1.44269504088896f

		/// <summary>Default floating-point comparison epsilon (<c>1e-5f</c>).</summary>
#define MATH_EPS 0.00001f

#define MATH_INF_F std::numeric_limits<f32>::infinity()
#define MATH_NAN   std::numeric_limits<f32>::quiet_NaN()

		/// <summary>Rounds <paramref name="sizeToAlign"/> up to the nearest multiple of power-of-two <paramref name="PowerOfTwo"/>.</summary>
#define ALIGN_SIZE_POW(sizeToAlign, PowerOfTwo) (((sizeToAlign) + (PowerOfTwo) - 1) & ~((PowerOfTwo) - 1))

		/// <summary>Rounds <paramref name="size"/> up to the nearest multiple of power-of-two <paramref name="alignment"/>.</summary>
#define ALIGN_UP(size, alignment) (((size) + (alignment) - 1) & ~((alignment) - 1))

#define SET_BIT(value, bit)	  ((value) | (1 << (bit)))
#define CHECK_BIT(value, bit) (((value) & (1 << (bit))) != 0)
#define UNSET_BIT(value, bit) ((value) & ~(1 << (bit)))

		/// <summary>Evaluates to <c>true</c> if <paramref name="value"/> is a non-zero power of two.</summary>
#define IS_POW(value) (((value) != 0) && (((value) & ((value) - 1)) == 0))

	}
}
