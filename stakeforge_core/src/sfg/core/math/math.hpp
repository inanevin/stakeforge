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
#include <cmath>
#include <type_traits>

#undef min
#undef max

namespace sfg
{
	/// <summary>
	/// Scalar math helpers, angle conversions, interpolation, and bit/power utilities.
	/// Trigonometric functions (<see cref="sin"/>, <see cref="cos"/>, <see cref="tan"/>, <see cref="acos"/>) take and return radians.
	/// </summary>
	namespace math
	{
		/// <summary>Returns <c>floor(log2(val))</c> for a positive unsigned integer.</summary>
		SFG_API unsigned int floor_log2(unsigned int val);

		/// <summary>Fast approximate <c>pow(base, exponent)</c> using IEEE-754 bit manipulation.</summary>
		SFG_API double fast_pow(double base, double exponent);

		/// <summary>Returns <c>true</c> if <paramref name="val"/> is IEEE-754 NaN.</summary>
		template <typename T> inline bool is_nan(T val)
		{
			return std::isnan(val);
		}

		/// <summary>Returns a value with the magnitude of <paramref name="number"/> and the sign of <paramref name="sign"/>.</summary>
		template <typename T> inline T copysign(T number, T sign)
		{
			return std::copysign(number, sign);
		}

		/// <summary>Rounds <paramref name="val"/> to the nearest integral value (halfway cases away from zero).</summary>
		template <typename T> inline T round(T val)
		{
			return std::round(val);
		}

		/// <summary>Rounds <paramref name="val"/> to the nearest integer via <c>std::lround</c>.</summary>
		template <typename T> inline T lround(T val)
		{
			return std::lround(val);
		}

		/// <summary>Returns the smallest integral value not less than <paramref name="val"/>.</summary>
		template <typename T> inline T ceil(T val)
		{
			return std::ceil(val);
		}

		/// <summary>Returns the largest integral value not greater than <paramref name="val"/>.</summary>
		template <typename T> inline T floor(T val)
		{
			return std::floor(val);
		}

		/// <summary>Returns the principal arc cosine of <paramref name="val"/> in radians (<c>[0, pi]</c>).</summary>
		template <typename T> inline T acos(T val)
		{
			return std::acos(val);
		}

		/// <summary>Clamps <paramref name="value"/> to the inclusive range <c>[min_val, max_val]</c>.</summary>
		template <typename T> inline T clamp(T value, T min_val, T max_val)
		{
			if constexpr (std::is_floating_point_v<T>)
				return std::fmax(min_val, std::fmin(value, max_val));
			else
				return value < min_val ? min_val : (value > max_val ? max_val : value);
		}

		/// <summary>Returns the greater of <paramref name="a"/> and <paramref name="b"/>.</summary>
		template <typename T> inline T max(T a, T b)
		{
			if constexpr (std::is_floating_point_v<T>)
				return std::fmax(a, b);
			else
				return a > b ? a : b;
		}

		/// <summary>Returns the lesser of <paramref name="a"/> and <paramref name="b"/>.</summary>
		template <typename T> inline T min(T a, T b)
		{
			if constexpr (std::is_floating_point_v<T>)
				return std::fmin(a, b);
			else
				return a < b ? a : b;
		}

		/// <summary>Returns the absolute value of <paramref name="value"/>.</summary>
		template <typename T> inline T abs(T value)
		{
			if constexpr (std::is_floating_point_v<T>)
				return std::fabs(value);
			else if constexpr (std::is_unsigned_v<T>)
				return value;
			else
				return value < T(0) ? -value : value;
		}

		/// <summary>Raises <paramref name="base"/> to the power of <paramref name="exponent"/>.</summary>
		template <typename T> inline T pow(T base, T exponent)
		{
			return std::pow(base, exponent);
		}

		/// <summary>Converts an angle in degrees to radians.</summary>
		template <typename T> inline T degrees_to_radians(T degrees)
		{
			return degrees * DEG_2_RAD;
		}

