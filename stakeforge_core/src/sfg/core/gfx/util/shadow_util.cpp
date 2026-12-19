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

#include "core/gfx/util/shadow_util.hpp"
#include "core/common/size_definitions.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/math.hpp"
#include "core/runtime/world/directional_shadow_settings.hpp"

namespace sfg
{
	f32 shadow_util::get_directional_split_depth(const directional_shadow_settings_t& settings, f32 near_plane, f32 far_plane, u8 split_index, u8 cascade_count)
	{
		if (split_index == 0)
			return near_plane;

		if (split_index == cascade_count)
			return far_plane;

		if (!settings.use_logarithmic_distribution)
			return math::lerp(near_plane, far_plane, settings.manual_cascade_splits[split_index - 1]);

		const f32 ratio = static_cast<f32>(split_index) / cascade_count;
		return math::lerp(near_plane + (far_plane - near_plane) * ratio, near_plane * std::pow(far_plane / near_plane, ratio), settings.cascade_split_lambda);
	}

	void shadow_util::get_world_space_ndc(const mat4x4_t& inv_view_proj, inplace_vector_t<vec4f_t, 8>& out_world_space, vec3f_t& out_center)
	{
		for (u8 x = 0; x < 2; x++)
		{
			for (u8 y = 0; y < 2; y++)
			{
				for (u8 z = 0; z < 2; z++)
				{
					const vec4f_t v	 = inv_view_proj * vec4f_t(2.0f * x - 1.0f, 2.0f * y - 1.0f, z, 1.0f);
					const vec4f_t ws = v / v.w;
					out_world_space.push_back(ws);
				}
			}
		}

		out_center = vec3f_t::zero;
		for (const vec4f_t& v : out_world_space)
			out_center += vec3f_t(v.x, v.y, v.z);
		out_center /= static_cast<f32>(out_world_space.size());
	}

	void shadow_util::get_stable_directional_matrices(mat4x4_t&							  out_view,
													  mat4x4_t&							  out_proj,
													  const vec3f_t&					  light_forward,
													  const inplace_vector_t<vec4f_t, 8>& world_space_ndc,
													  const vec3f_t&					  receiver_center,
													  const vec2u16_t&					  resolution,
													  f32								  caster_extrusion,
													  u8								  filter_radius,
													  vec2f_t&							  out_texel_size,
													  f32&								  out_near_plane,
													  f32&								  out_far_plane)
	{
		const u16	  cascade_guard_texels		  = static_cast<u16>(filter_radius + 1);
		constexpr f32 CASCADE_RADIUS_QUANTIZATION = 16.0f;
		constexpr f32 CASCADE_DEPTH_GUARD		  = 1.0f;

		f32 receiver_radius = 0.0f;
		for (const vec4f_t& corner : world_space_ndc)
			receiver_radius = math::max(receiver_radius, vec3f_t::distance(receiver_center, {corner.x, corner.y, corner.z}));

		// A quantized bounding sphere makes the projection size independent of camera
		// rotation and suppresses tiny floating-point changes in the reconstructed corners.
		receiver_radius = math::ceil(receiver_radius * CASCADE_RADIUS_QUANTIZATION) / CASCADE_RADIUS_QUANTIZATION;

		const u16 usable_width	 = math::max<u16>(1, resolution.x > cascade_guard_texels * 2 ? resolution.x - cascade_guard_texels * 2 : 1);
		const u16 usable_height	 = math::max<u16>(1, resolution.y > cascade_guard_texels * 2 ? resolution.y - cascade_guard_texels * 2 : 1);
		const f32 guarded_radius = receiver_radius * math::max(static_cast<f32>(resolution.x) / usable_width, static_cast<f32>(resolution.y) / usable_height);

		out_texel_size = {guarded_radius * 2.0f / math::max<f32>(resolution.x, 1.0f), guarded_radius * 2.0f / math::max<f32>(resolution.y, 1.0f)};

		const vec3f_t forward = light_forward.normalized();
		const vec3f_t up	  = math::abs(vec3f_t::dot(forward, vec3f_t::up)) > 0.95f ? vec3f_t::right : vec3f_t::up;
		const vec3f_t view_z  = -forward;
		const vec3f_t view_x  = vec3f_t::cross(up, view_z).normalized();
		const vec3f_t view_y  = vec3f_t::cross(view_z, view_x);

		// Snap absolute light-basis coordinates. Snapping a center after constructing a
		// center-relative view would always snap zero and would not stabilize the matrix.
		const f32	  center_x		   = vec3f_t::dot(receiver_center, view_x);
		const f32	  center_y		   = vec3f_t::dot(receiver_center, view_y);
		const f32	  snapped_center_x = math::floor(center_x / out_texel_size.x + 0.5f) * out_texel_size.x;
		const f32	  snapped_center_y = math::floor(center_y / out_texel_size.y + 0.5f) * out_texel_size.y;
		const vec3f_t snapped_center   = receiver_center + view_x * (snapped_center_x - center_x) + view_y * (snapped_center_y - center_y);

		caster_extrusion			= math::max(caster_extrusion, 0.0f);
		const f32	  view_distance = receiver_radius + caster_extrusion + CASCADE_DEPTH_GUARD;
		const vec3f_t view_pos		= snapped_center - forward * view_distance;

		out_near_plane = CASCADE_DEPTH_GUARD;
		out_far_plane  = CASCADE_DEPTH_GUARD * 2.0f + caster_extrusion + receiver_radius * 2.0f;
		out_view	   = mat4x4_t::look_at(view_pos, snapped_center, up);
		out_proj	   = mat4x4_t::ortho(-guarded_radius, guarded_radius, guarded_radius, -guarded_radius, out_near_plane, out_far_plane);
	}
}
