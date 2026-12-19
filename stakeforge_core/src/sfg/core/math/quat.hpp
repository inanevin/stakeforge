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

#include "core/math/vec3f.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>
	/// Unit quaternion <c>(x, y, z, w)</c> representing a 3D rotation in Stakeforge's right-handed coordinate system (<c>-Z</c> forward, <c>+Y</c> up, <c>+X</c> right).
	/// Euler and angle-axis helpers use degrees; composition <c>a * b</c> applies <c>b</c> then <c>a</c>.
	/// </summary>
	class SFG_API quat_t
	{
	public:
		f32 x = 0.0f;
		f32 y = 0.0f;
		f32 z = 0.0f;
		f32 w = 1.0f;

		quat_t() = default;
		quat_t(f32 _x, f32 _y, f32 _z, f32 _w) : x(_x), y(_y), z(_z), w(_w)
		{
		}

		static const quat_t identity;

		/// <summary>Returns this rotation's local right axis (<c>*this * vec3f_t::right</c>).</summary>
		vec3f_t get_right() const;

		/// <summary>Returns this rotation's local up axis (<c>*this * vec3f_t::up</c>).</summary>
		vec3f_t get_up() const;

		/// <summary>Returns this rotation's local forward axis (<c>*this * vec3f_t::forward</c>).</summary>
		vec3f_t get_forward() const;

		/// <summary>Returns the conjugate <c>(-x, -y, -z, w)</c>, equal to the inverse for unit quaternions.</summary>
		quat_t conjugate() const;

		/// <summary>Returns the multiplicative inverse of this quaternion.</summary>
		quat_t inverse() const;

		/// <summary>Returns a unit-length copy of this quaternion.</summary>
		quat_t normalized() const;

		/// <summary>Returns the 4D dot product between this quaternion and <paramref name="other"/>.</summary>
		f32 dot(const quat_t& other) const;

		/// <summary>Returns the quaternion norm (length).</summary>
		f32 magnitude() const;

		/// <summary>Returns the squared quaternion norm.</summary>
		f32 sqr_magnitude() const;

		/// <summary>Normalizes this quaternion to unit length in place.</summary>
		void normalize();

		/// <summary>Returns <c>true</c> if all four components differ by less than <paramref name="epsilon"/>.</summary>
		bool equals(const quat_t& other, f32 epsilon = MATH_EPS) const;

		/// <summary>Writes <c>x, y, z, w</c> to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads <c>x, y, z, w</c> from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);

		/// <summary>Constructs a quaternion from Euler angles in degrees applied in Z-Y-X order (<c>Q_z * Q_y * Q_x</c>: pitch=X, yaw=Y, roll=Z).</summary>
		static quat_t from_euler(f32 pitch_degrees, f32 yaw_degrees, f32 roll_degrees);

		/// <summary>Extracts Euler angles <c>(pitch_x, yaw_y, roll_z)</c> in degrees matching <see cref="from_euler"/>'s Z-Y-X convention.</summary>
		static vec3f_t to_euler(const quat_t& q);

		/// <summary>Constructs a rotation of <paramref name="angle_degrees"/> around <paramref name="axis"/> (normalized internally).</summary>
		static quat_t angle_axis(f32 angle_degrees, const vec3f_t& axis);

		/// <summary>Shortest-path normalized linear interpolation (nlerp) between <paramref name="a"/> and <paramref name="b"/>.</summary>
		static quat_t lerp(const quat_t& a, const quat_t& b, f32 t);

		/// <summary>Shortest-path spherical linear interpolation between unit quaternions <paramref name="a"/> and <paramref name="b"/>.</summary>
		static quat_t slerp(const quat_t& a, const quat_t& b, f32 t);

		/// <summary>Builds a right-handed orientation looking from <paramref name="source_point"/> toward <paramref name="target_point"/> (<c>-Z</c> forward) with <paramref name="up_vector"/> reference.</summary>
		static quat_t look_at(const vec3f_t& source_point, const vec3f_t& target_point, const vec3f_t& up_vector);

		/// <summary>Extracts a rotation quaternion from a 9-float column-major 3x3 rotation matrix.</summary>
		static quat_t from_rotation_matrix3x3(const f32 R_m[9]);

		inline bool is_identity(f32 epsilon = MATH_EPS) const
		{
			return equals(identity, epsilon);
		}

		inline quat_t operator+(const quat_t& other) const
		{
			return quat_t(x + other.x, y + other.y, z + other.z, w + other.w);
		}

		inline quat_t operator-(const quat_t& other) const
		{
			return quat_t(x - other.x, y - other.y, z - other.z, w - other.w);
		}

		inline quat_t operator*(const quat_t& other) const
		{
			return quat_t(w * other.x + x * other.w + y * other.z - z * other.y, w * other.y + y * other.w + z * other.x - x * other.z, w * other.z + z * other.w + x * other.y - y * other.x, w * other.w - x * other.x - y * other.y - z * other.z);
		}

		inline vec3f_t operator*(const vec3f_t& v) const
		{
			quat_t p(v.x, v.y, v.z, 0.0f);
			quat_t q_inv	 = this->conjugate();
			quat_t rotated_p = (*this) * p * q_inv;
			return vec3f_t(rotated_p.x, rotated_p.y, rotated_p.z);
		}

		inline quat_t operator*(f32 scalar) const
		{
			return quat_t(x * scalar, y * scalar, z * scalar, w * scalar);
		}

		quat_t operator/(f32 scalar) const;

		inline quat_t operator-() const
		{
			return quat_t(-x, -y, -z, -w);
		}

		inline quat_t& operator*=(const quat_t& other)
		{
			*this = (*this) * other;
			return *this;
		}

		inline quat_t& operator*=(f32 scalar)
		{
			x *= scalar;
			y *= scalar;
			z *= scalar;
			w *= scalar;
			return *this;
		}

		quat_t& operator/=(f32 scalar);

		inline bool operator==(const quat_t& other) const
		{
			return equals(other);
		}
		inline bool operator!=(const quat_t& other) const
		{
			return !equals(other);
		}
	};

	inline quat_t operator*(f32 scalar, const quat_t& q)
	{
		return q * scalar;
	}

	SFG_DEFINE_TYPE_ID(quat_t);

	struct quat_reflection_t
	{
		quat_reflection_t();
	};

}
