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
	struct plane_t;

	class ostream_t;
	class istream_t;

	/// <summary>
	/// 3D axis-aligned bounding box defined by <see cref="bounds_min"/>, <see cref="bounds_max"/>, and cached <see cref="bounds_half_extent"/>.
	/// Call <see cref="update_half_extents"/> after modifying <see cref="bounds_min"/> or <see cref="bounds_max"/> directly.
	/// </summary>
	struct SFG_API aabb_t
	{
		aabb_t() = default;
		aabb_t(vec3f_t min, vec3f_t max)
		{
			bounds_min		   = min;
			bounds_max		   = max;
			bounds_half_extent = (max - min) / 2.0f;
		}
		~aabb_t() = default;

		vec3f_t bounds_half_extent = vec3f_t::zero;
		vec3f_t bounds_min		   = vec3f_t::zero;
		vec3f_t bounds_max		   = vec3f_t::zero;

		/// <summary>Returns <c>true</c> if the AABB centered at <paramref name="center"/> lies on or in front of <paramref name="plane"/>.</summary>
		bool is_inside_plane(const vec3f_t& center, const plane_t& plane) const;

		/// <summary>Returns the AABB corner furthest along <paramref name="normal"/> (positive p-vertex for plane culling).</summary>
		vec3f_t get_positive(const vec3f_t& normal) const;

		/// <summary>Returns the AABB corner furthest opposite to <paramref name="normal"/> (negative n-vertex for plane culling).</summary>
		vec3f_t get_negative(const vec3f_t& normal) const;

		/// <summary>Shrinks bounds by subtracting <paramref name="other"/>'s min/max and refreshes half extents.</summary>
		void remove(const aabb_t& other);

		/// <summary>Expands bounds to enclose <paramref name="other"/> and refreshes half extents.</summary>
		void add(const aabb_t& other);

		/// <summary>Writes <see cref="bounds_min"/>, <see cref="bounds_max"/>, and <see cref="bounds_half_extent"/> to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads <see cref="bounds_min"/>, <see cref="bounds_max"/>, and <see cref="bounds_half_extent"/> from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);

		/// <summary>Recomputes <see cref="bounds_half_extent"/> from <see cref="bounds_min"/> and <see cref="bounds_max"/>.</summary>
		inline void update_half_extents()
		{
			bounds_half_extent = (bounds_max - bounds_min) / 2.0f;
		}

		/// <summary>Returns <c>true</c> if <see cref="bounds_half_extent"/> is zero within <c>MATH_EPS</c>.</summary>
		inline bool is_empty() const
		{
			return bounds_half_extent.is_zero();
		}
	};

	SFG_DEFINE_TYPE_ID(aabb_t);

	struct aabb_reflection_t
	{
		aabb_reflection_t();
	};

}
