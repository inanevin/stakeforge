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

#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"

#include "core/data/span.hpp"
#include "core/data/vector.hpp"

namespace sfg
{
	/// <summary>
	/// Three vertex indices forming a triangle produced by <see cref="math::triangulate_2d"/>.
	/// </summary>
	struct triangle_indices_t
	{
		u32 indices[3] = {};
	};

	namespace math
	{
		/// <summary>
		/// Triangulates a simple 2D polygon or point set into indexed triangles appended to <paramref name="out_triangles"/>.
		/// </summary>
		/// <remarks>Requires an initialized frame allocator on the calling thread.</remarks>
		/// <returns><c>true</c> if triangulation succeeded; <c>false</c> for degenerate input.</returns>
		SFG_API bool triangulate_2d(span_t<const vec2f_t> points, vector_t<triangle_indices_t>& out_triangles);

		/// <summary>
		/// Computes barycentric coordinates <paramref name="out_weights"/> of <paramref name="point"/> relative to triangle <c>(a, b, c)</c>.
		/// </summary>
		/// <returns><c>false</c> if the triangle is degenerate (zero area).</returns>
		SFG_API bool triangle_barycentric_2d(const vec2f_t& point, const vec2f_t& a, const vec2f_t& b, const vec2f_t& c, vec3f_t& out_weights);

		/// <summary>
		/// Computes barycentric coordinates of the closest point on triangle <c>(a, b, c)</c> to <paramref name="point"/> (clamped to the triangle).
		/// </summary>
		SFG_API vec3f_t closest_triangle_barycentric_2d(const vec2f_t& point, const vec2f_t& a, const vec2f_t& b, const vec2f_t& c);
	}
}
