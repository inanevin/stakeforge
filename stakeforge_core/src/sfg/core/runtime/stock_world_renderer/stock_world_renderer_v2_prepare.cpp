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

#include "stock_world_renderer_v2_prepare.hpp"
#include "stock_world_renderer_v2_core_context.hpp"

#include "core/data/bitmask.hpp"
#include "core/data/frame_vector.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/gfx/util/shadow_util.hpp"
#include "core/io/assert.hpp"
#include "core/math/frustum.hpp"
#include "core/math/mat3x3.hpp"
#include "core/math/math.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

#include <algorithm>
#include <bit>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		static constexpr u32 DEPTH_BUCKET_MAX = 63u;

		static const vec3f_t CUBEMAP_FACE_DIRECTIONS[6] = {
			vec3f_t::right,
			-vec3f_t::right,
			vec3f_t::up,
			-vec3f_t::up,
			vec3f_t::forward,
			-vec3f_t::forward,
		};

		static const vec3f_t CUBEMAP_FACE_UPS[6] = {
			vec3f_t::up,
			vec3f_t::up,
			-vec3f_t::forward,
			vec3f_t::forward,
			vec3f_t::up,
			vec3f_t::up,
		};

		struct mesh_sort_item_t
		{
			u64			 sort_key	   = 0;
			gfx_handle_t pipeline	   = {};
			u32			 start_index   = 0;
			u32			 vertex_offset = 0;
			u32			 index_count   = 0;
			u32			 draw_index	   = 0;
		};

		struct shadow_sort_item_t
		{
			u64			 sort_key	   = 0;
			gfx_handle_t pipeline	   = {};
			u32			 start_index   = 0;
			u32			 vertex_offset = 0;
			u32			 index_count   = 0;
			u32			 draw_index	   = 0;
			u16			 shadow_view   = 0;
		};

		u32 quantize_depth_bucket(f32 view_depth, f32 safe_near, f32 safe_far, u32 near_bits)
		{
			const f32 clamped	 = math::clamp(view_depth, safe_near, safe_far);
			const u32 depth_bits = std::bit_cast<u32>(clamped);
			return math::min((depth_bits - near_bits) >> 21u, DEPTH_BUCKET_MAX);
		}

		u64 make_depth_sort_key(bool is_alpha_cutoff, u32 depth_bucket, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 63) : 0ull;
			const u64 depth_bits = is_alpha_cutoff ? 0ull : (static_cast<u64>(depth_bucket & DEPTH_BUCKET_MAX) << 57);
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 41;
			const u64 index_bits = static_cast<u64>(start_index);
			return alpha_bits | depth_bits | pso_bits | index_bits;
		}

		u64 make_gbuffer_sort_key(bool is_alpha_cutoff, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 63) : 0ull;
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 47;
			const u64 index_bits = static_cast<u64>(start_index);
			return alpha_bits | pso_bits | index_bits;
		}

		u64 make_shadow_sort_key(u32 shadow_view_index, bool is_alpha_cutoff, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 view_bits	 = static_cast<u64>(shadow_view_index & 0x3Fu) << 58;
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 57) : 0ull;
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 41;
			const u64 index_bits = static_cast<u64>(start_index);
			return view_bits | alpha_bits | pso_bits | index_bits;
		}

		void build_draw_batches(
			frame_vector_t<mesh_sort_item_t>& items, const stock_world_renderer_v2_snapshot_t& snapshot, stock_world_renderer_v2_gpu_mesh_instance_t* gpu_instances, u32& instance_cursor, vector_t<stock_world_renderer_v2_draw_batch_t>& out_batches)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const mesh_sort_item_t& a, const mesh_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			for (const mesh_sort_item_t& item : items)
			{
				const stock_world_renderer_v2_mesh_draw_t& draw = snapshot.mesh_draws[item.draw_index];

				gpu_instances[instance_cursor] = {
					.entity_index	= draw.entity_index,
					.material_index = draw.material_index,
					.vertex_offset	= item.vertex_offset,
					.skinning_index = draw.skinning_index,
				};

				const bool can_merge = !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().start_index == item.start_index && out_batches.back().index_count == item.index_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.index_count	= item.index_count,
						.start_index	= item.start_index,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}
		}

		void build_shadow_batches(frame_vector_t<shadow_sort_item_t>&			   items,
								  const stock_world_renderer_v2_snapshot_t&		   snapshot,
								  stock_world_renderer_v2_gpu_mesh_instance_t*	   gpu_instances,
								  u32&											   instance_cursor,
								  vector_t<stock_world_renderer_v2_draw_batch_t>&  out_batches,
								  vector_t<stock_world_renderer_v2_shadow_view_t>& shadow_views)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const shadow_sort_item_t& a, const shadow_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			u32 active_view = UINT32_MAX;

			for (const shadow_sort_item_t& item : items)
			{
				const bool same_view = item.shadow_view == active_view;

				if (!same_view)
				{
					if (active_view != UINT32_MAX)
						shadow_views[active_view].batch_count = static_cast<u32>(out_batches.size()) - shadow_views[active_view].batch_offset;

					active_view							   = item.shadow_view;
					shadow_views[active_view].batch_offset = static_cast<u32>(out_batches.size());
				}

				const stock_world_renderer_v2_mesh_draw_t& draw = snapshot.mesh_draws[item.draw_index];

				gpu_instances[instance_cursor] = {
					.entity_index	= draw.entity_index,
					.material_index = draw.material_index,
					.vertex_offset	= item.vertex_offset,
					.skinning_index = draw.skinning_index,
				};

				const bool can_merge = same_view && !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().start_index == item.start_index && out_batches.back().index_count == item.index_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.index_count	= item.index_count,
						.start_index	= item.start_index,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}

			if (active_view != UINT32_MAX)
				shadow_views[active_view].batch_count = static_cast<u32>(out_batches.size()) - shadow_views[active_view].batch_offset;
		}
	}

	void stock_world_renderer_v2_prepare_t::init(const world_render_context_config_t& config)
	{
		_entity_history.reserve(config.entity_max);
		_bone_history.reserve(config.bone_max);
		_entity_models.reserve(config.entity_max);
		_depth_batches.reserve(std::min(config.mesh_draw_max, 512u));
		_gbuffer_batches.reserve(std::min(config.mesh_draw_max, 512u));
		_shadow_batches.reserve(std::min(config.mesh_draw_max, 512u));
		_shadow_views.reserve(config.shadow_view_max);
		_shadow_cull_views.reserve(config.shadow_view_max);
		_shadow_light_groups.reserve(config.shadow_view_max);
		_previous_view_proj	 = mat4x4_t::identity;
		_mesh_instance_count = 0;
		_frame				 = 0;
		_history_valid		 = false;
		_motion_off			 = true;
	}

	void stock_world_renderer_v2_prepare_t::uninit()
	{
		_entity_history		 = {};
		_bone_history		 = {};
		_entity_models		 = {};
		_depth_batches		 = {};
		_gbuffer_batches	 = {};
		_shadow_batches		 = {};
		_shadow_views		 = {};
		_shadow_cull_views	 = {};
		_shadow_light_groups = {};
		_previous_view_proj	 = mat4x4_t::identity;
		_mesh_instance_count = 0;
		_frame				 = 0;
		_history_valid		 = false;
		_motion_off			 = true;
	}

	void stock_world_renderer_v2_prepare_t::reset_history()
	{
		_entity_history.resize(0);
		_bone_history.resize(0);
		_previous_view_proj = mat4x4_t::identity;
		_history_valid		= false;
	}

	void stock_world_renderer_v2_prepare_t::prepare(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		const bool motion_off = !snapshot.environment.gi.enabled;

		if (motion_off != _motion_off)
		{
			_motion_off = motion_off;
			reset_history();
		}

		if (!_motion_off)
		{
			++_frame;

			if (_frame == UINT32_MAX)
			{
				_frame = 1;
				reset_history();
			}
		}

		prepare_views_and_shadows(core, snapshot, main_view, interpolation_alpha, frame_index, cmd);
		prepare_entities_and_bones(core, snapshot, interpolation_alpha, frame_index, cmd);
		prepare_materials(core, snapshot, frame_index, cmd);
		prepare_draws(core, snapshot, main_view, frame_index, cmd);
		prepare_scene_cbv(core, snapshot, main_view, frame_index);

		if (!_motion_off)
		{
			_previous_view_proj = main_view.view_proj;
			_history_valid		= true;
		}
	}

	void stock_world_renderer_v2_prepare_t::prepare_views_and_shadows(
		stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_shadow_views.resize(0);
		_shadow_cull_views.resize(0);
		_shadow_light_groups.resize(0);

		const vec2u16_t	 size		   = core.get_size();
		const vec2f_t	 viewport_size = {static_cast<f32>(size.x), static_cast<f32>(size.y)};
		const vec2f_t	 inv_viewport  = {size.x != 0 ? 1.0f / viewport_size.x : 0.0f, size.y != 0 ? 1.0f / viewport_size.y : 0.0f};
		const frustum_t& fr			   = main_view.frustum;

		buffer_t& views_buffer = core.get_views_buffer(frame_index);
		auto*	  gpu_views	   = reinterpret_cast<stock_world_renderer_v2_gpu_view_t*>(views_buffer.get_mapped());

		gpu_views[0] = {
			.view_proj	   = main_view.view_proj,
			.view		   = main_view.view,
			.inv_view	   = main_view.inv_view,
			.inv_view_proj = main_view.inv_view_proj,
			.frustum_planes =
				{
					{fr.left.normal.x, fr.left.normal.y, fr.left.normal.z, fr.left.distance},
					{fr.right.normal.x, fr.right.normal.y, fr.right.normal.z, fr.right.distance},
					{fr.bottom.normal.x, fr.bottom.normal.y, fr.bottom.normal.z, fr.bottom.distance},
					{fr.top.normal.x, fr.top.normal.y, fr.top.normal.z, fr.top.distance},
					{fr.near.normal.x, fr.near.normal.y, fr.near.normal.z, fr.near.distance},
					{fr.far.normal.x, fr.far.normal.y, fr.far.normal.z, fr.far.distance},
				},
			.camera_pos			 = {main_view.pos.x, main_view.pos.y, main_view.pos.z, 1.0f},
			.viewport_size		 = viewport_size,
			.inv_viewport_size	 = inv_viewport,
			.near_plane			 = main_view.near_plane,
			.far_plane			 = main_view.far_plane,
			.depth_texture_index = core.get_depth_texture_index(frame_index),
			.flags				 = stock_world_renderer_v2_gpu_view_flag_sample_reflections | stock_world_renderer_v2_gpu_view_flag_sample_fog,
		};

		stock_world_renderer_v2_shadow_context_t& shadow_context	  = core.get_shadow_context();
		const engine_shadow_settings_t&			  shadows			  = snapshot.shadows;
		const u16								  shadow_view_max	  = math::min(shadow_context.get_view_max(), shadows.max_views);
		const u64								  shadow_texel_budget = static_cast<u64>(shadows.memory_budget_mb) * (1024u * 1024u / 4u);

		buffer_t& shadow_views_buffer = shadow_context.get_shadow_views_buffer(frame_index);
		auto*	  gpu_shadow_views	  = reinterpret_cast<stock_world_renderer_v2_gpu_shadow_view_t*>(shadow_views_buffer.get_mapped());

		shadow_context.begin_allocations();

		u64 shadow_texels = 0;

		for (u32 light_index = 0; light_index < snapshot.lights.size() && _shadow_views.size() < shadow_view_max; ++light_index)
		{
			const stock_world_renderer_v2_light_t& light = snapshot.lights[light_index];

			if (light.cast_shadows == 0)
				continue;

			const bool	  is_directional  = light.type == static_cast<u8>(stock_world_renderer_v2_light_type_e::directional);
			const f32	  shadow_distance = is_directional ? light.directional_shadows.shadow_distance : shadows.shadow_distance;
			const vec3f_t pos			  = vec3f_t::lerp(light.prev_pos, light.pos, interpolation_alpha);
			const quat_t  rot			  = quat_t::slerp(light.prev_rot, light.rot, interpolation_alpha);
			const f32	  camera_distance = vec3f_t::distance(pos, main_view.pos);

			if (!is_directional && camera_distance - light.range > shadow_distance)
				continue;

			const f32 shadow_fade = is_directional ? 1.0f : 1.0f - math::clamp((camera_distance - light.range - (shadow_distance - shadows.shadow_fade_distance)) / math::max(shadows.shadow_fade_distance, 0.001f), 0.0f, 1.0f);

			u16 resolution = static_cast<u16>(math::clamp<u32>(light.shadow_resolution, shadows.min_resolution, shadows.max_resolution));

			if (!is_directional)
			{
				const f32 projected = light.range * static_cast<f32>(size.y) / math::max(camera_distance, 0.1f);

				while (resolution > shadows.min_resolution && projected < static_cast<f32>(resolution) * 0.5f)
					resolution = static_cast<u16>(resolution / 2);

				const stock_world_renderer_v2_shadow_allocation_t* current = shadow_context.find_allocation(light.stable_id, light.type);

				if (current != nullptr && current->resolution.x >= shadows.min_resolution && current->resolution.x <= shadows.max_resolution)
				{
					if (resolution > current->resolution.x && projected < static_cast<f32>(current->resolution.x) * 0.75f)
						resolution = current->resolution.x;
					else if (resolution < current->resolution.x && projected > static_cast<f32>(current->resolution.x) * 0.35f)
						resolution = current->resolution.x;
				}
			}

			u8 layer_count = 1;

			if (light.type == static_cast<u8>(stock_world_renderer_v2_light_type_e::point))
				layer_count = 6;
			else if (is_directional)
				layer_count = light.directional_shadows.cascade_count;
			else if (light.type == static_cast<u8>(stock_world_renderer_v2_light_type_e::area) && (light.flags & 1u) != 0)
				layer_count = 2;

			if (layer_count == 0)
				continue;

			const u64 requested_texels = static_cast<u64>(resolution) * resolution * layer_count;

			if (shadow_texels + requested_texels > shadow_texel_budget || _shadow_views.size() + layer_count > shadow_view_max)
				continue;

			stock_world_renderer_v2_shadow_allocation_t* allocation = shadow_context.get_or_create_allocation(light.stable_id, light.type, {resolution, resolution}, layer_count);

			if (allocation == nullptr)
				continue;

			shadow_texels += requested_texels;

			const u16 group_view_offset = static_cast<u16>(_shadow_views.size());

			_shadow_light_groups.push_back({
				.pos			= pos,
				.range			= light.range,
				.view_offset	= group_view_offset,
				.view_count		= layer_count,
				.is_directional = static_cast<u8>(is_directional ? 1 : 0),
			});

			const f32 res_f	  = static_cast<f32>(resolution);
			const f32 inv_res = 1.0f / res_f;

			for (u8 layer = 0; layer < layer_count; ++layer)
			{
				mat4x4_t light_view		 = mat4x4_t::identity;
				mat4x4_t light_proj		 = mat4x4_t::identity;
				vec3f_t	 light_view_pos	 = pos;
				f32		 split_near		 = light.shadow_near_plane;
				f32		 split_far		 = light.range;
				f32		 projection_near = light.shadow_near_plane;
				f32		 projection_far	 = light.range;
				f32		 texel_world	 = 0.0f;

				if (light.type == static_cast<u8>(stock_world_renderer_v2_light_type_e::spot))
				{
					light_view = mat4x4_t::view(rot, pos);
					light_proj = mat4x4_t::perspective(light.outer_cone_degrees * 2.0f, 1.0f, light.shadow_near_plane, light.range);
				}
				else if (light.type == static_cast<u8>(stock_world_renderer_v2_light_type_e::point))
				{
					light_view = mat4x4_t::look_at(pos, pos + CUBEMAP_FACE_DIRECTIONS[layer], CUBEMAP_FACE_UPS[layer]);
					light_proj = mat4x4_t::perspective(90.0f, 1.0f, light.shadow_near_plane, light.range);
				}
				else if (light.type == static_cast<u8>(stock_world_renderer_v2_light_type_e::area))
				{
					const vec3f_t forward = layer == 0 ? rot.get_forward() : -rot.get_forward();
					const f32	  fov	  = math::clamp(light.area_shadow_fov_degrees, 10.0f, 175.0f);
					light_view			  = mat4x4_t::look_at(pos, pos + forward, rot.get_up());
					light_proj			  = mat4x4_t::perspective(fov, 1.0f, light.shadow_near_plane, light.range);
				}
				else
				{
					const f32 n	 = main_view.near_plane;
					const f32 f	 = math::min(main_view.far_plane, shadow_distance);
					split_near	 = shadow_util_t::get_directional_split_depth(light.directional_shadows, n, f, layer, layer_count);
					split_far	 = shadow_util_t::get_directional_split_depth(light.directional_shadows, n, f, layer + 1, layer_count);
					f32 fit_near = split_near;

					if (layer != 0)
					{
						const f32 previous_near = shadow_util_t::get_directional_split_depth(light.directional_shadows, n, f, layer - 1, layer_count);
						fit_near -= (split_near - previous_near) * light.directional_shadows.cascade_blend_fraction;
					}

					const f32					 aspect		  = size.y != 0 ? static_cast<f32>(size.x) / static_cast<f32>(size.y) : 1.0f;
					const mat4x4_t				 cascade_proj = mat4x4_t::perspective_reverse_z(snapshot.main_view.fov_degrees, aspect, fit_near, split_far);
					inplace_vector_t<vec4f_t, 8> corners	  = {};
					vec3f_t						 center		  = vec3f_t::zero;
					shadow_util_t::get_world_space_ndc((cascade_proj * main_view.view).inverse(), corners, center);

					const vec3f_t forward = rot.get_forward();
					vec2f_t		  texel	  = vec2f_t::zero;
					shadow_util_t::get_stable_directional_matrices(light_view, light_proj, forward, corners, center, {resolution, resolution}, shadow_distance, static_cast<u8>(light.directional_shadows.filter), texel, projection_near, projection_far);
					light_view_pos = light_view.inverse().get_translation();
					texel_world	   = math::max(texel.x, texel.y);
				}

				const mat4x4_t	view_proj		  = light_proj * light_view;
				const frustum_t shadow_frustum	  = frustum_t::extract(view_proj);
				const u32		shadow_view_index = static_cast<u32>(_shadow_views.size());
				const u32		gpu_view_index	  = 1u + shadow_view_index;
				const f32		depth_range		  = math::max(projection_far - projection_near, 0.001f);

				SFG_ASSERT(gpu_view_index < core.get_view_max());

				gpu_views[gpu_view_index] = {
					.view_proj	   = view_proj,
					.view		   = light_view,
					.inv_view	   = light_view.inverse(),
					.inv_view_proj = view_proj.inverse(),
					.frustum_planes =
						{
							{shadow_frustum.left.normal.x, shadow_frustum.left.normal.y, shadow_frustum.left.normal.z, shadow_frustum.left.distance},
							{shadow_frustum.right.normal.x, shadow_frustum.right.normal.y, shadow_frustum.right.normal.z, shadow_frustum.right.distance},
							{shadow_frustum.bottom.normal.x, shadow_frustum.bottom.normal.y, shadow_frustum.bottom.normal.z, shadow_frustum.bottom.distance},
							{shadow_frustum.top.normal.x, shadow_frustum.top.normal.y, shadow_frustum.top.normal.z, shadow_frustum.top.distance},
							{shadow_frustum.near.normal.x, shadow_frustum.near.normal.y, shadow_frustum.near.normal.z, shadow_frustum.near.distance},
							{shadow_frustum.far.normal.x, shadow_frustum.far.normal.y, shadow_frustum.far.normal.z, shadow_frustum.far.distance},
						},
					.camera_pos			 = {light_view_pos.x, light_view_pos.y, light_view_pos.z, 1.0f},
					.viewport_size		 = {res_f, res_f},
					.inv_viewport_size	 = {inv_res, inv_res},
					.near_plane			 = projection_near,
					.far_plane			 = projection_far,
					.depth_texture_index = allocation->texture_index,
					.flags				 = stock_world_renderer_v2_gpu_view_flag_none,
				};

				gpu_shadow_views[shadow_view_index] = {
					.view_proj				= view_proj,
					.params0				= {split_near, split_far, projection_near, projection_far},
					.params1				= {inv_res, inv_res, texel_world, 1.0f / depth_range},
					.params2				= {light.shadow_bias, light.shadow_normal_bias, shadow_fade, shadows.shadow_fade_distance},
					.texture_index			= allocation->texture_index,
					.slice					= layer,
					.filter_radius			= is_directional ? static_cast<u32>(light.directional_shadows.filter) : 1u,
					.cascade_blend_fraction = light.directional_shadows.cascade_blend_fraction,
				};

				_shadow_cull_views.push_back({.frustum = shadow_frustum});
				_shadow_views.push_back({
					.texture		= allocation->texture,
					.texture_index	= allocation->texture_index,
					.light_index	= light_index,
					.gpu_view_index = gpu_view_index,
					.batch_offset	= 0,
					.batch_count	= 0,
					.resolution		= {resolution, resolution},
					.layer_index	= layer,
					.light_type		= light.type,
				});
			}
		}

		shadow_context.end_allocations();

		const u32 total_views = 1u + static_cast<u32>(_shadow_views.size());
		views_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_view_t) * total_views);

		if (!_shadow_views.empty())
			shadow_views_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_shadow_view_t) * _shadow_views.size());
	}

	void stock_world_renderer_v2_prepare_t::prepare_entities_and_bones(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		SFG_ASSERT(snapshot.entities.size() <= core.get_entity_max());
		SFG_ASSERT(snapshot.bones.size() <= core.get_bone_max());

		buffer_t& entities_buffer = core.get_entities_buffer(frame_index);
		buffer_t& bones_buffer	  = core.get_bones_buffer(frame_index);

		auto* gpu_entities = reinterpret_cast<stock_world_renderer_v2_gpu_entity_t*>(entities_buffer.get_mapped());
		auto* gpu_bones	   = reinterpret_cast<stock_world_renderer_v2_gpu_bone_t*>(bones_buffer.get_mapped());

		_entity_models.resize(snapshot.entities.size());

		if (_motion_off)
		{
			for (u32 i = 0; i < snapshot.entities.size(); ++i)
			{
				const stock_world_renderer_v2_entity_t& entity = snapshot.entities[i];
				const vec3f_t							pos	   = vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
				const quat_t							rot	   = quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
				const vec3f_t							scale  = vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
				const mat4x3_t							model  = mat4x3_t::transform(pos, rot, scale);

				_entity_models[i] = model;
				gpu_entities[i]	  = {
					.model		   = model,
					.normal_matrix = model.to_linear3x3().inversed().transposed(),
					.entity_id	   = entity.entity_id,
					.render_id	   = i,
					.flags		   = 0,
				};
			}

			if (!snapshot.bones.empty())
				SFG_MEMCPY(gpu_bones, snapshot.bones.data(), sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());

			if (!snapshot.entities.empty())
				entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_entity_t) * snapshot.entities.size());

			if (!snapshot.bones.empty())
				bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());

			return;
		}

		buffer_t& previous_entities_buffer = core.get_previous_entities_buffer(frame_index);
		buffer_t& previous_bones_buffer	   = core.get_previous_bones_buffer(frame_index);

		auto* gpu_prev_entities = reinterpret_cast<stock_world_renderer_v2_gpu_entity_previous_t*>(previous_entities_buffer.get_mapped());
		auto* gpu_prev_bones	= reinterpret_cast<stock_world_renderer_v2_gpu_bone_previous_t*>(previous_bones_buffer.get_mapped());

		u32 max_entity_id = 0;

		for (const stock_world_renderer_v2_entity_t& entity : snapshot.entities)
		{
			if (entity.entity_id >= max_entity_id)
				max_entity_id = entity.entity_id + 1;
		}

		if (max_entity_id > _entity_history.size())
			_entity_history.resize(max_entity_id);

		for (u32 i = 0; i < snapshot.entities.size(); ++i)
		{
			const stock_world_renderer_v2_entity_t& entity = snapshot.entities[i];
			const vec3f_t							pos	   = vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
			const quat_t							rot	   = quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
			const vec3f_t							scale  = vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
			const mat4x3_t							model  = mat4x3_t::transform(pos, rot, scale);

			_entity_models[i] = model;
			gpu_entities[i]	  = {
				.model		   = model,
				.normal_matrix = model.to_linear3x3().inversed().transposed(),
				.entity_id	   = entity.entity_id,
				.render_id	   = i,
				.flags		   = 0,
			};

			entity_history_t& previous = _entity_history[entity.entity_id];
			const bool		  valid	   = _history_valid && previous.seen == _frame - 1 && previous.guid == entity.guid;

			gpu_prev_entities[i].model = valid ? previous.gpu.model : model;
			previous.guid			   = entity.guid;
			previous.gpu.model		   = model;
			previous.seen			   = _frame;
		}

		if (!snapshot.bones.empty())
			SFG_MEMCPY(gpu_bones, snapshot.bones.data(), sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());

		for (const stock_world_renderer_v2_skin_t& skin : snapshot.skins)
		{
			const stock_world_renderer_v2_entity_t& entity		  = snapshot.entities[skin.entity_index];
			entity_history_t&						previous	  = _entity_history[entity.entity_id];
			const bool								same_mesh	  = previous.skin.mesh_handle == skin.mesh_handle;
			const bool								same_skeleton = previous.skin.skeleton == skin.skeleton && previous.skin.bone_count == skin.bone_count;
			const bool								valid		  = _history_valid && previous.skin_seen == _frame - 1 && previous.guid == entity.guid && same_mesh && same_skeleton;

			if (valid)
				SFG_MEMCPY(gpu_prev_bones + skin.bone_offset, _bone_history.data() + previous.skin.bone_offset, sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * skin.bone_count);
			else
				SFG_MEMCPY(gpu_prev_bones + skin.bone_offset, snapshot.bones.data() + skin.bone_offset, sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * skin.bone_count);

			previous.skin	   = skin;
			previous.skin_seen = _frame;
		}

		_bone_history.resize(snapshot.bones.size());

		if (!snapshot.bones.empty())
			SFG_MEMCPY(_bone_history.data(), snapshot.bones.data(), sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * snapshot.bones.size());

		if (!snapshot.entities.empty())
		{
			entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_entity_t) * snapshot.entities.size());
			previous_entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_entity_previous_t) * snapshot.entities.size());
		}

		if (!snapshot.bones.empty())
		{
			bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());
			previous_bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * snapshot.bones.size());
		}
	}

	void stock_world_renderer_v2_prepare_t::prepare_materials(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		SFG_ASSERT(snapshot.materials.size() <= core.get_material_max());

		if (snapshot.materials.empty())
			return;

		const render_resources_t& render_resources = render_resources_t::get();
		buffer_t&				  materials_buffer = core.get_materials_buffer(frame_index);
		auto*					  gpu_materials	   = reinterpret_cast<stock_world_renderer_v2_gpu_material_t*>(materials_buffer.get_mapped());

		for (u32 i = 0; i < snapshot.materials.size(); ++i)
		{
			const stock_world_renderer_v2_material_t& mat	  = snapshot.materials[i];
			stock_world_renderer_v2_gpu_material_t	  gpu_mat = {};

			const render_resource_handle_t param_buf = mat.material_buffers[frame_index];
			gpu_mat.parameter_buffer_index			 = param_buf.is_null() ? NULL_GPU_INDEX : render_resources.get_resource_gpu_index(param_buf);
			gpu_mat.texture_count					 = mat.texture_count;
			gpu_mat.flags							 = stock_world_renderer_v2_gpu_material_flag_none;

			if (mat.double_sided != 0)
				gpu_mat.flags |= stock_world_renderer_v2_gpu_material_flag_double_sided;

			if (mat.use_alpha_cutoff != 0)
				gpu_mat.flags |= stock_world_renderer_v2_gpu_material_flag_alpha_cutoff;

			for (u32 j = 0; j < mat.texture_count; ++j)
			{
				gpu_mat.texture_indices[j] = render_resources.get_texture_gpu_index(mat.material_textures[j], 0);

				const u32 sampler_idx = render_resources.get_sampler_gpu_index(mat.material_samplers[j]);
				SFG_ASSERT(sampler_idx <= UINT16_MAX);

				const u32 shift = (j & 1u) * 16u;
				u32&	  slot	= gpu_mat.packed_sampler_indices[j >> 1];
				slot			= (slot & ~(0xFFFFu << shift)) | ((sampler_idx & 0xFFFFu) << shift);
			}

			gpu_materials[i] = gpu_mat;
		}

		materials_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_material_t) * snapshot.materials.size());
	}

	void stock_world_renderer_v2_prepare_t::prepare_draws(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_depth_batches.resize(0);
		_gbuffer_batches.resize(0);
		_shadow_batches.resize(0);
		_mesh_instance_count = 0;

		if (snapshot.mesh_draws.empty())
			return;

		SFG_ASSERT(snapshot.mesh_draws.size() <= core.get_mesh_draw_max());

		const render_resources_t& render_resources = render_resources_t::get();
		const mat4x4_t&			  view_mat		   = main_view.view;
		const f32				  safe_near		   = math::max(main_view.near_plane, 0.001f);
		const f32				  safe_far		   = math::max(main_view.far_plane, safe_near + 0.001f);
		const u32				  near_bits		   = std::bit_cast<u32>(safe_near);
		const bool				  has_shadows	   = !_shadow_light_groups.empty();

		frame_vector_t<mesh_sort_item_t>   depth_items	 = {};
		frame_vector_t<mesh_sort_item_t>   gbuffer_items = {};
		frame_vector_t<shadow_sort_item_t> shadow_items	 = {};
		depth_items.reserve(snapshot.mesh_draws.size());
		gbuffer_items.reserve(snapshot.mesh_draws.size());

		if (has_shadows)
			shadow_items.reserve(snapshot.mesh_draws.size() * 2u);

		for (u32 i = 0; i < snapshot.mesh_draws.size(); ++i)
		{
			const stock_world_renderer_v2_mesh_draw_t& draw = snapshot.mesh_draws[i];

			const bool wants_depth	 = (draw.pass_mask & stock_world_renderer_v2_pass_flag_depth) != 0;
			const bool wants_gbuffer = (draw.pass_mask & stock_world_renderer_v2_pass_flag_gbuffer) != 0;
			const bool wants_shadow	 = has_shadows && (draw.pass_mask & stock_world_renderer_v2_pass_flag_shadow) != 0;

			if (!wants_depth && !wants_gbuffer && !wants_shadow)
				continue;

			if ((draw.flags & stock_world_renderer_v2_renderable_flag_view_model) != 0)
				continue;

			if (draw.index_count == 0 || draw.mesh_handle.is_null())
				continue;

			const render_mesh_allocation_t& alloc = render_resources.get_mesh(draw.mesh_handle);

			if (!alloc.is_valid())
				continue;

			const vec3f_t local_center = (draw.aabb.bounds_min + draw.aabb.bounds_max) * 0.5f;
			const vec3f_t local_extent = (draw.aabb.bounds_max - draw.aabb.bounds_min) * 0.5f;

			vec3f_t world_center = local_center;
			vec3f_t half_axis_x	 = {local_extent.x, 0.0f, 0.0f};
			vec3f_t half_axis_y	 = {0.0f, local_extent.y, 0.0f};
			vec3f_t half_axis_z	 = {0.0f, 0.0f, local_extent.z};

			if ((draw.flags & stock_world_renderer_v2_renderable_flag_world_space_aabb) == 0)
			{
				const mat4x3_t& model = _entity_models[draw.entity_index];
				world_center		  = model * local_center;
				half_axis_x			  = model.get_column(0) * local_extent.x;
				half_axis_y			  = model.get_column(1) * local_extent.y;
				half_axis_z			  = model.get_column(2) * local_extent.z;
			}

			const bool has_bounds	= !draw.aabb.is_empty();
			const bool visible_main = (wants_depth || wants_gbuffer) && (!has_bounds || frustum_t::test(main_view.frustum, world_center, half_axis_x, half_axis_y, half_axis_z) != frustum_result::outside);

			if (!visible_main && !wants_shadow)
				continue;

			const stock_world_renderer_v2_material_t& mat			  = snapshot.materials[draw.material_index];
			const stock_world_renderer_v2_shader_t&	  shader		  = snapshot.shaders[draw.shader_index];
			const bool								  is_alpha_cutoff = mat.use_alpha_cutoff != 0;

			bitmask_t<u32> surface_flags = 0;
			surface_flags.set(shader_variant_flags_alpha_cutoff, is_alpha_cutoff);
			surface_flags.set(shader_variant_flags_double_sided, mat.double_sided != 0);
			surface_flags.set(shader_variant_flags_skinned, draw.skinning_index != UINT32_MAX);

			const u32 start_index	= alloc.index_offset + draw.start_index;
			const u32 vertex_offset = alloc.vertex_offset + draw.start_vertex;

			if (visible_main)
			{
				if (wants_depth)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_z_prepass);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						u32 depth_bucket = 0;

						if (!is_alpha_cutoff)
						{
							const f32 view_depth = -(view_mat[2] * world_center.x + view_mat[6] * world_center.y + view_mat[10] * world_center.z + view_mat[14]);
							depth_bucket		 = quantize_depth_bucket(view_depth, safe_near, safe_far, near_bits);
						}

						depth_items.push_back({
							.sort_key	   = make_depth_sort_key(is_alpha_cutoff, depth_bucket, pipeline, start_index),
							.pipeline	   = pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
						});
					}
				}

				if (wants_gbuffer)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_gbuffer);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						gbuffer_items.push_back({
							.sort_key	   = make_gbuffer_sort_key(is_alpha_cutoff, pipeline, start_index),
							.pipeline	   = pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
						});
					}
				}
			}

			if (wants_shadow)
			{
				const f32	 obj_radius			 = has_bounds ? math::sqrt(half_axis_x.magnitude_sqr() + half_axis_y.magnitude_sqr() + half_axis_z.magnitude_sqr()) : 0.0f;
				gfx_handle_t shadow_pipeline	 = {};
				bool		 shadow_pso_resolved = false;

				for (const shadow_light_group_t& group : _shadow_light_groups)
				{
					if (group.is_directional == 0 && has_bounds)
					{
						const vec3f_t delta	   = world_center - group.pos;
						const f32	  max_dist = group.range + obj_radius;

						if (delta.magnitude_sqr() > max_dist * max_dist)
							continue;
					}

					const u32 view_end = static_cast<u32>(group.view_offset) + static_cast<u32>(group.view_count);

					for (u32 v = group.view_offset; v < view_end; ++v)
					{
						if (has_bounds && frustum_t::test(_shadow_cull_views[v].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result::outside)
							continue;

						if (!shadow_pso_resolved)
						{
							shadow_pso_resolved						  = true;
							const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_z_prepass | shader_variant_flags_shadow_rendering);
							shadow_pipeline							  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);
						}

						if (shadow_pipeline.is_null())
							break;

						shadow_items.push_back({
							.sort_key	   = make_shadow_sort_key(v, is_alpha_cutoff, shadow_pipeline, start_index),
							.pipeline	   = shadow_pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
							.shadow_view   = static_cast<u16>(v),
						});
					}

					if (shadow_pso_resolved && shadow_pipeline.is_null())
						break;
				}
			}
		}

		const u32 total_instances = static_cast<u32>(depth_items.size() + gbuffer_items.size() + shadow_items.size());

		if (total_instances == 0)
			return;

		SFG_ASSERT(total_instances <= core.get_mesh_instance_max());

		buffer_t& mesh_instances_buffer = core.get_mesh_instances_buffer(frame_index);
		auto*	  gpu_instances			= reinterpret_cast<stock_world_renderer_v2_gpu_mesh_instance_t*>(mesh_instances_buffer.get_mapped());

		u32 instance_cursor = 0;
		build_draw_batches(depth_items, snapshot, gpu_instances, instance_cursor, _depth_batches);
		build_draw_batches(gbuffer_items, snapshot, gpu_instances, instance_cursor, _gbuffer_batches);
		build_shadow_batches(shadow_items, snapshot, gpu_instances, instance_cursor, _shadow_batches, _shadow_views);

		_mesh_instance_count = instance_cursor;
		mesh_instances_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_mesh_instance_t) * _mesh_instance_count);
	}

	void stock_world_renderer_v2_prepare_t::prepare_scene_cbv(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index)
	{
		ZoneScoped;

		const render_resources_t&			   render_resources = render_resources_t::get();
		const render_resources_mesh_context_t& mesh_context		= render_resources.get_mesh_context();
		const vec2u16_t						   size				= core.get_size();

		stock_world_renderer_v2_gpu_scene_t scene = {};
		scene.views_buffer						  = core.get_views_buffer(frame_index).get_index();
		scene.entities_buffer					  = core.get_entities_buffer(frame_index).get_index();
		scene.materials_buffer					  = core.get_materials_buffer(frame_index).get_index();
		scene.mesh_instances_buffer				  = core.get_mesh_instances_buffer(frame_index).get_index();
		scene.static_vertices_buffer			  = mesh_context.get_static_vertices_srv();
		scene.skinned_vertices_buffer			  = mesh_context.get_skinned_vertices_srv();
		scene.bones_buffer						  = core.get_bones_buffer(frame_index).get_index();
		scene.previous_entities_buffer			  = core.get_previous_entities_buffer(frame_index).get_index();
		scene.previous_bones_buffer				  = core.get_previous_bones_buffer(frame_index).get_index();
		scene.main_view_index					  = 0;
		scene.view_count						  = 1u + static_cast<u32>(_shadow_views.size());
		scene.entity_count						  = static_cast<u32>(snapshot.entities.size());
		scene.shadow_views_buffer				  = core.get_shadow_context().get_shadow_views_buffer(frame_index).get_index();
		scene.depth_texture						  = core.get_depth_texture_index(frame_index);
		scene.gbuffer_albedo_texture			  = core.get_gbuffer_albedo_index(frame_index);
		scene.gbuffer_normal_texture			  = core.get_gbuffer_normal_index(frame_index);
		scene.gbuffer_orm_texture				  = core.get_gbuffer_orm_index(frame_index);
		scene.gbuffer_emissive_texture			  = core.get_gbuffer_emissive_index(frame_index);
		scene.brdf_lut_texture					  = render_resources.get_texture_gpu_index(render_resources.get_brdf_lut(), 0);
		scene.material_count					  = static_cast<u32>(snapshot.materials.size());
		scene.gi.previous_view_proj				  = (!_motion_off && _history_valid) ? _previous_view_proj : main_view.view_proj;
		scene.gi.size[0]						  = size.x;
		scene.gi.size[1]						  = size.y;
		scene.gi.reset_history					  = (!_motion_off && _history_valid) ? 0u : 1u;

		core.get_scene_cbv(frame_index).buffer_data(0, &scene, sizeof(scene));
	}
}
