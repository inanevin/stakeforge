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
#include "core/math/vec4f.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>
	/// Four-channel floating-point RGBA color stored as <c>(x=r, y=g, z=b, w=a)</c> in normalized <c>[0, 1]</c> range (HDR values &gt; 1 supported).
	/// </summary>
	class SFG_API color_t
	{

	public:
		color_t(f32 rv = 1.0f, f32 gv = 1.0f, f32 bv = 1.0f, f32 av = 1.0f) : x(rv), y(gv), z(bv), w(av) {};

		/// <summary>Constructs a normalized <c>[0, 1]</c> color from 0..255 channel values.</summary>
		static color_t from255(f32 r, f32 g, f32 b, f32 a);

		/// <summary>Returns this color as a <see cref="vec4f_t"/> <c>(r, g, b, a)</c>.</summary>
		vec4f_t to_vector() const;

		/// <summary>Rounds each RGBA channel to the nearest integer in place.</summary>
		void round();

		/// <summary>Returns <c>true</c> if all four channels differ by less than <paramref name="epsilon"/>.</summary>
		bool equals(const color_t& other, f32 epsilon = MATH_EPS) const;

		/// <summary>Writes <c>r, g, b, a</c> to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads <c>r, g, b, a</c> from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);

		bool operator!=(const color_t& rhs) const
		{
			return !equals(rhs);
		}

		bool operator==(const color_t& rhs) const
		{
			return equals(rhs);
		}

		color_t operator*(const f32& rhs) const
		{
			return color_t(x * rhs, y * rhs, z * rhs, w * rhs);
		}

		color_t operator+(const color_t& rhs) const
		{
			return color_t(x + rhs.x, y + rhs.y, z + rhs.z, w + rhs.w);
		}

		color_t operator/(f32 v) const
		{
			return color_t(x / v, y / v, z / v, w / v);
		}

		color_t& operator/=(f32 v)
		{
			x /= v;
			y /= v;
			z /= v;
			w /= v;
			return *this;
		}

		color_t& operator*=(f32 v)
		{
			x *= v;
			y *= v;
			z *= v;
			w *= v;
			return *this;
		}

		f32& operator[](unsigned int i)
		{
			return (&x)[i];
		}

		static const color_t red;
		static const color_t green;
		static const color_t light_blue;
		static const color_t blue;
		static const color_t dark_blue;
		static const color_t cyan;
		static const color_t yellow;
		static const color_t black;
		static const color_t white;
		static const color_t purple;
		static const color_t maroon;
		static const color_t beige;
		static const color_t brown;
		static const color_t gray;

		f32 x, y, z, w = 1.0f;
	};

	SFG_DEFINE_TYPE_ID(color_t);

	struct color_reflection_t
	{
		color_reflection_t();
	};

} // namespace sfg