		/// <summary>Converts an angle in radians to degrees.</summary>
		template <typename T> inline T radians_to_degrees(T radians)
		{
			return radians * RAD_2_DEG;
		}

		/// <summary>Returns <c>true</c> if <c>|a - b| &lt; epsilon</c>.</summary>
		template <typename T> inline bool almost_equal(T a, T b, T epsilon = MATH_EPS)
		{
			return abs(a - b) < epsilon;
		}

		/// <summary>Returns <c>-1</c> for negative values, <c>0</c> for zero, and <c>+1</c> for positive values.</summary>
		template <typename T> inline int sign(T value)
		{
			return (T(0) < value) - (value < T(0));
		}

		/// <summary>Linearly interpolates from <paramref name="a"/> to <paramref name="b"/> by <paramref name="t"/> (unclamped).</summary>
		template <typename T> inline T lerp(T a, T b, T t)
		{
			return a + t * (b - a);
		}

		/// <summary>Returns the normalized interpolation factor of <paramref name="value"/> within <c>[a, b]</c>, or <c>0</c> when <c>|b - a| &lt; MATH_EPS</c>.</summary>
		template <typename T> inline T inverse_lerp(T a, T b, T value)
		{
			if (std::fabs(b - a) < MATH_EPS)
				return T(0);
			return (value - a) / (b - a);
		}

		/// <summary>Linearly remaps <paramref name="value"/> from input range <c>[in_min, in_max]</c> to <c>[out_min, out_max]</c> (returns <paramref name="out_min"/> if input range is degenerate).</summary>
		template <typename T> inline T remap(T value, T in_min, T in_max, T out_min, T out_max)
		{
			if (std::fabs(in_max - in_min) < MATH_EPS)
				return out_min;
			T normalized_value = (value - in_min) / (in_max - in_min);
			return out_min + normalized_value * (out_max - out_min);
		}

		/// <summary>Returns the floating-point remainder of <paramref name="value"/> divided by <paramref name="mod"/>.</summary>
		inline f32 fmodf(f32 value, f32 mod)
		{
			return std::fmodf(value, mod);
		}

		/// <summary>Splits <paramref name="value"/> into its fractional part (returned) and integral part (written to <paramref name="integral_part"/>).</summary>
		inline f32 modf(f32 value, f32* integral_part)
		{
			return std::modf(value, integral_part);
		}

		/// <summary>Splits <paramref name="value"/> into its fractional part (returned) and integral part (written to <paramref name="integral_part"/>).</summary>
		inline double modf(double value, double* integral_part)
		{
			return std::modf(value, integral_part);
		}

		/// <summary>Returns the cosine of <paramref name="angle_rad"/> (in radians).</summary>
		inline f32 cos(f32 angle_rad)
		{
			return std::cos(angle_rad);
		}

		/// <summary>Returns the cosine of <paramref name="angle_rad"/> (in radians).</summary>
		inline double cos(double angle_rad)
		{
			return std::cos(angle_rad);
		}

		/// <summary>Returns the sine of <paramref name="angle_rad"/> (in radians).</summary>
		inline f32 sin(f32 angle_rad)
		{
			return std::sin(angle_rad);
		}

		/// <summary>Returns the sine of <paramref name="angle_rad"/> (in radians).</summary>
		inline double sin(double angle_rad)
		{
			return std::sin(angle_rad);
		}

		/// <summary>Rounds <paramref name="value"/> to the nearest integral value.</summary>
		inline f32 round(f32 value)
		{
			return std::round(value);
		}

		/// <summary>Rounds <paramref name="value"/> to the nearest integral value.</summary>
		inline double round(double value)
		{
			return std::round(value);
		}

		/// <summary>Returns the square root of <paramref name="value"/>.</summary>
		inline f32 sqrt(f32 value)
		{
			return std::sqrtf(value);
		}

		/// <summary>Returns the tangent of <paramref name="value"/> (in radians).</summary>
		inline f32 tan(f32 value)
		{
			return std::tanf(value);
		}
	}
}
