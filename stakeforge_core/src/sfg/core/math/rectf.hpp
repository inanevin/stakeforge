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

namespace sfg
{
	class istream_t;
	class ostream_t;

	struct vec2f_t;

	/// <summary>
	/// 2D axis-aligned floating-point rectangle stored as origin <c>(x, y)</c> and extents <c>(w, h)</c>.
	/// Note: <c>operator==</c> performs an epsilon-based comparison via <see cref="equals"/>.
	/// </summary>
	struct SFG_API rectf_t
	{
		f32 x;
		f32 y;
		f32 w;
		f32 h;

		static const rectf_t zero;
		static const rectf_t one;

		/// <summary>Constructs a rectangle from minimum and maximum corner coordinates.</summary>
		static rectf_t from_min_max(const vec2f_t& min, const vec2f_t& max);

		/// <summary>Constructs a rectangle from minimum and maximum corner coordinates.</summary>
		static rectf_t from_min_max(f32 min_x, f32 min_y, f32 max_x, f32 max_y);

		/// <summary>Returns <c>true</c> if origin and extents differ by less than <paramref name="epsilon"/>.</summary>
		bool equals(const rectf_t& other, f32 epsilon = MATH_EPS) const;

		/// <summary>Returns <c>true</c> if all four fields have absolute value less than <paramref name="epsilon"/>.</summary>
		bool is_zero(f32 epsilon = MATH_EPS) const;

		/// <summary>Returns <c>true</c> if <paramref name="point"/> lies inside this rectangle inclusively.</summary>
		bool is_point_inside(const vec2f_t& point) const;

		/// <summary>Returns <c>true</c> if <c>(px, py)</c> lies inside this rectangle inclusively.</summary>
		bool is_point_inside(f32 px, f32 py) const;

		/// <summary>Returns <c>true</c> if this rectangle overlaps <paramref name="other"/>.</summary>
		bool is_overlapping(const rectf_t& other) const;

		/// <summary>Returns <c>true</c> if this rectangle lies completely inside <paramref name="other"/>.</summary>
		bool is_inside(const rectf_t& other) const;

		/// <summary>Returns <c>true</c> if this rectangle completely encloses <paramref name="other"/>.</summary>
		bool contains(const rectf_t& other) const;

		/// <summary>Returns <c>true</c> if <paramref name="point"/> lies inside this rectangle inclusively.</summary>
		bool contains(const vec2f_t& point) const;

		/// <summary>Returns <c>true</c> if <c>(px, py)</c> lies inside this rectangle inclusively.</summary>
		bool contains(f32 px, f32 py) const;

		/// <summary>Returns a copy expanded outward on all four sides by <paramref name="value"/> (width and height grow by <c>2 * value</c>).</summary>
		rectf_t expand(f32 value) const;

		/// <summary>Returns the top-left / minimum corner <c>(x, y)</c>.</summary>
		vec2f_t get_min() const;

		/// <summary>Returns the bottom-right / maximum corner <c>(x + w, y + h)</c>.</summary>
		vec2f_t get_max() const;

		/// <summary>Returns origin <c>(x, y)</c>.</summary>
		vec2f_t get_pos() const;

		/// <summary>Returns extents <c>(w, h)</c>.</summary>
		vec2f_t get_size() const;

		/// <summary>Returns the left edge coordinate (<c>x</c>).</summary>
		f32 get_left() const;

		/// <summary>Returns the right edge coordinate (<c>x + w</c>).</summary>
		f32 get_right() const;

		/// <summary>Returns the top edge coordinate (<c>y</c>).</summary>
		f32 get_top() const;

		/// <summary>Returns the bottom edge coordinate (<c>y + h</c>).</summary>
		f32 get_bottom() const;

		/// <summary>Writes <c>x, y, w, h</c> to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads <c>x, y, w, h</c> from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);

		inline bool operator==(const rectf_t& other) const
		{
			return equals(other);
		}
		inline bool operator!=(const rectf_t& other) const
		{
			return !equals(other);
		}
	};

	SFG_DEFINE_TYPE_ID(rectf_t);

	struct rectf_reflection_t
	{
		rectf_reflection_t();
	};

}
