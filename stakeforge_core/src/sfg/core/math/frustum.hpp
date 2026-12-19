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

#include "core/math/plane.hpp"

#undef near
#undef far

namespace sfg
{
	class mat4x4_t;
	class mat3x3_t;
	class vec3f_t;

	/// <summary>
	/// Classification returned by <see cref="frustum_t"/> culling tests.
	/// </summary>
	enum class frustum_result_e : u8
	{
		inside,
		outside,
		intersects,
	};

	struct aabb_t;
	struct plane_t;

	/// <summary>
	/// Six-plane view frustum with inward-pointing normalized planes (<c>dot(normal, p) + distance &gt;= 0</c> is inside).
	/// </summary>
	struct SFG_API frustum_t
	{
		/// <summary>Tests a world-space AABB against <paramref name="fr"/>.</summary>
		static frustum_result_e test(const frustum_t& fr, const aabb_t& world_box);

		/// <summary>Tests a world-space bounding sphere against <paramref name="fr"/> (returns <c>inside</c> or <c>outside</c>).</summary>
		static frustum_result_e test(const frustum_t& fr, const vec3f_t& position, f32 sphere_radius);

		/// <summary>Tests a local-space AABB transformed by <paramref name="linear_model"/> and world <paramref name="position"/> as an OBB against <paramref name="fr"/>.</summary>
		static frustum_result_e test(const frustum_t& fr, const aabb_t& local_box, const mat3x3_t& linear_model, const vec3f_t& position);

		/// <summary>Tests an explicit world-space OBB defined by <paramref name="center"/> and scaled half-extent axes against <paramref name="fr"/>.</summary>
		static frustum_result_e test(const frustum_t& fr, const vec3f_t& center, const vec3f_t& half_axis_x, const vec3f_t& half_axis_y, const vec3f_t& half_axis_z);

		/// <summary>Classifies a local-space OBB (<paramref name="c_local"/>, <paramref name="e_local"/>) transformed into world space against a single plane <paramref name="p"/>.</summary>
		static frustum_result_e classify_obb_vs_plane(const plane_t& p, const vec3f_t& c_local, const vec3f_t& e_local, const mat3x3_t& linear_model, const vec3f_t& position);

		/// <summary>Extracts and normalizes the six frustum planes from a combined <paramref name="view_proj"/> matrix.</summary>
		static frustum_t extract(const mat4x4_t& view_proj);

		plane_t left   = {};
		plane_t right  = {};
		plane_t bottom = {};
		plane_t top	   = {};
		plane_t near   = {};
		plane_t far	   = {};
	};
}
