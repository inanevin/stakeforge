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

#include "core/math/math_common.hpp"
#include "core/common/size_definitions.hpp"

#undef min
#undef max

namespace sfg
{
	class istream_t;
	class ostream_t;

	struct vec2u16_t;

	/// <summary>
	/// 2D single-precision floating-point vector.
	/// Note: <c>operator==</c> performs an epsilon-based comparison via <see cref="equals"/>.
	/// </summary>
	struct SFG_API vec2f_t
	{
		f32 x;
		f32 y;

		static vec2f_t zero;
		static vec2f_t one;

		/// <summary>Clamps each component of <paramref name="vector_t"/> independently between <paramref name="min"/> and <paramref name="max"/>.</summary>
		static vec2f_t clamp(const vec2f_t& vector_t, const vec2f_t& min, const vec2f_t& max);

		/// <summary>Returns <paramref name="vector_t"/> with its length clamped to at most <paramref name="max_length"/>.</summary>
		static vec2f_t clamp_magnitude(const vec2f_t& vector_t, f32 max_length);

		/// <summary>Returns component-wise absolute values.</summary>
		static vec2f_t abs(const vec2f_t& vector_t);

		/// <summary>Returns component-wise minimum of <paramref name="a"/> and <paramref name="b"/>.</summary>
		static vec2f_t min(const vec2f_t& a, const vec2f_t& b);

		/// <summary>Returns component-wise maximum of <paramref name="a"/> and <paramref name="b"/>.</summary>
		static vec2f_t max(const vec2f_t& a, const vec2f_t& b);

		/// <summary>Returns the 2D dot product of <paramref name="a"/> and <paramref name="b"/>.</summary>
		static f32 dot(const vec2f_t& a, const vec2f_t& b);

		/// <summary>Returns Euclidean distance between <paramref name="a"/> and <paramref name="b"/>.</summary>
		static f32 distance(const vec2f_t& a, const vec2f_t& b);

		/// <summary>Returns the squared shortest distance from <paramref name="point"/> to the finite line segment <c>[a, b]</c>.</summary>
		static f32 distance_sqr_to_segment(const vec2f_t& point, const vec2f_t& a, const vec2f_t& b);

		/// <summary>Computes the unsigned angle between <paramref name="a"/> and <paramref name="b"/> in degrees (returns 0 if either vector has zero length).</summary>
		static f32 angle(const vec2f_t& a, const vec2f_t& b);

		/// <summary>Returns a unit-length copy of this vector, or <see cref="zero"/> if its magnitude is &lt;= <c>MATH_EPS</c>.</summary>
		vec2f_t normalized() const;

		/// <summary>Returns <c>true</c> if both components differ by less than <paramref name="epsilon"/>.</summary>
		bool equals(const vec2f_t& other, f32 epsilon = MATH_EPS) const;

		/// <summary>Returns <c>true</c> if both components have absolute value less than <paramref name="epsilon"/>.</summary>
		bool is_zero(f32 epsilon = MATH_EPS) const;

		/// <summary>Returns the 2D Euclidean length.</summary>
		f32 magnitude() const;

		/// <summary>Returns the squared 2D Euclidean length.</summary>
		f32 magnitude_sqr() const;

		/// <summary>Writes <c>x, y</c> to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads <c>x, y</c> from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);

		inline vec2f_t operator+(const vec2f_t& other) const
		{
			return {x + other.x, y + other.y};
		}
		inline vec2f_t operator-(const vec2f_t& other) const
		{
			return {x - other.x, y - other.y};
		}
		inline vec2f_t operator*(const vec2f_t& other) const
		{
			return {x * other.x, y * other.y};
		}
		inline vec2f_t operator/(const vec2f_t& other) const
		{
			return {x / other.x, y / other.y};
		}
		inline vec2f_t operator*(f32 scalar) const
		{
			return {x * scalar, y * scalar};
		}

		inline vec2f_t operator/(f32 scalar) const
		{
			return {x / scalar, y / scalar};
		}

		inline vec2f_t& operator+=(const vec2f_t& other)
		{
			x += other.x;
			y += other.y;
			return *this;
		}

		inline vec2f_t& operator-=(const vec2f_t& other)
		{
			x -= other.x;
			y -= other.y;
			return *this;
		}

		inline vec2f_t& operator*=(f32 scalar)
		{
			x *= scalar;
			y *= scalar;
			return *this;
		}

		inline vec2f_t& operator/=(f32 scalar)
		{
			x /= scalar;
			y /= scalar;

			return *this;
		}

		inline bool operator==(const vec2f_t& other) const
		{
			return equals(other);
		}
		inline bool operator!=(const vec2f_t& other) const
		{
			return !(*this == other);
		}
	};

	SFG_DEFINE_TYPE_ID(vec2f_t);

	struct vec2f_reflection_t
	{
		vec2f_reflection_t();
	};

}
