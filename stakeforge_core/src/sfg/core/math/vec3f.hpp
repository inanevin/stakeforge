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

	/// <summary>
	/// 3D single-precision floating-point vector.
	/// Stakeforge uses a right-handed coordinate system with <c>right = (+1, 0, 0)</c>, <c>up = (0, +1, 0)</c>, and <c>forward = (0, 0, -1)</c>.
	/// Note: <c>operator==</c> performs an epsilon-based comparison via <see cref="equals"/>.
	/// </summary>
	struct SFG_API vec3f_t
	{
		f32 x;
		f32 y;
		f32 z;

		static const vec3f_t zero;
		static const vec3f_t one;
		static const vec3f_t up;
		static const vec3f_t forward;
		static const vec3f_t right;

		/// <summary>Clamps each component of <paramref name="vector_t"/> independently between <paramref name="min"/> and <paramref name="max"/>.</summary>
		static vec3f_t clamp(const vec3f_t& vector_t, const vec3f_t& min, const vec3f_t& max);

		/// <summary>Returns the right-handed cross product <c>a x b</c>.</summary>
		static vec3f_t cross(const vec3f_t& a, const vec3f_t& b);

		/// <summary>Returns component-wise absolute values.</summary>
		static vec3f_t abs(const vec3f_t& vector_t);

		/// <summary>Returns component-wise minimum of <paramref name="a"/> and <paramref name="b"/>.</summary>
		static vec3f_t min(const vec3f_t& a, const vec3f_t& b);

		/// <summary>Returns component-wise maximum of <paramref name="a"/> and <paramref name="b"/>.</summary>
		static vec3f_t max(const vec3f_t& a, const vec3f_t& b);

		/// <summary>Linearly interpolates from <paramref name="a"/> to <paramref name="b"/> by <paramref name="t"/>.</summary>
		static vec3f_t lerp(const vec3f_t& a, const vec3f_t& b, f32 t);

		/// <summary>Returns the 3D dot product of <paramref name="a"/> and <paramref name="b"/>.</summary>
		static f32 dot(const vec3f_t& a, const vec3f_t& b);

		/// <summary>Returns Euclidean distance between <paramref name="a"/> and <paramref name="b"/>.</summary>
		static f32 distance(const vec3f_t& a, const vec3f_t& b);

		/// <summary>Returns squared Euclidean distance between <paramref name="a"/> and <paramref name="b"/>.</summary>
		static f32 distance_sqr(const vec3f_t& a, const vec3f_t& b);

		/// <summary>Projects this vector onto unit-length normal <paramref name="on_normal"/>.</summary>
		vec3f_t project(const vec3f_t& on_normal) const;

		/// <summary>Rotates this vector around <paramref name="axis"/> by <paramref name="angle_degrees"/>.</summary>
		vec3f_t rotate(const vec3f_t& axis, f32 angle_degrees) const;

		/// <summary>Reflects this incident vector across unit-length normal <paramref name="in_normal"/>.</summary>
		vec3f_t reflect(const vec3f_t& in_normal) const;

		/// <summary>Returns <c>true</c> if all components differ by less than <paramref name="epsilon"/>.</summary>
		bool equals(const vec3f_t& other, f32 epsilon = MATH_EPS) const;

		/// <summary>Returns <c>true</c> if all components have absolute value less than <paramref name="epsilon"/>.</summary>
		bool is_zero(f32 epsilon = MATH_EPS) const;

		/// <summary>Returns the 3D Euclidean length.</summary>
		f32 magnitude() const;

		/// <summary>Returns the squared 3D Euclidean length.</summary>
		f32 magnitude_sqr() const;

		/// <summary>Writes <c>x, y, z</c> to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads <c>x, y, z</c> from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);

		/// <summary>Returns a unit-length copy of this vector, or <see cref="zero"/> if its magnitude is &lt;= <c>MATH_EPS</c>.</summary>
		inline vec3f_t normalized() const
		{
			f32 mag = magnitude();
			if (mag > MATH_EPS)
			{
				return {x / mag, y / mag, z / mag};
			}
			return vec3f_t::zero;
		}

		/// <summary>Normalizes this vector in place, or sets it to zero if its magnitude is &lt;= <c>MATH_EPS</c>.</summary>
		inline void normalize()
		{
			f32 mag = magnitude();
			if (mag > MATH_EPS)
			{
				x /= mag;
				y /= mag;
				z /= mag;
			}
			else
				x = y = z = 0.0f;
		}

		inline vec3f_t operator+(const vec3f_t& other) const
		{
			return {x + other.x, y + other.y, z + other.z};
		}
		inline vec3f_t operator-(const vec3f_t& other) const
		{
			return {x - other.x, y - other.y, z - other.z};
		}
		inline vec3f_t operator*(f32 scalar) const
		{
			return {x * scalar, y * scalar, z * scalar};
		}
		inline vec3f_t operator/(f32 scalar) const
		{
			return {x / scalar, y / scalar, z / scalar};
		}

		inline vec3f_t operator*(const vec3f_t& other) const
		{
			return {x * other.x, y * other.y, z * other.z};
		}

		inline vec3f_t operator-() const
		{
			return {-x, -y, -z};
		}

		inline vec3f_t& operator+=(const vec3f_t& other)
		{
			x += other.x;
			y += other.y;
			z += other.z;
			return *this;
		}
		inline vec3f_t& operator-=(const vec3f_t& other)
		{
			x -= other.x;
			y -= other.y;
			z -= other.z;
			return *this;
		}
		inline vec3f_t& operator*=(f32 scalar)
		{
			x *= scalar;
			y *= scalar;
			z *= scalar;
			return *this;
		}
		inline vec3f_t& operator/=(f32 scalar)
		{
			x /= scalar;
			y /= scalar;
			z /= scalar;

			return *this;
		}

		inline bool operator==(const vec3f_t& other) const
		{
			return equals(other);
		}
		inline bool operator!=(const vec3f_t& other) const
		{
			return !equals(other);
		}
	};

	inline vec3f_t operator*(f32 scalar, const vec3f_t& vector_t)
	{
		return vector_t * scalar;
	}

	SFG_DEFINE_TYPE_ID(vec3f_t);

	struct vec3f_reflection_t
	{
		vec3f_reflection_t();
	};

}
