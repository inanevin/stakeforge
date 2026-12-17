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

#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"

namespace sfg
{
	class quat_t;
	class ostream_t;
	class istream_t;
	class mat4x4_t;

	/// <summary>
	/// Column-major 3x3 linear transform matrix (<c>m[col * 3 + row]</c>). Transforms column vectors on the right (<c>M * v</c>).
	/// </summary>
	class SFG_API mat3x3_t
	{
	public:
		f32 m[9];

		mat3x3_t() = default;

		mat3x3_t(f32 m00,
				 f32 m10,
				 f32 m20, // Col 0
				 f32 m01,
				 f32 m11,
				 f32 m21, // Col 1
				 f32 m02,
				 f32 m12,
				 f32 m22); // Col 2

		static const mat3x3_t identity;

		/// <summary>Builds a diagonal 3x3 scale matrix from <paramref name="s"/>.</summary>
		static mat3x3_t scale(const vec3f_t& s);

		/// <summary>Builds a 3x3 rotation matrix from unit quaternion <paramref name="q"/>.</summary>
		static mat3x3_t rotation(const quat_t& q);

		/// <summary>Builds a 3x3 basis matrix whose columns are <paramref name="x"/>, <paramref name="y"/>, and <paramref name="z"/>.</summary>
		static mat3x3_t from_axes(const vec3f_t& x, const vec3f_t& y, const vec3f_t& z);

		/// <summary>Returns a matrix with the absolute value of every element of <paramref name="A"/> (useful for OBB extent projection).</summary>
		static mat3x3_t abs(const mat3x3_t& A);

		/// <summary>Promotes this 3x3 matrix into the upper-left block of a 4x4 matrix with zero translation and <c>m33 = 1</c>.</summary>
		mat4x4_t to_matrix4x4() const;

		/// <summary>Returns the transpose of this matrix.</summary>
		mat3x3_t transposed() const;

		/// <summary>Returns the inverse of this matrix.</summary>
		mat3x3_t inversed() const;

		/// <summary>Returns the determinant of this matrix.</summary>
		f32 determinant() const;

		inline f32 operator[](int index) const
		{
			return m[index];
		}

		inline f32& operator[](int index)
		{
			return m[index];
		}

		/// <summary>Returns column <paramref name="i"/> (0..2) as a <see cref="vec3f_t"/>.</summary>
		inline vec3f_t get_column(int i) const
		{
			return vec3f_t(m[i * 3 + 0], m[i * 3 + 1], m[i * 3 + 2]);
		}

		/// <summary>Returns column <paramref name="i"/> (0..2) padded with <c>w = 0</c>.</summary>
		inline vec4f_t get_column_v4(int i) const
		{
			return vec4f_t(m[i * 3 + 0], m[i * 3 + 1], m[i * 3 + 2], 0);
		}

		/// <summary>Sets column <paramref name="i"/> (0..2) from <paramref name="c"/>.</summary>
		inline void set_column(int i, const vec3f_t& c)
		{
			m[i * 3 + 0] = c.x;
			m[i * 3 + 1] = c.y;
			m[i * 3 + 2] = c.z;
		}

		/// <summary>Returns row <paramref name="i"/> (0..2) as a <see cref="vec3f_t"/>.</summary>
		inline vec3f_t get_row(int i) const
		{
			return vec3f_t(m[0 * 3 + i], m[1 * 3 + i], m[2 * 3 + i]);
		}

		/// <summary>Sets row <paramref name="i"/> (0..2) from <paramref name="r"/>.</summary>
		inline void set_row(int i, const vec3f_t& r)
		{
			m[0 * 3 + i] = r.x;
			m[1 * 3 + i] = r.y;
			m[2 * 3 + i] = r.z;
		}

		inline vec3f_t operator*(const vec3f_t& v) const
		{
			return vec3f_t(m[0] * v.x + m[3] * v.y + m[6] * v.z, m[1] * v.x + m[4] * v.y + m[7] * v.z, m[2] * v.x + m[5] * v.y + m[8] * v.z);
		}

		inline mat3x3_t operator*(const mat3x3_t& other) const
		{
			mat3x3_t r;
			for (int i = 0; i < 3; ++i)
			{
				for (int j = 0; j < 3; ++j)
				{
					r.m[j * 3 + i] = m[0 * 3 + i] * other.m[j * 3 + 0] + m[1 * 3 + i] * other.m[j * 3 + 1] + m[2 * 3 + i] * other.m[j * 3 + 2];
				}
			}
			return r;
		}

		inline mat3x3_t operator*(f32 s) const
		{
			mat3x3_t r;
			for (int i = 0; i < 9; ++i)
				r.m[i] = m[i] * s;
			return r;
		}
		inline mat3x3_t& operator*=(f32 s)
		{
			for (int i = 0; i < 9; ++i)
				m[i] *= s;
			return *this;
		}

		// Utilities
		void serialize(ostream_t& stream) const;
		void deserialize(istream_t& stream);
	};
}
