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

#include "core/data/inplace_vector.hpp"
#include "core/math/vec4f.hpp"

namespace sfg
{
	struct vec2u16_t;
	struct vec2f_t;
	class mat4x4_t;
	struct vec3f_t;
	struct directional_shadow_settings_t;

	/// <summary>Cascaded directional shadow-map frustum splitting and texel-stabilized matrix helpers.</summary>
	namespace shadow_util_t
	{
		/// <summary>
		/// Computes the view-space split depth for cascade boundary <paramref name="split_index"/> in <c>[0, cascade_count]</c> using either manual or practical logarithmic/linear blending from <paramref name="settings"/>.
		/// </summary>
		SFG_API f32 get_directional_split_depth(const directional_shadow_settings_t& settings, f32 near_plane, f32 far_plane, u8 split_index, u8 cascade_count);

		/// <summary>
		/// Unprojects the 8 clip-space NDC corners (X,Y in [-1, 1], Z in [0, 1]) via <paramref name="inv_view_proj"/>, appending them to <paramref name="out_world_space"/> and writing their centroid to <paramref name="out_center"/>.
		/// </summary>
		SFG_API void get_world_space_ndc(const mat4x4_t& inv_view_proj, inplace_vector_t<vec4f_t, 8>& out_world_space, vec3f_t& out_center);

		/// <summary>
		/// Builds texel-snapped orthographic view and projection matrices for a directional shadow cascade to minimize shadow edge swimming during camera motion.
		/// </summary>
		/// <param name="out_view">Receives the stabilized light view matrix.</param>
		/// <param name="out_proj">Receives the stabilized orthographic projection matrix.</param>
		/// <param name="light_forward">World-space direction the directional light shines toward (normalized internally).</param>
		/// <param name="world_space_ndc">8 world-space frustum corners for the cascade sub-frustum.</param>
		/// <param name="receiver_center">World-space centroid of the cascade sub-frustum.</param>
		/// <param name="resolution">Shadow map resolution in texels.</param>
		/// <param name="caster_extrusion">Extra world-space distance pulled back behind the receiver sphere to capture off-frustum shadow casters.</param>
		/// <param name="filter_radius">PCF/filter radius in texels reserved as a border guard band around the shadow map.</param>
		/// <param name="out_texel_size">Receives the world-space size of one shadow-map texel in X and Y.</param>
		/// <param name="out_near_plane">Receives the orthographic near plane distance.</param>
		/// <param name="out_far_plane">Receives the orthographic far plane distance.</param>
		SFG_API void get_stable_directional_matrices(mat4x4_t&							 out_view,
													 mat4x4_t&							 out_proj,
													 const vec3f_t&						 light_forward,
													 const inplace_vector_t<vec4f_t, 8>& world_space_ndc,
													 const vec3f_t&						 receiver_center,
													 const vec2u16_t&					 resolution,
													 f32								 caster_extrusion,
													 u8									 filter_radius,
													 vec2f_t&							 out_texel_size,
													 f32&								 out_near_plane,
													 f32&								 out_far_plane);
	}
}
