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

#include "stock_world_renderer_util.hpp"
#include "world_renderer_view.hpp"
#include "stock_world_renderer_gpu_bone.hpp"
#include "stock_world_renderer_gpu_entity.hpp"
#include "stock_world_renderer_gpu_light.hpp"
#include "stock_world_renderer_gpu_reflection_probe.hpp"
#include "stock_world_renderer_draw_common.hpp"
#include "stock_world_renderer_context.hpp"
#include "stock_world_renderer_reflection_context.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/shadow_util.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/math/math.hpp"
#include "core/math/mat3x3.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include <tracy/Tracy.hpp>

namespace sfg
{
	static const vec3f_t STOCK_WORLD_RENDERER_CUBEMAP_FACE_DIRECTIONS[STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT] = {vec3f_t::right, -vec3f_t::right, vec3f_t::up, -vec3f_t::up, vec3f_t::forward, -vec3f_t::forward};
	static const vec3f_t STOCK_WORLD_RENDERER_CUBEMAP_FACE_UPS[STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT]		  = {vec3f_t::up, vec3f_t::up, -vec3f_t::forward, vec3f_t::forward, vec3f_t::up, vec3f_t::up};

	void stock_world_renderer_util_t::prep_entity_buffer(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, stock_world_renderer_prep_data_t& prep_data, f32 interpolation_alpha, u8 frame_index)
	{
		ZoneScoped;

		// prep entity buffer.
		SFG_ASSERT(snapshot.entities.size() <= ctx.get_core_context().get_entity_max());

		stock_world_renderer_gpu_entity_t* entity_buffer = reinterpret_cast<stock_world_renderer_gpu_entity_t*>(ctx.get_core_context().get_mapped_entity_buffer(frame_index));
		prep_data.entities.resize(0);
		prep_data.entities.reserve(snapshot.entities.size());

		for (size_t i = 0; i < snapshot.entities.size(); ++i)
		{
			const stock_world_renderer_entity_t& entity	 = snapshot.entities[i];
			const vec3f_t						 pos	 = vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
			const quat_t						 rot	 = quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
			const vec3f_t						 scale	 = vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
			const mat4x3_t						 model	 = mat4x3_t::transform(pos, rot, scale);
			const vec3f_t						 forward = rot.get_forward();

			prep_data.entities.push_back({.model = model});
			entity_buffer[i] = {
				.model		   = model,
				.normal_matrix = model.to_linear3x3().inversed().transposed(),
				.position	   = vec4f_t(pos.x, pos.y, pos.z, static_cast<f32>(entity.render_id)),
				.forward	   = vec4f_t(forward.x, forward.y, forward.z, 0.0f),
			};
		}

		if (snapshot.entities.size() != 0)
		{
			gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
														{
															.source		 = ctx.get_core_context().get_entity_staging(frame_index),
															.destination = ctx.get_core_context().get_entity_buffer(frame_index),
															.size		 = sizeof(stock_world_renderer_gpu_entity_t) * snapshot.entities.size(),
														});
		}
	}

	void stock_world_renderer_util_t::prep_bone_buffer(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index)
	{
		ZoneScoped;

		// prep bone buffer.
		SFG_ASSERT(snapshot.bones.size() <= ctx.get_core_context().get_bone_max());

		stock_world_renderer_gpu_bone_t* bone_buffer = reinterpret_cast<stock_world_renderer_gpu_bone_t*>(ctx.get_core_context().get_mapped_bone_buffer(frame_index));

		for (size_t i = 0; i < snapshot.bones.size(); ++i)
			bone_buffer[i] = snapshot.bones[i].gpu_bone;

		if (snapshot.bones.size() != 0)
		{
			gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
														{
															.source		 = ctx.get_core_context().get_bone_staging(frame_index),
															.destination = ctx.get_core_context().get_bone_buffer(frame_index),
															.size		 = sizeof(stock_world_renderer_gpu_bone_t) * snapshot.bones.size(),
														});
		}
	}

	void stock_world_renderer_util_t::prep_shadows(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, stock_world_renderer_prep_data_t& prep_data, const world_renderer_view_t& main_camera_view, f32 interpolation_alpha)
	{
		ZoneScoped;

		const engine_shadow_settings_t&		   shadows		  = snapshot.shadows;
		stock_world_renderer_shadow_context_t& shadow_context = ctx.get_core_context().get_shadow_context();

		prep_data.shadow_views.resize(0);

		shadow_context.begin_allocations();

		// select quality metrics
		u64 shadow_texels	 = 0;
		f32 quality_scale	 = 1.0f;
		u16 quality_view_max = shadows.max_views;

		switch (snapshot.quality_level)
		{
		case engine_quality_level_e::low:
			quality_scale	 = 0.5f;
			quality_view_max = math::min<u16>(quality_view_max, 12);
			break;
		case engine_quality_level_e::medium:
			quality_scale	 = 0.75f;
			quality_view_max = math::min<u16>(quality_view_max, 24);
			break;
		case engine_quality_level_e::high:
			break;
		case engine_quality_level_e::ultra:
			quality_scale = 2.0f;
			break;
		}

		const u16 shadow_view_max	  = math::min(shadow_context.get_view_max(), quality_view_max);
		const u64 shadow_texel_budget = static_cast<u64>(static_cast<double>(shadows.memory_budget_mb) * (1024.0 * 1024.0 / 4.0) * quality_scale);
		const f32 shadow_distance	  = shadows.shadow_distance * quality_scale;

		for (u32 light_index = 0; light_index < snapshot.lights.size() && prep_data.shadow_views.size() < shadow_view_max; ++light_index)
		{
			const stock_world_renderer_light_t& light = snapshot.lights[light_index];

			if (light.cast_shadows == 0)
				continue;

			const vec3f_t pos			  = vec3f_t::lerp(light.prev_pos, light.pos, interpolation_alpha);
			const quat_t  rot			  = quat_t::slerp(light.prev_rot, light.rot, interpolation_alpha);
			const f32	  camera_distance = vec3f_t::distance(pos, main_camera_view.pos);

			if (light.type != static_cast<u8>(stock_world_renderer_light_type_e::directional) && camera_distance - light.range > shadow_distance)
				continue;

			const f32 shadow_fade = light.type == static_cast<u8>(stock_world_renderer_light_type_e::directional)
										? 1.0f
										: 1.0f - math::clamp((camera_distance - light.range - (shadow_distance - shadows.shadow_fade_distance)) / math::max(shadows.shadow_fade_distance, 0.001f), 0.0f, 1.0f);

			u16 resolution = static_cast<u16>(math::clamp<u32>(light.shadow_resolution, shadows.min_resolution, shadows.max_resolution));
			f32 projected  = 0.0f;

			// calc dyn resolution based off distance.
			if (light.type != static_cast<u8>(stock_world_renderer_light_type_e::directional))
			{
				projected = light.range * static_cast<f32>(ctx.get_core_context().get_size().y) / math::max(camera_distance, 0.1f);

				while (resolution > shadows.min_resolution && projected < static_cast<f32>(resolution) * 0.5f)
					resolution = static_cast<u16>(resolution / 2);

				const stock_world_renderer_shadow_allocation_t* current = shadow_context.find_allocation(light.stable_id, light.type);

				if (current != nullptr && current->resolution.x >= shadows.min_resolution && current->resolution.x <= shadows.max_resolution)
				{
					if (resolution > current->resolution.x && projected < static_cast<f32>(current->resolution.x) * 0.75f)
						resolution = current->resolution.x;
					else if (resolution < current->resolution.x && projected > static_cast<f32>(current->resolution.x) * 0.35f)
						resolution = current->resolution.x;
				}
			}

			// figure out shadow faces & required texels.
			u8 layer_count = 1;

			if (light.type == static_cast<u8>(stock_world_renderer_light_type_e::point))
				layer_count = 6;
			else if (light.type == static_cast<u8>(stock_world_renderer_light_type_e::directional))
				layer_count = light.directional_shadows.cascade_count;
			else if (light.type == static_cast<u8>(stock_world_renderer_light_type_e::area) && (light.flags & 1u) != 0)
				layer_count = 2;

			const u64 requested_texels = static_cast<u64>(resolution) * resolution * layer_count;

			if (shadow_texels + requested_texels > shadow_texel_budget || prep_data.shadow_views.size() + layer_count > shadow_view_max)
				continue;

			stock_world_renderer_shadow_allocation_t* allocation = shadow_context.get_or_create_allocation(light.stable_id, light.type, {resolution, resolution}, layer_count);

			if (allocation == nullptr)
				continue;

			shadow_texels += requested_texels;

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

				if (light.type == static_cast<u8>(stock_world_renderer_light_type_e::spot))
				{
					light_view = mat4x4_t::view(rot, pos);
					light_proj = mat4x4_t::perspective(light.outer_cone_degrees * 2.0f, 1.0f, light.shadow_near_plane, light.range);
				}
				else if (light.type == static_cast<u8>(stock_world_renderer_light_type_e::point))
				{
					light_view = mat4x4_t::look_at(pos, pos + STOCK_WORLD_RENDERER_CUBEMAP_FACE_DIRECTIONS[layer], STOCK_WORLD_RENDERER_CUBEMAP_FACE_UPS[layer]);
					light_proj = mat4x4_t::perspective(90.0f, 1.0f, light.shadow_near_plane, light.range);
				}
				else if (light.type == static_cast<u8>(stock_world_renderer_light_type_e::area))
				{
					const vec3f_t forward = layer == 0 ? rot.get_forward() : -rot.get_forward();
					const f32	  fov	  = math::clamp(light.area_shadow_fov_degrees, 10.0f, 175.0f);
					light_view			  = mat4x4_t::look_at(pos, pos + forward, rot.get_up());
					light_proj			  = mat4x4_t::perspective(fov, 1.0f, light.shadow_near_plane, light.range);
				}
				else
				{
					const f32 n	 = main_camera_view.near_plane;
					const f32 f	 = math::min(main_camera_view.far_plane, shadow_distance);
					split_near	 = shadow_util_t::get_directional_split_depth(light.directional_shadows, n, f, layer, layer_count);
					split_far	 = shadow_util_t::get_directional_split_depth(light.directional_shadows, n, f, layer + 1, layer_count);
					f32 fit_near = split_near;

					if (layer != 0)
					{
						const f32 previous_near = shadow_util_t::get_directional_split_depth(light.directional_shadows, n, f, layer - 1, layer_count);
						fit_near -= (split_near - previous_near) * light.directional_shadows.cascade_blend_fraction;
					}

					const mat4x4_t				 cascade_proj = mat4x4_t::perspective_reverse_z(snapshot.main_view.fov_degrees, static_cast<f32>(ctx.get_core_context().get_size().x) / ctx.get_core_context().get_size().y, fit_near, split_far);
					inplace_vector_t<vec4f_t, 8> corners	  = {};
					vec3f_t						 center		  = vec3f_t::zero;
					shadow_util_t::get_world_space_ndc((cascade_proj * main_camera_view.view).inverse(), corners, center);

					const vec3f_t forward = rot.get_forward();
					vec2f_t		  texel	  = vec2f_t::zero;
					shadow_util_t::get_stable_directional_matrices(light_view, light_proj, forward, corners, center, {resolution, resolution}, shadow_distance, light.directional_shadows.filter_radius, texel, projection_near, projection_far);
					light_view_pos = light_view.inverse().get_translation();
					texel_world	   = math::max(texel.x, texel.y);
				}

				const mat4x4_t view_proj = light_proj * light_view;

				// this for culling
				const stock_world_renderer_prep_view_t prep_view = {
					.view			   = light_view,
					.view_proj		   = view_proj,
					.inv_view		   = light_view.inverse(),
					.inv_view_proj	   = view_proj.inverse(),
					.frustum		   = frustum_t::extract(view_proj),
					.camera_pos		   = vec4f_t(light_view_pos.x, light_view_pos.y, light_view_pos.z, 1.0f),
					.viewport_size	   = vec2f_t(resolution, resolution),
					.inv_viewport_size = vec2f_t(1.0f / resolution, 1.0f / resolution),
					.near_plane		   = projection_near,
					.far_plane		   = projection_far,
					.queue_flags	   = stock_world_renderer_queue_flag_shadow,
				};

				const u16 cull_view_index = prep_data.add_view(prep_view);

				// this for rendering
				prep_data.shadow_views.push_back({.resolution	   = {resolution, resolution},
												  .texture		   = allocation->texture,
												  .texture_index   = allocation->texture_index,
												  .light_index	   = light_index,
												  .split_near	   = split_near,
												  .split_far	   = split_far,
												  .near_plane	   = projection_near,
												  .far_plane	   = projection_far,
												  .texel_world	   = texel_world,
												  .fade			   = shadow_fade,
												  .cull_view_index = cull_view_index,
												  .view_index	   = layer,
												  .type			   = light.type});
			}
		}

		shadow_context.end_allocations();
	}

	void stock_world_renderer_util_t::prep_shadow_buffer(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, u8 frame_index)
	{
		ZoneScoped;

		// shadow buffer prep
		const engine_shadow_settings_t&		   shadows		  = snapshot.shadows;
		stock_world_renderer_shadow_context_t& shadow_context = ctx.get_core_context().get_shadow_context();

		for (u32 view_index = 0; view_index < prep_data.shadow_views.size(); ++view_index)
		{
			const stock_world_renderer_shadow_view_t& view		= prep_data.shadow_views[view_index];
			const stock_world_renderer_prep_view_t&	  prep_view = prep_data.views[view.cull_view_index];
			const stock_world_renderer_light_t&		  light		= snapshot.lights[view.light_index];

			// what lighting code uses to shade shadows.
			const f32									 depth_range = math::max(view.far_plane - view.near_plane, 0.001f);
			const stock_world_renderer_gpu_shadow_view_t gpu_view	 = {
				.view_proj				= prep_view.view_proj,
				.params0				= {view.split_near, view.split_far, view.near_plane, view.far_plane},
				.params1				= {1.0f / view.resolution.x, 1.0f / view.resolution.y, view.texel_world, 1.0f / depth_range},
				.params2				= {light.shadow_bias, light.shadow_normal_bias, view.fade, shadows.shadow_fade_distance},
				.texture_index			= view.texture_index,
				.slice					= view.view_index,
				.filter_radius			= light.type == static_cast<u8>(stock_world_renderer_light_type_e::directional) ? light.directional_shadows.filter_radius : 1u,
				.cascade_blend_fraction = light.directional_shadows.cascade_blend_fraction,
			};

			SFG_MEMCPY(shadow_context.get_mapped_views(frame_index) + view_index * sizeof(stock_world_renderer_gpu_shadow_view_t), &gpu_view, sizeof(stock_world_renderer_gpu_shadow_view_t));

			// what shadow rendering uses as perspective
			const stock_world_renderer_render_pass_data_view_gpu_t shadow_pass_data = {
				.view								 = prep_view.view,
				.view_proj							 = prep_view.view_proj,
				.inv_view							 = prep_view.inv_view,
				.inv_view_proj						 = prep_view.inv_view_proj,
				.camera_pos							 = prep_view.camera_pos,
				.cluster_depth						 = prep_view.cluster_depth,
				.cluster_dims						 = {prep_view.cluster_dims[0], prep_view.cluster_dims[1], prep_view.cluster_dims[2], prep_view.cluster_dims[3]},
				.viewport_size						 = prep_view.viewport_size,
				.inv_viewport_size					 = prep_view.inv_viewport_size,
				.near_plane							 = prep_view.near_plane,
				.far_plane							 = prep_view.far_plane,
				.depth_texture_index				 = prep_view.depth_texture_index,
				.cluster_buffer_offset				 = prep_view.cluster_buffer_offset,
				.cluster_light_indices_buffer_offset = prep_view.cluster_light_indices_buffer_offset,
				.cluster_light_capacity				 = prep_view.cluster_light_capacity,
			};

			SFG_MEMCPY(shadow_context.get_mapped_view_data(frame_index, static_cast<u16>(view_index)), &shadow_pass_data, sizeof(stock_world_renderer_render_pass_data_view_gpu_t));
		}

		if (prep_data.shadow_views.size() != 0)
		{
			gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
														{
															.source		 = shadow_context.get_view_staging(frame_index),
															.destination = shadow_context.get_view_buffer(frame_index),
															.size		 = sizeof(stock_world_renderer_gpu_shadow_view_t) * prep_data.shadow_views.size(),
														});
		}
	}

	void stock_world_renderer_util_t::prep_light_buffer(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, f32 interpolation_alpha, u8 frame_index, u32 (&light_counts)[4])
	{
		ZoneScoped;

		// light buffer prep.
		SFG_ASSERT(snapshot.lights.size() <= ctx.get_core_context().get_light_max());

		stock_world_renderer_gpu_light_t* light_buffer = reinterpret_cast<stock_world_renderer_gpu_light_t*>(ctx.get_core_context().get_mapped_light_buffer(frame_index));

		for (size_t i = 0; i < snapshot.lights.size(); ++i)
		{
			const stock_world_renderer_light_t& light = snapshot.lights[i];

			SFG_ASSERT(light.type < static_cast<u32>(stock_world_renderer_light_type_e::count));
			++light_counts[light.type];

			const vec3f_t pos					  = vec3f_t::lerp(light.prev_pos, light.pos, interpolation_alpha);
			const quat_t  rot					  = quat_t::slerp(light.prev_rot, light.rot, interpolation_alpha);
			const vec3f_t forward				  = rot.get_forward();
			const vec3f_t right					  = rot.get_right();
			f32			  param0				  = 0.0f;
			f32			  param1				  = 0.0f;
			f32			  cookie_projection_scale = 0.0f;

			if (light.type == static_cast<u32>(stock_world_renderer_light_type_e::spot))
			{
				param0 = math::cos(math::degrees_to_radians(light.inner_cone_degrees));
				param1 = math::cos(math::degrees_to_radians(light.outer_cone_degrees));

				if (!light.cookie_texture.is_null())
				{
					const f32 cookie_half_angle = math::clamp(math::max(light.inner_cone_degrees, light.outer_cone_degrees), 0.1f, 89.9f);

					cookie_projection_scale = 0.5f / math::tan(math::degrees_to_radians(cookie_half_angle));
				}
			}
			else if (light.type == static_cast<u32>(stock_world_renderer_light_type_e::area))
			{
				param0 = light.area_height * ((light.flags & 1u) != 0 ? -0.5f : 0.5f);
				param1 = light.area_width * 0.5f;
			}

			u32 shadow_offset = UINT32_MAX;
			u32 shadow_count  = 0;

			for (u32 view_index = 0; view_index < prep_data.shadow_views.size(); ++view_index)
			{
				if (prep_data.shadow_views[view_index].light_index != i)
					continue;

				if (shadow_offset == UINT32_MAX)
					shadow_offset = view_index;

				++shadow_count;
			}

			light_buffer[i] = {
				.position_range			 = {pos.x, pos.y, pos.z, light.range},
				.direction_param0		 = {forward.x, forward.y, forward.z, param0},
				.right_param1			 = {right.x, right.y, right.z, param1},
				.color_intensity		 = {light.color.x, light.color.y, light.color.z, light.intensity},
				.shadow					 = {shadow_offset, shadow_count},
				.cookie_texture_index	 = light.cookie_texture.is_null() ? NULL_GPU_INDEX : render_resources_t::get().get_texture_gpu_index(light.cookie_texture, 0),
				.cookie_projection_scale = cookie_projection_scale,
			};
		}

		if (snapshot.lights.size() != 0)
		{
			gfx_backend&	   backend = gfx_backend::get();
			const gfx_handle_t cmd	   = ctx.get_core_context().get_command_buffer_clustered_lighting(frame_index);

			backend.cmd_copy_resource_region(cmd,
											 {
												 .source	  = ctx.get_core_context().get_light_staging(frame_index),
												 .destination = ctx.get_core_context().get_light_buffer(frame_index),
												 .size		  = sizeof(stock_world_renderer_gpu_light_t) * snapshot.lights.size(),
											 });

			const barrier_t light_read{
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource_t	 = ctx.get_core_context().get_light_buffer(frame_index),
				.flags		 = barrier_flags::baf_is_resource,
			};

			backend.cmd_barrier(cmd, {.barriers = &light_read, .barrier_count = 1});
		}
	}

	void stock_world_renderer_util_t::prep_probe(stock_world_renderer_reflection_context_t&		reflection_context,
												 stock_world_renderer_reflection_allocation_t&	allocation,
												 const stock_world_renderer_reflection_probe_t& reflection_probe,
												 stock_world_renderer_prep_data_t&				prep_data,
												 f32											interpolation_alpha,
												 u8												frame_index,
												 u32											cluster_buffer_offset,
												 u32											cluster_light_indices_buffer_offset,
												 u16*											out_cull_view_indices)
	{
		ZoneScoped;

		const vec3f_t  pos				 = vec3f_t::lerp(reflection_probe.prev_pos, reflection_probe.pos, interpolation_alpha);
		const quat_t   rot				 = quat_t::slerp(reflection_probe.prev_rot, reflection_probe.rot, interpolation_alpha);
		const f32	   far_plane		 = math::max(reflection_probe.far_plane, reflection_probe.near_plane + 0.01f);
		const u32	   cluster_count_x	 = (static_cast<u32>(allocation.resolution) + STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE - 1) / STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE;
		const u32	   cluster_count_y	 = cluster_count_x;
		const u32	   cluster_count	 = cluster_count_x * cluster_count_y * STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT;
		const f32	   cluster_log_scale = STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT / std::log2(far_plane / reflection_probe.near_plane);
		const f32	   cluster_log_bias	 = -std::log2(reflection_probe.near_plane) * cluster_log_scale;
		const mat4x4_t projection		 = mat4x4_t::perspective_reverse_z(90.0f, 1.0f, reflection_probe.near_plane, far_plane);
		const vec2f_t  viewport_size	 = vec2f_t(allocation.resolution, allocation.resolution);
		const vec2f_t  inv_viewport_size = vec2f_t(1.0f / allocation.resolution, 1.0f / allocation.resolution);

		allocation.capture_rotation	   = rot;
		allocation.capture_skybox_only = reflection_probe.capture_type == stock_world_renderer_reflection_probe_capture_type_e::skybox;
		++allocation.capture_revision;

		for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
		{
			const vec3f_t  direction					= rot * STOCK_WORLD_RENDERER_CUBEMAP_FACE_DIRECTIONS[face];
			const vec3f_t  up							= rot * STOCK_WORLD_RENDERER_CUBEMAP_FACE_UPS[face];
			const mat4x4_t view							= mat4x4_t::look_at(pos, pos + direction, up);
			const mat4x4_t view_proj					= projection * view;
			const u32	   cluster_offset				= cluster_buffer_offset + static_cast<u32>(face) * cluster_count;
			const u32	   cluster_light_indices_offset = cluster_light_indices_buffer_offset + static_cast<u32>(face) * cluster_count * STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY;

			// for culling
			const stock_world_renderer_prep_view_t prep_view = {
				.view								 = view,
				.view_proj							 = view_proj,
				.inv_view							 = view.inverse(),
				.inv_view_proj						 = view_proj.inverse(),
				.frustum							 = frustum_t::extract(view_proj),
				.camera_pos							 = vec4f_t(pos.x, pos.y, pos.z, 1.0f),
				.cluster_depth						 = vec4f_t(reflection_probe.near_plane, far_plane, cluster_log_scale, cluster_log_bias),
				.cluster_dims						 = {cluster_count_x, cluster_count_y, STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT, STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE},
				.viewport_size						 = viewport_size,
				.inv_viewport_size					 = inv_viewport_size,
				.near_plane							 = reflection_probe.near_plane,
				.far_plane							 = far_plane,
				.depth_texture_index				 = allocation.depth_texture_index,
				.cluster_buffer_offset				 = cluster_offset,
				.cluster_light_indices_buffer_offset = cluster_light_indices_offset,
				.cluster_light_capacity				 = STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY,
				.queue_flags						 = stock_world_renderer_queue_flag_depth | stock_world_renderer_queue_flag_opaque | stock_world_renderer_queue_flag_transparent,
			};

			if (reflection_probe.capture_type == stock_world_renderer_reflection_probe_capture_type_e::scene)
				out_cull_view_indices[face] = prep_data.add_view(prep_view);
			else
				out_cull_view_indices[face] = 0;

			// for rendering view
			const stock_world_renderer_render_pass_data_view_gpu_t view_data = {
				.view								 = prep_view.view,
				.view_proj							 = prep_view.view_proj,
				.inv_view							 = prep_view.inv_view,
				.inv_view_proj						 = prep_view.inv_view_proj,
				.camera_pos							 = prep_view.camera_pos,
				.cluster_depth						 = prep_view.cluster_depth,
				.cluster_dims						 = {prep_view.cluster_dims[0], prep_view.cluster_dims[1], prep_view.cluster_dims[2], prep_view.cluster_dims[3]},
				.viewport_size						 = prep_view.viewport_size,
				.inv_viewport_size					 = prep_view.inv_viewport_size,
				.near_plane							 = prep_view.near_plane,
				.far_plane							 = prep_view.far_plane,
				.depth_texture_index				 = prep_view.depth_texture_index,
				.cluster_buffer_offset				 = prep_view.cluster_buffer_offset,
				.cluster_light_indices_buffer_offset = prep_view.cluster_light_indices_buffer_offset,
				.cluster_light_capacity				 = prep_view.cluster_light_capacity,
				.flags								 = 0,
			};
			SFG_MEMCPY(reflection_context.get_mapped_view_data(allocation, frame_index, face), &view_data, sizeof(stock_world_renderer_render_pass_data_view_gpu_t));
		}
	}

	void stock_world_renderer_util_t::prep_probes(
		stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, stock_world_renderer_prep_data_t& prep_data, const world_renderer_view_t& main_camera_view, f32 interpolation_alpha, u8 frame_index)
	{
		ZoneScoped;

		// reflection probe buffer prep.
		stock_world_renderer_reflection_context_t&	 reflection_context		 = ctx.get_core_context().get_reflection_context();
		stock_world_renderer_gpu_reflection_probe_t* reflection_probe_buffer = reinterpret_cast<stock_world_renderer_gpu_reflection_probe_t*>(reflection_context.get_mapped_probe_buffer(frame_index));

		prep_data.reflection_probe_count = 0;

		reflection_context.begin_allocations();

		for (size_t i = 0; i < snapshot.reflection_probes.size(); ++i)
		{
			const stock_world_renderer_reflection_probe_t& reflection_probe = snapshot.reflection_probes[i];
			const u16									   resolution		= static_cast<u16>(math::round(reflection_probe.resolution));
			stock_world_renderer_reflection_allocation_t*  allocation		= reflection_context.get_or_create_allocation(reflection_probe.stable_id, resolution, reflection_probe.generation);

			if (allocation == nullptr || reflection_probe.disabled != 0 || allocation->ready == 0)
				continue;

			const vec3f_t pos	  = vec3f_t::lerp(reflection_probe.prev_pos, reflection_probe.pos, interpolation_alpha);
			const quat_t  rot	  = quat_t::slerp(reflection_probe.prev_rot, reflection_probe.rot, interpolation_alpha);
			const vec3f_t scale	  = vec3f_t::lerp(reflection_probe.prev_scale, reflection_probe.scale, interpolation_alpha);
			const vec3f_t extents = vec3f_t::abs(reflection_probe.extents * scale);

			// if not global, won't be sampled by main camera.
			if (reflection_probe.is_global == 0)
			{
				if (reflection_probe.max_distance > 0.0f)
				{
					const vec3f_t local_camera_offset = rot.conjugate() * (main_camera_view.pos - pos);
					const vec3f_t bounds_distance	  = vec3f_t::max(vec3f_t::abs(local_camera_offset) - extents, vec3f_t::zero);

					if (bounds_distance.magnitude_sqr() > reflection_probe.max_distance * reflection_probe.max_distance)
						continue;
				}

				const aabb_t   influence_bounds(-extents, extents);
				const mat3x3_t rotation_matrix = mat3x3_t::rotation(rot);

				if (frustum_t::test(main_camera_view.frustum, influence_bounds, rotation_matrix, pos) == frustum_result::outside)
					continue;
			}

			SFG_ASSERT(prep_data.reflection_probe_count < reflection_context.get_probe_max());

			// buffer will be used for sampling
			reflection_probe_buffer[prep_data.reflection_probe_count] = {
				.position					   = {pos.x, pos.y, pos.z, 0.0f},
				.rotation					   = {rot.x, rot.y, rot.z, rot.w},
				.extents_diffuse_intensity	   = {extents.x, extents.y, extents.z, reflection_probe.diffuse_intensity},
				.specular_intensity			   = reflection_probe.specular_intensity,
				.flags						   = reflection_probe.is_global != 0 ? stock_world_renderer_gpu_reflection_probe_flag_global : 0u,
				.radiance_texture_index		   = allocation->radiance_texture_index,
				.specular_texture_index		   = allocation->specular_texture_index,
				.diffuse_sh_buffer_index	   = reflection_context.get_diffuse_sh_buffer_index(),
				.diffuse_sh_coefficient_offset = allocation->diffuse_sh_coefficient_offset,
				.specular_mip_count			   = allocation->specular_mip_count,
			};

			++prep_data.reflection_probe_count;
		}

		reflection_context.end_allocations();

		if (prep_data.reflection_probe_count != 0)
		{
			gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
														{
															.source		 = reflection_context.get_probe_staging(frame_index),
															.destination = reflection_context.get_probe_buffer(frame_index),
															.size		 = sizeof(stock_world_renderer_gpu_reflection_probe_t) * prep_data.reflection_probe_count,
														});
		}
	}

	stock_world_renderer_reflection_allocation_t* stock_world_renderer_util_t::prep_reflection_allocation(stock_world_renderer_context_t&				  ctx,
																										  const stock_world_renderer_snapshot_t&		  snapshot,
																										  stock_world_renderer_prep_data_t&				  prep_data,
																										  f32											  interpolation_alpha,
																										  u8											  frame_index,
																										  const stock_world_renderer_reflection_probe_t*& out_reflection_probe,
																										  u16*											  out_cull_view_indices)
	{
		ZoneScoped;

		// find the next probe that wants to be rendered.
		stock_world_renderer_reflection_context_t&	  reflection_context	= ctx.get_core_context().get_reflection_context();
		stock_world_renderer_reflection_allocation_t* reflection_allocation = nullptr;

		const u16 allocation_count	 = reflection_context.get_probe_max();
		u16		  next_capture_index = reflection_context.get_next_capture_index();

		out_reflection_probe = nullptr;

		for (u16 scanned_count = 0; scanned_count < allocation_count; ++scanned_count)
		{
			stock_world_renderer_reflection_allocation_t& candidate = reflection_context.get_allocation(next_capture_index);
			++next_capture_index;

			if (next_capture_index == allocation_count)
				next_capture_index = 0;

			if (candidate.pending_render == 0)
				continue;

			for (const stock_world_renderer_reflection_probe_t& candidate_probe : snapshot.reflection_probes)
			{
				const u16 resolution = static_cast<u16>(math::round(candidate_probe.resolution));

				if (candidate_probe.disabled != 0 || candidate_probe.stable_id != candidate.stable_id || resolution != candidate.resolution || candidate_probe.generation != candidate.generation)
					continue;

				reflection_allocation = &candidate;
				out_reflection_probe  = &candidate_probe;
				break;
			}

			if (reflection_allocation != nullptr)
				break;
		}

		if (reflection_allocation == nullptr)
			return nullptr;

		const u32 main_cluster_count = prep_data.views[0].cluster_dims[0] * prep_data.views[0].cluster_dims[1] * prep_data.views[0].cluster_dims[2];

		prep_probe(reflection_context, *reflection_allocation, *out_reflection_probe, prep_data, interpolation_alpha, frame_index, main_cluster_count, main_cluster_count * STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY, out_cull_view_indices);

		reflection_allocation->pending_render = 0;
		reflection_allocation->ready		  = 1;

		reflection_context.set_next_capture_index(next_capture_index);

		return reflection_allocation;
	}

	void stock_world_renderer_util_t::prep_debug_buffer(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index)
	{
		ZoneScoped;

		// debug copy
		const world_debug_render_snapshot_t& debug_draw = snapshot.debug_draw;

		if (!debug_draw.textures.empty())
		{
			SFG_ASSERT(debug_draw.textures.size() <= ctx.get_core_context().get_debug_texture_max());

			stock_world_renderer_debug_draw_texture_gpu_t* mapped_textures	= reinterpret_cast<stock_world_renderer_debug_draw_texture_gpu_t*>(ctx.get_core_context().get_mapped_debug_texture_buffer(frame_index));
			render_resources_t&							   render_resources = render_resources_t::get();

			for (size_t i = 0; i < debug_draw.textures.size(); ++i)
			{
				const world_debug_texture_t& texture = debug_draw.textures[i];

				mapped_textures[i] = {
					.color		   = texture.color,
					.position	   = texture.position,
					.texture_index = render_resources.get_texture_gpu_index(texture.texture, 0),
					.size_px	   = texture.size_px,
					.screen_offset = texture.screen_offset,
					.flags		   = texture.flags,
				};
			}
		}

		if (!debug_draw.line_indices.empty())
		{
			SFG_ASSERT(!debug_draw.line_vertices.empty());

			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_line_vertices(frame_index), debug_draw.line_vertices.data(), debug_draw.line_vertices.size() * sizeof(vertex_debug_line_t));
			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_line_indices(frame_index), debug_draw.line_indices.data(), debug_draw.line_indices.size() * sizeof(primitive_index));

			const stock_world_renderer_render_pass_data_debug_line_gpu_t line_data = {
				.params = vec4f_t(0.00005f, 0.0f, 0.0f, 0.0f),
			};

			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_line_data(frame_index), &line_data, sizeof(stock_world_renderer_render_pass_data_debug_line_gpu_t));
		}

		if (!debug_draw.triangle_indices.empty())
		{
			SFG_ASSERT(!debug_draw.triangle_vertices.empty());

			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_triangle_vertices(frame_index), debug_draw.triangle_vertices.data(), debug_draw.triangle_vertices.size() * sizeof(vertex_debug_triangle_t));
			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_triangle_indices(frame_index), debug_draw.triangle_indices.data(), debug_draw.triangle_indices.size() * sizeof(primitive_index));
		}

		if (!debug_draw.text_indices.empty())
		{
			SFG_ASSERT(!debug_draw.text_vertices.empty());

			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_text_vertices(frame_index), debug_draw.text_vertices.data(), debug_draw.text_vertices.size() * sizeof(vertex_debug_text_t));
			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_text_indices(frame_index), debug_draw.text_indices.data(), debug_draw.text_indices.size() * sizeof(primitive_index));

			const stock_world_renderer_render_pass_data_debug_text_gpu_t text_data = {
				.params = vec4f_t(0.00005f, 0.0f, 0.0f, 0.0f),
			};

			SFG_MEMCPY(ctx.get_core_context().get_mapped_debug_text_data(frame_index), &text_data, sizeof(stock_world_renderer_render_pass_data_debug_text_gpu_t));
		}
	}

	void stock_world_renderer_util_t::prep_render_queues(stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, stock_world_renderer_prep_data_t& prep_data, f32 interpolation_alpha, u8 frame_index)
	{
		ZoneScoped;

		{
			ZoneScopedN("prep_render_queues_reset");

			prep_data.depth_queue.resize(0);
			prep_data.opaque_queue.resize(0);
			prep_data.transparent_queue.resize(0);
			prep_data.shadow_queue.resize(0);
			prep_data.visible_queue.resize(0);
			prep_data.view_model_depth_queue.resize(0);
			prep_data.view_model_queue.resize(0);
			prep_data.visible_renderables_count = 0;
		}

		frame_vector_t<aabb_t> line_bounds = {};
		{
			ZoneScopedN("prep_render_queues_lines");

			// upload line points and bound the interpolated paths
			stock_world_renderer_line_t* mapped_lines = reinterpret_cast<stock_world_renderer_line_t*>(ctx.get_core_context().get_mapped_line_buffer(frame_index));
			line_bounds.reserve(snapshot.lines.size());
			for (u32 i = 0; i < snapshot.lines.size(); ++i)
			{
				stock_world_renderer_line_t line	 = snapshot.lines[i];
				vec3f_t						previous = vec3f_t::zero;
				vec3f_t						minimum	 = vec3f_t::zero;
				vec3f_t						maximum	 = vec3f_t::zero;
				for (u32 point_index = 0; point_index < line.point_count; ++point_index)
				{
					vec4f_t& point	  = line.points[point_index];
					vec3f_t	 position = {point.x, point.y, point.z};
					if (line.entity_index != UINT32_MAX)
						position = prep_data.entities[line.entity_index].model * position;
					if (point_index != 0)
						line.total_length += (position - previous).magnitude();
					minimum	 = point_index == 0 ? position : vec3f_t::min(minimum, position);
					maximum	 = point_index == 0 ? position : vec3f_t::max(maximum, position);
					point	 = {position.x, position.y, position.z, line.total_length};
					previous = position;
				}

				if (line.closed != 0)
					line.total_length += (previous - vec3f_t{line.points[0].x, line.points[0].y, line.points[0].z}).magnitude();

				const f32	  radius = math::max(line.start_width, line.end_width) * 0.5f * stock_world_renderer_line_t::MITER_LIMIT;
				const vec3f_t extent = {radius, radius, radius};
				line_bounds.push_back({minimum - extent, maximum + extent});
				mapped_lines[i] = line;
			}

			if (snapshot.lines.size() != 0)
			{
				gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
															{
																.source		 = ctx.get_core_context().get_line_staging(frame_index),
																.destination = ctx.get_core_context().get_line_buffer(frame_index),
																.size		 = sizeof(stock_world_renderer_line_t) * snapshot.lines.size(),
															});
			}
		}

		{
			ZoneScopedN("prep_render_queues_culling_cache");

			prep_data.renderables.resize(0);
			prep_data.renderables.reserve(snapshot.renderables.size());
			for (const stock_world_renderer_renderable_t& renderable : snapshot.renderables)
			{
				SFG_ASSERT(renderable.entity_index < prep_data.entities.size());
				const aabb_t&								bounds		 = renderable.type == stock_world_renderer_renderable_type_e::line ? line_bounds[renderable.payload_index] : renderable.aabb;
				const vec3f_t								local_center = (bounds.bounds_min + bounds.bounds_max) * 0.5f;
				const vec3f_t								local_extent = (bounds.bounds_max - bounds.bounds_min) * 0.5f;
				stock_world_renderer_prep_data_renderable_t cached{.skip_culling = bounds.is_empty()};
				if ((renderable.flags & stock_world_renderer_renderable_flag_world_space_aabb) != 0)
				{
					cached.center	   = local_center;
					cached.half_axis_x = {local_extent.x, 0.0f, 0.0f};
					cached.half_axis_y = {0.0f, local_extent.y, 0.0f};
					cached.half_axis_z = {0.0f, 0.0f, local_extent.z};
				}
				else
				{
					const mat4x3_t& model = prep_data.entities[renderable.entity_index].model;
					cached.center		  = model * local_center;
					cached.half_axis_x	  = model.get_column(0) * local_extent.x;
					cached.half_axis_y	  = model.get_column(1) * local_extent.y;
					cached.half_axis_z	  = model.get_column(2) * local_extent.z;
				}
				prep_data.renderables.push_back(cached);
			}
		}

		// build and sort the queues for each view
		for (u32 view_index = 0; view_index < prep_data.views.size(); ++view_index)
		{
			ZoneScopedN("prep_render_queues_view");

			stock_world_renderer_prep_view_t& view = prep_data.views[view_index];

			{
				ZoneScopedN("prep_render_queues_cull_and_build");

				prep_data.begin_view_queues(view);

				for (u32 renderable_index = 0; renderable_index < snapshot.renderables.size(); ++renderable_index)
				{
					const stock_world_renderer_renderable_t&		   renderable = snapshot.renderables[renderable_index];
					const stock_world_renderer_prep_data_renderable_t& cached	  = prep_data.renderables[renderable_index];
					if (!cached.skip_culling)
					{
						const frustum_result visibility = frustum_t::test(view.frustum, cached.center, cached.half_axis_x, cached.half_axis_y, cached.half_axis_z);
						if (visibility == frustum_result::outside)
							continue;
					}

					if (view_index == 0)
						++prep_data.visible_renderables_count;

					const vec3f_t&							world_center = cached.center;
					const vec4f_t							view_center	 = view.view * vec4f_t(world_center.x, world_center.y, world_center.z, 1.0f);
					const stock_world_renderer_queue_item_t item		 = {
						.depth			  = -view_center.z,
						.renderable_index = renderable_index,
					};

					const bool is_view_model = (renderable.flags & stock_world_renderer_renderable_flag_view_model) != 0;

					if (is_view_model)
					{
						// only in main camera
						if (view_index == 0 && renderable.type == stock_world_renderer_renderable_type_e::mesh)
						{
							if ((renderable.pass_mask & stock_world_renderer_pass_flags_depth) != 0)
								prep_data.view_model_depth_queue.push_back(item);

							prep_data.view_model_queue.push_back(item);
						}

						if ((view.queue_flags & stock_world_renderer_queue_flag_visible) != 0 && (renderable.pass_mask & stock_world_renderer_pass_flags_id) != 0)
							prep_data.visible_queue.push_back(item);

						continue;
					}

					if ((view.queue_flags & stock_world_renderer_queue_flag_depth) != 0 && (renderable.pass_mask & stock_world_renderer_pass_flags_depth) != 0)
						prep_data.depth_queue.push_back(item);

					if ((view.queue_flags & stock_world_renderer_queue_flag_opaque) != 0 && (renderable.pass_mask & stock_world_renderer_pass_flags_gbuffer) != 0)
						prep_data.opaque_queue.push_back(item);

					if ((view.queue_flags & stock_world_renderer_queue_flag_transparent) != 0 && (renderable.pass_mask & stock_world_renderer_pass_flags_forward) != 0)
						prep_data.transparent_queue.push_back(item);

					if ((view.queue_flags & stock_world_renderer_queue_flag_shadow) != 0 && (renderable.pass_mask & stock_world_renderer_pass_flags_shadow) != 0)
						prep_data.shadow_queue.push_back(item);

					if ((view.queue_flags & stock_world_renderer_queue_flag_visible) != 0 && (renderable.pass_mask & stock_world_renderer_pass_flags_id) != 0)
						prep_data.visible_queue.push_back(item);
				}

				prep_data.end_view_queues(view);
			}

			span_t<stock_world_renderer_queue_item_t> depth_draws		= prep_data.get_mutable_depth_queue(view);
			span_t<stock_world_renderer_queue_item_t> opaque_draws		= prep_data.get_mutable_opaque_queue(view);
			span_t<stock_world_renderer_queue_item_t> transparent_draws = prep_data.get_mutable_transparent_queue(view);
			span_t<stock_world_renderer_queue_item_t> shadow_draws		= prep_data.get_mutable_shadow_queue(view);
			span_t<stock_world_renderer_queue_item_t> visible_draws		= prep_data.get_mutable_visible_queue(view);

			{
				ZoneScopedN("prep_render_queues_sort_depth");

				// sort depth front to back
				std::sort(depth_draws.begin(), depth_draws.end(), [](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) { return left.depth < right.depth; });
			}

			{
				ZoneScopedN("prep_render_queues_sort_opaque");

				// sort opaque by material then depth
				std::sort(opaque_draws.begin(), opaque_draws.end(), [&snapshot](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) {
					const stock_world_renderer_renderable_t& left_renderable  = snapshot.renderables[left.renderable_index];
					const stock_world_renderer_renderable_t& right_renderable = snapshot.renderables[right.renderable_index];

					return left_renderable.sort_key == right_renderable.sort_key ? left.depth < right.depth : left_renderable.sort_key < right_renderable.sort_key;
				});
			}

			{
				ZoneScopedN("prep_render_queues_sort_transparent");

				// sort transparent back to front
				std::sort(transparent_draws.begin(), transparent_draws.end(), [](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) { return left.depth > right.depth; });
			}

			{
				ZoneScopedN("prep_render_queues_sort_shadows");

				// sort shadows by material then depth
				std::sort(shadow_draws.begin(), shadow_draws.end(), [&snapshot](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) {
					const stock_world_renderer_renderable_t& left_renderable  = snapshot.renderables[left.renderable_index];
					const stock_world_renderer_renderable_t& right_renderable = snapshot.renderables[right.renderable_index];

					return left_renderable.sort_key == right_renderable.sort_key ? left.depth < right.depth : left_renderable.sort_key < right_renderable.sort_key;
				});
			}

			{
				ZoneScopedN("prep_render_queues_sort_visible");

				// sort visible back to front
				std::sort(visible_draws.begin(), visible_draws.end(), [](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) { return left.depth > right.depth; });
			}
		}

		{
			ZoneScopedN("prep_render_queues_sort_view_models");

			std::sort(prep_data.view_model_depth_queue.begin(), prep_data.view_model_depth_queue.end(), [](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) { return left.depth < right.depth; });
			std::sort(prep_data.view_model_queue.begin(), prep_data.view_model_queue.end(), [&snapshot](const stock_world_renderer_queue_item_t& left, const stock_world_renderer_queue_item_t& right) {
				const stock_world_renderer_renderable_t& left_renderable  = snapshot.renderables[left.renderable_index];
				const stock_world_renderer_renderable_t& right_renderable = snapshot.renderables[right.renderable_index];

				return left_renderable.sort_key == right_renderable.sort_key ? left.depth < right.depth : left_renderable.sort_key < right_renderable.sort_key;
			});
		}

		{
			ZoneScopedN("prep_render_queues_mesh_instances");

			// write mesh instances in queue order before recording any passes
			stock_world_renderer_draw_mesh_instance_gpu_t* mapped_mesh_instances = reinterpret_cast<stock_world_renderer_draw_mesh_instance_gpu_t*>(ctx.get_core_context().get_mapped_mesh_instance_buffer(frame_index));
			u32											   mesh_instance_count	 = 0;

			auto append_mesh_instances = [&](frame_vector_t<stock_world_renderer_queue_item_t>& queue) {
				for (stock_world_renderer_queue_item_t& item : queue)
				{
					const stock_world_renderer_renderable_t& renderable = snapshot.renderables[item.renderable_index];

					if (renderable.type != stock_world_renderer_renderable_type_e::mesh)
						continue;

					SFG_ASSERT(mesh_instance_count < ctx.get_core_context().get_mesh_instance_max());

					const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[renderable.payload_index];

					item.instance_index							 = mesh_instance_count;
					mapped_mesh_instances[mesh_instance_count++] = {
						.entity_index	= renderable.entity_index,
						.skinning_index = draw.skinning_index,
						.entity_id		= snapshot.entities[renderable.entity_index].entity_id,
					};
				}
			};

			append_mesh_instances(prep_data.depth_queue);
			append_mesh_instances(prep_data.opaque_queue);
			append_mesh_instances(prep_data.transparent_queue);
			append_mesh_instances(prep_data.shadow_queue);
			append_mesh_instances(prep_data.visible_queue);
			append_mesh_instances(prep_data.view_model_depth_queue);
			append_mesh_instances(prep_data.view_model_queue);

			if (mesh_instance_count != 0)
			{
				gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
															{
																.source		 = ctx.get_core_context().get_mesh_instance_staging(frame_index),
																.destination = ctx.get_core_context().get_mesh_instance_buffer(frame_index),
																.size		 = sizeof(stock_world_renderer_draw_mesh_instance_gpu_t) * mesh_instance_count,
															});
			}
		}

		{
			ZoneScopedN("prep_render_queues_line_instances");

			u32*	   mapped_line_instances = reinterpret_cast<u32*>(ctx.get_core_context().get_mapped_line_instance_buffer(frame_index));
			u32		   line_instance_count	 = 0;
			const auto append_line_instances = [&](frame_vector_t<stock_world_renderer_queue_item_t>& queue) {
				for (stock_world_renderer_queue_item_t& item : queue)
				{
					const stock_world_renderer_renderable_t& renderable = snapshot.renderables[item.renderable_index];
					if (renderable.type != stock_world_renderer_renderable_type_e::line)
						continue;

					SFG_ASSERT(line_instance_count < ctx.get_core_context().get_line_instance_max());
					item.instance_index							 = line_instance_count;
					mapped_line_instances[line_instance_count++] = renderable.payload_index;
				}
			};
			append_line_instances(prep_data.depth_queue);
			append_line_instances(prep_data.opaque_queue);
			append_line_instances(prep_data.transparent_queue);
			append_line_instances(prep_data.visible_queue);

			if (line_instance_count != 0)
			{
				gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
															{
																.source		 = ctx.get_core_context().get_line_instance_staging(frame_index),
																.destination = ctx.get_core_context().get_line_instance_buffer(frame_index),
																.size		 = sizeof(u32) * line_instance_count,
															});
			}
		}

		{
			ZoneScopedN("prep_render_queues_sprite_instances");

			// build sprite instances
			stock_world_renderer_draw_sprite_instance_gpu_t* mapped_instances = reinterpret_cast<stock_world_renderer_draw_sprite_instance_gpu_t*>(ctx.get_core_context().get_mapped_sprite_instance_buffer(frame_index));
			render_resources_t&								 render_resources = render_resources_t::get();
			u32												 instance_count	  = 0;

			auto append_sprite_instances = [&](frame_vector_t<stock_world_renderer_queue_item_t>& queue) {
				for (stock_world_renderer_queue_item_t& item : queue)
				{
					const stock_world_renderer_renderable_t& renderable = snapshot.renderables[item.renderable_index];

					if (renderable.type != stock_world_renderer_renderable_type_e::sprite)
						continue;

					SFG_ASSERT(instance_count < ctx.get_core_context().get_sprite_instance_max());

					const stock_world_renderer_sprite_draw_t& sprite = snapshot.sprite_draws[renderable.payload_index];
					const stock_world_renderer_entity_t&	  entity = snapshot.entities[renderable.entity_index];

					item.instance_index				 = instance_count;
					mapped_instances[instance_count] = {
						.uv_start		  = sprite.uv_start,
						.uv_size		  = sprite.uv_size,
						.size			  = sprite.size,
						.texture_index	  = render_resources.get_texture_gpu_index(sprite.texture, 0),
						.entity_index	  = renderable.entity_index,
						.entity_id		  = entity.entity_id,
						.is_linear_sample = sprite.is_linear_sample,
					};
					++instance_count;
				}
			};

			append_sprite_instances(prep_data.depth_queue);
			append_sprite_instances(prep_data.opaque_queue);
			append_sprite_instances(prep_data.transparent_queue);
			append_sprite_instances(prep_data.shadow_queue);
			append_sprite_instances(prep_data.visible_queue);

			if (instance_count != 0)
			{
				gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
															{
																.source		 = ctx.get_core_context().get_sprite_instance_staging(frame_index),
																.destination = ctx.get_core_context().get_sprite_instance_buffer(frame_index),
																.size		 = sizeof(stock_world_renderer_draw_sprite_instance_gpu_t) * instance_count,
															});
			}
		}

		{
			ZoneScopedN("prep_render_queues_particle_instances");

			struct stock_world_renderer_particle_sort_item_t
			{
				f32 depth		   = 0.0f;
				u32 particle_index = UINT32_MAX;
			};

			// build particle instances
			stock_world_renderer_draw_particle_instance_gpu_t*		  mapped_particle_instances = reinterpret_cast<stock_world_renderer_draw_particle_instance_gpu_t*>(ctx.get_core_context().get_mapped_particle_instance_buffer(frame_index));
			frame_vector_t<stock_world_renderer_particle_sort_item_t> particle_sort_items		= {};
			u32														  particle_instance_count	= 0;

			const auto append_particle_instances = [&](span_t<stock_world_renderer_queue_item_t> draws, const stock_world_renderer_prep_view_t& view, bool force_sort) {
				for (stock_world_renderer_queue_item_t& item : draws)
				{
					const stock_world_renderer_renderable_t& renderable = snapshot.renderables[item.renderable_index];

					if (renderable.type != stock_world_renderer_renderable_type_e::particle)
						continue;

					const stock_world_renderer_particle_draw_t& draw		   = snapshot.particle_draws[renderable.payload_index];
					const stock_world_renderer_material_t&		material	   = snapshot.materials[renderable.material_index];
					const bool									sort_particles = force_sort || material.particle_variant_flags != shader_variant_flags_particle_additive;

					SFG_ASSERT(particle_instance_count + draw.particle_count <= ctx.get_core_context().get_particle_instance_max());
					item.instance_index = particle_instance_count;

					// non additive particles get sorted back to front.
					if (sort_particles)
					{
						particle_sort_items.resize(0);
						particle_sort_items.reserve(draw.particle_count);

						for (u32 particle_offset = 0; particle_offset < draw.particle_count; ++particle_offset)
						{
							const u32							   particle_index = draw.particle_start + particle_offset;
							const stock_world_renderer_particle_t& particle		  = snapshot.particles[particle_index];
							const vec3f_t						   position		  = vec3f_t::lerp(particle.previous_position, particle.position, interpolation_alpha);
							const vec4f_t						   view_position  = view.view * vec4f_t(position.x, position.y, position.z, 1.0f);

							particle_sort_items.push_back({.depth = -view_position.z, .particle_index = particle_index});
						}

						std::sort(particle_sort_items.begin(), particle_sort_items.end(), [](const stock_world_renderer_particle_sort_item_t& left, const stock_world_renderer_particle_sort_item_t& right) { return left.depth > right.depth; });

						for (const stock_world_renderer_particle_sort_item_t& sort_item : particle_sort_items)
						{
							const stock_world_renderer_particle_t& particle		 = snapshot.particles[sort_item.particle_index];
							mapped_particle_instances[particle_instance_count++] = {
								.position = vec3f_t::lerp(particle.previous_position, particle.position, interpolation_alpha),
								.rotation = particle.rotation,
								.velocity = particle.velocity,
								.size	  = particle.size,
								.color	  = particle.color,
							};
						}
					}
					else
					{
						for (u32 particle_offset = 0; particle_offset < draw.particle_count; ++particle_offset)
						{
							const stock_world_renderer_particle_t& particle		 = snapshot.particles[draw.particle_start + particle_offset];
							mapped_particle_instances[particle_instance_count++] = {
								.position = vec3f_t::lerp(particle.previous_position, particle.position, interpolation_alpha),
								.rotation = particle.rotation,
								.velocity = particle.velocity,
								.size	  = particle.size,
								.color	  = particle.color,
							};
						}
					}
				}
			};

			for (const stock_world_renderer_prep_view_t& view : prep_data.views)
			{
				append_particle_instances(prep_data.get_mutable_transparent_queue(view), view, false);
				append_particle_instances(prep_data.get_mutable_visible_queue(view), view, true);
			}

			if (particle_instance_count != 0)
			{
				gfx_backend::get().cmd_copy_resource_region(ctx.get_core_context().get_command_buffer_prepare(frame_index),
															{
																.source		 = ctx.get_core_context().get_particle_instance_staging(frame_index),
																.destination = ctx.get_core_context().get_particle_instance_buffer(frame_index),
																.size		 = sizeof(stock_world_renderer_draw_particle_instance_gpu_t) * particle_instance_count,
															});
			}
		}
	}

	u32 stock_world_renderer_util_t::prep_draw_packets(const stock_world_renderer_context_t&		   ctx,
													   const stock_world_renderer_snapshot_t&		   snapshot,
													   span_t<const stock_world_renderer_queue_item_t> draws,
													   u32											   required_pass_mask,
													   u32											   initial_variant_flags,
													   u8											   frame_index,
													   span_t<stock_world_renderer_draw_packet_t>	   packets,
													   u32&											   draw_index)
	{
		ZoneScoped;

		SFG_ASSERT(packets.size != 0);

		render_resources_t& render_resources = render_resources_t::get();
		const bool			editor_pass		 = (initial_variant_flags & (shader_variant_flags_id_write | shader_variant_flags_selection_outline)) != 0;
		u32					packet_count	 = 0;

		while (draw_index < draws.size && packet_count < packets.size)
		{
			const stock_world_renderer_queue_item_t& item		= draws[draw_index];
			const stock_world_renderer_renderable_t& renderable = snapshot.renderables[item.renderable_index];

			if (required_pass_mask != 0 && (renderable.pass_mask & required_pass_mask) != required_pass_mask)
			{
				++draw_index;
				continue;
			}

			stock_world_renderer_draw_packet_t packet		 = {};
			render_resource_handle_t		   shader_handle = {};
			u32								   run_end		 = draw_index + 1;
			packet.material_index							 = renderable.material_index;

			switch (renderable.type)
			{
			case stock_world_renderer_renderable_type_e::sprite: {
				const stock_world_renderer_material_t& material = snapshot.materials[renderable.material_index];
				shader_handle									= material.find_pso(initial_variant_flags);

				// batch adjacent sprites with the same material
				while (run_end < draws.size)
				{
					const stock_world_renderer_queue_item_t& next_item		 = draws[run_end];
					const stock_world_renderer_renderable_t& next_renderable = snapshot.renderables[next_item.renderable_index];

					if (next_renderable.type != stock_world_renderer_renderable_type_e::sprite || next_renderable.material_index != renderable.material_index || next_item.instance_index != item.instance_index + run_end - draw_index)
						break;

					if (required_pass_mask != 0 && (next_renderable.pass_mask & required_pass_mask) != required_pass_mask)
						break;

					++run_end;
				}

				packet.instance_buffer_index = ctx.get_core_context().get_sprite_instance_buffer_index(frame_index);
				packet.object_constants[0]	 = item.instance_index;
				packet.object_constant_count = 1;
				packet.element_count		 = 6;
				packet.instance_count		 = run_end - draw_index;
				break;
			}
			case stock_world_renderer_renderable_type_e::line: {
				const stock_world_renderer_line_t&	   line		   = snapshot.lines[renderable.payload_index];
				const stock_world_renderer_material_t& material	   = snapshot.materials[renderable.material_index];
				const bool							   transparent = (renderable.pass_mask & stock_world_renderer_pass_flags_forward) != 0;
				shader_handle									   = material.find_pso(!editor_pass && transparent ? material.particle_variant_flags : initial_variant_flags);
				const u32 segment_count							   = line.point_count - (line.closed == 0 ? 1u : 0u);

				while (run_end < draws.size)
				{
					const stock_world_renderer_queue_item_t& next_item = draws[run_end];
					const stock_world_renderer_renderable_t& next	   = snapshot.renderables[next_item.renderable_index];
					if (next.type != stock_world_renderer_renderable_type_e::line || next.material_index != renderable.material_index)
						break;
					if (next_item.instance_index != item.instance_index + run_end - draw_index)
						break;
					if (required_pass_mask != 0 && (next.pass_mask & required_pass_mask) != required_pass_mask)
						break;
					const stock_world_renderer_line_t& next_line = snapshot.lines[next.payload_index];
					if (next_line.point_count - (next_line.closed == 0 ? 1u : 0u) != segment_count)
						break;
					++run_end;
				}

				packet.instance_buffer_index = ctx.get_core_context().get_line_buffer_index(frame_index);
				packet.object_constants[0]	 = item.instance_index;
				packet.object_constants[1]	 = ctx.get_core_context().get_line_instance_buffer_index(frame_index);
				packet.object_constant_count = 2;
				packet.element_count		 = segment_count * 12;
				packet.instance_count		 = run_end - draw_index;
				break;
			}
			case stock_world_renderer_renderable_type_e::particle: {
				const stock_world_renderer_particle_draw_t& draw	 = snapshot.particle_draws[renderable.payload_index];
				const stock_world_renderer_material_t&		material = snapshot.materials[renderable.material_index];
				const stock_world_renderer_entity_t&		entity	 = snapshot.entities[renderable.entity_index];
				shader_handle										 = material.find_pso(editor_pass ? initial_variant_flags : material.particle_variant_flags);

				const f32 geometry[6]		 = {draw.uv_start.x, draw.uv_start.y, draw.uv_size.x, draw.uv_size.y, draw.aspect, draw.velocity_stretch};
				packet.instance_buffer_index = ctx.get_core_context().get_particle_instance_buffer_index(frame_index);
				packet.object_constants[0]	 = item.instance_index;
				packet.object_constants[1]	 = draw.alignment;
				packet.object_constants[2]	 = entity.entity_id;
				SFG_MEMCPY(packet.object_constants + 3, geometry, sizeof(geometry));
				packet.object_constant_count = 9;
				packet.element_count		 = 6;
				packet.instance_count		 = draw.particle_count;
				break;
			}
			case stock_world_renderer_renderable_type_e::mesh: {
				const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[renderable.payload_index];

				if (!draw.direct_pso.is_null() && !editor_pass)
				{
					shader_handle		  = draw.direct_pso;
					packet.material_index = UINT32_MAX;
				}
				else
				{
					SFG_ASSERT(renderable.material_index != UINT32_MAX);

					const stock_world_renderer_material_t& material		 = snapshot.materials[renderable.material_index];
					bitmask_t<u32>						   variant_flags = initial_variant_flags;
					variant_flags.set(shader_variant_flags_alpha_cutoff, material.use_alpha_cutoff != 0);
					variant_flags.set(shader_variant_flags_double_sided, material.double_sided != 0);
					variant_flags.set(shader_variant_flags_skinned, draw.skinning_index != UINT32_MAX);
					shader_handle = material.find_pso(variant_flags);
				}

				const bool depth_pass = (initial_variant_flags & shader_variant_flags_z_prepass) != 0 && draw.direct_pso.is_null();
				packet.vertex_buffer  = render_resources.get_resource(depth_pass ? draw.depth_vertex_buffer : draw.vertex_buffer);
				packet.index_buffer	  = render_resources.get_resource(draw.index_buffer);
				SFG_ASSERT(!packet.vertex_buffer.is_null() && !packet.index_buffer.is_null());

				packet.vertex_stride		 = depth_pass ? draw.depth_vertex_stride : draw.vertex_stride;
				packet.index_stride			 = draw.index_stride;
				packet.element_count		 = draw.index_count;
				packet.start_index			 = draw.start_index;
				packet.start_vertex			 = draw.start_vertex;
				packet.object_constants[0]	 = item.instance_index;
				packet.object_constant_count = 1;

				while (run_end < draws.size)
				{
					const stock_world_renderer_queue_item_t& next_item		 = draws[run_end];
					const stock_world_renderer_renderable_t& next_renderable = snapshot.renderables[next_item.renderable_index];

					if (next_renderable.type != stock_world_renderer_renderable_type_e::mesh)
						break;

					if (next_item.instance_index != item.instance_index + run_end - draw_index)
						break;

					const bool same_draw_flags = (next_renderable.flags & ~stock_world_renderer_renderable_flag_dynamic_gi) == (renderable.flags & ~stock_world_renderer_renderable_flag_dynamic_gi);

					if (next_renderable.material_index != renderable.material_index || !same_draw_flags)
						break;

					if (required_pass_mask != 0 && (next_renderable.pass_mask & required_pass_mask) != required_pass_mask)
						break;

					const stock_world_renderer_mesh_draw_t& next_draw = snapshot.mesh_draws[next_renderable.payload_index];

					if (next_draw.vertex_buffer != draw.vertex_buffer || next_draw.index_buffer != draw.index_buffer)
						break;

					if (depth_pass && next_draw.depth_vertex_buffer != draw.depth_vertex_buffer)
						break;

					if (next_draw.vertex_stride != draw.vertex_stride || next_draw.index_stride != draw.index_stride)
						break;

					if (next_draw.index_count != draw.index_count || next_draw.start_index != draw.start_index || next_draw.start_vertex != draw.start_vertex)
						break;

					if (next_draw.direct_pso != draw.direct_pso || next_draw.draw_flags != draw.draw_flags)
						break;

					if ((next_draw.skinning_index == UINT32_MAX) != (draw.skinning_index == UINT32_MAX))
						break;

					++run_end;
				}

				packet.instance_count = run_end - draw_index;

				break;
			}
			}

			draw_index = run_end;

			if (shader_handle.is_null())
				continue;

			packet.pipeline			= render_resources.get_shader_hw(shader_handle);
			packets[packet_count++] = packet;
		}

		return packet_count;
	}

	void stock_world_renderer_util_t::prep_render_pass_buffers(
		stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, const world_renderer_view_t& main_camera_view, const u32 (&light_counts)[4], u8 frame_index)
	{
		ZoneScoped;

		// rp data
		const stock_world_renderer_prep_view_t&				   main_prep_view		 = prep_data.views[0];
		const stock_world_renderer_render_pass_data_view_gpu_t view_render_pass_data = {
			.view								 = main_prep_view.view,
			.view_proj							 = main_prep_view.view_proj,
			.inv_view							 = main_prep_view.inv_view,
			.inv_view_proj						 = main_prep_view.inv_view_proj,
			.camera_pos							 = main_prep_view.camera_pos,
			.cluster_depth						 = main_prep_view.cluster_depth,
			.cluster_dims						 = {main_prep_view.cluster_dims[0], main_prep_view.cluster_dims[1], main_prep_view.cluster_dims[2], main_prep_view.cluster_dims[3]},
			.viewport_size						 = main_prep_view.viewport_size,
			.inv_viewport_size					 = main_prep_view.inv_viewport_size,
			.near_plane							 = main_prep_view.near_plane,
			.far_plane							 = main_prep_view.far_plane,
			.depth_texture_index				 = main_prep_view.depth_texture_index,
			.cluster_buffer_offset				 = main_prep_view.cluster_buffer_offset,
			.cluster_light_indices_buffer_offset = main_prep_view.cluster_light_indices_buffer_offset,
			.cluster_light_capacity				 = main_prep_view.cluster_light_capacity,
			.flags								 = stock_world_renderer_render_pass_view_flag_sample_reflections | stock_world_renderer_render_pass_view_flag_sample_fog,
		};

		SFG_MEMCPY(ctx.get_core_context().get_mapped_view_render_pass_data(frame_index), &view_render_pass_data, sizeof(stock_world_renderer_render_pass_data_view_gpu_t));

		const render_resources_t&								   render_resources			 = render_resources_t::get();
		const stock_world_renderer_render_pass_data_lighting_gpu_t lighting_render_pass_data = {
			.ambient_color							= snapshot.environment.ambient_color,
			.light_counts							= {light_counts[0], light_counts[1], light_counts[2], light_counts[3]},
			.light_buffer_index						= ctx.get_core_context().get_light_buffer_index(frame_index),
			.shadow_buffer_index					= ctx.get_core_context().get_shadow_context().get_view_buffer_index(frame_index),
			.reflection_probe_buffer_index			= ctx.get_core_context().get_reflection_context().get_probe_buffer_index(frame_index),
			.cluster_buffer_index					= ctx.get_core_context().get_light_cluster_buffer_index(frame_index),
			.cluster_buffer_uav_index				= ctx.get_core_context().get_light_cluster_buffer_uav_index(frame_index),
			.cluster_light_indices_buffer_index		= ctx.get_core_context().get_light_cluster_indices_buffer_index(frame_index),
			.cluster_light_indices_buffer_uav_index = ctx.get_core_context().get_light_cluster_indices_buffer_uav_index(frame_index),
			.reflection_probe_count					= prep_data.reflection_probe_count,
			.environment_intensity					= snapshot.environment.intensity,
			.brdf_lut_index							= render_resources.get_texture_gpu_index(render_resources.get_brdf_lut(), 0),

			.main_view_data_index = ctx.get_core_context().get_view_render_pass_data_index(frame_index),
		};

		SFG_MEMCPY(ctx.get_core_context().get_mapped_lighting_render_pass_data(frame_index), &lighting_render_pass_data, sizeof(stock_world_renderer_render_pass_data_lighting_gpu_t));

		const stock_world_renderer_render_pass_data_fog_gpu_t fog_render_pass_data = {
			.color_intensity = {snapshot.fog.color.x, snapshot.fog.color.y, snapshot.fog.color.z, snapshot.fog.intensity},
			.distance_height = {snapshot.fog.density, snapshot.fog.start_distance, snapshot.fog.end_distance, snapshot.fog.height},
			.height_falloff	 = snapshot.fog.height_falloff,
			.max_opacity	 = snapshot.fog.max_opacity,
			.type			 = static_cast<u32>(snapshot.fog.type),
		};

		SFG_MEMCPY(ctx.get_core_context().get_mapped_fog_render_pass_data(frame_index), &fog_render_pass_data, sizeof(stock_world_renderer_render_pass_data_fog_gpu_t));

		const bool															ssao_active				= snapshot.post_process.ssao.enabled != 0;
		const gpu_index_t													ambient_occlusion_index = ssao_active ? ctx.get_ssao_context().get_ao_texture_index(frame_index) : render_resources.get_texture_gpu_index(render_resources.get_white_texture(), 0);
		const stock_world_renderer_render_pass_data_deferred_lighting_gpu_t deferred_lighting_render_pass_data = {
			.gi_ambient_color		 = snapshot.environment.gi.use_separate_ambient ? snapshot.environment.gi.ambient_color.to_vector() : snapshot.environment.ambient_color,
			.gbuffer_albedo_index	 = ctx.get_core_context().get_gbuffer_albedo_index(frame_index),
			.gbuffer_normal_index	 = ctx.get_core_context().get_gbuffer_normal_index(frame_index),
			.gbuffer_orm_index		 = ctx.get_core_context().get_gbuffer_orm_index(frame_index),
			.gbuffer_emissive_index	 = ctx.get_core_context().get_gbuffer_emissive_index(frame_index),
			.ambient_occlusion_index = ambient_occlusion_index,
			.debug_view				 = static_cast<u32>(snapshot.environment.debug_view),
			.gi_probe_contribution	 = snapshot.environment.gi.probe_contribution,
		};

		SFG_MEMCPY(ctx.get_core_context().get_mapped_deferred_lighting_render_pass_data(frame_index), &deferred_lighting_render_pass_data, sizeof(stock_world_renderer_render_pass_data_deferred_lighting_gpu_t));

		if (ssao_active)
		{
			const vec2u16_t										   size					 = ctx.get_core_context().get_size();
			const f32											   inverse_focal_x		 = 1.0f / main_camera_view.proj[0];
			const f32											   inverse_focal_y		 = 1.0f / main_camera_view.proj[5];
			const f32											   radius				 = snapshot.post_process.ssao.radius_world;
			const stock_world_renderer_render_pass_data_ssao_gpu_t ssao_render_pass_data = {
				.view_matrix				 = main_camera_view.view,
				.uv_to_view					 = {2.0f * inverse_focal_x, -2.0f * inverse_focal_y, -inverse_focal_x, inverse_focal_y},
				.full_size					 = {size.x, size.y},
				.quarter_size				 = {(static_cast<u32>(size.x) + 3) / 4, (static_cast<u32>(size.y) + 3) / 4},
				.inv_full					 = {1.0f / static_cast<f32>(size.x), 1.0f / static_cast<f32>(size.y)},
				.depth_unpack				 = {main_camera_view.proj[14], main_camera_view.proj[10]},
				.radius_to_screen			 = radius * 0.5f * main_camera_view.proj[5] * static_cast<f32>(size.y),
				.negative_inv_radius_squared = -1.0f / (radius * radius),
				.bias						 = snapshot.post_process.ssao.bias,
				.intensity					 = snapshot.post_process.ssao.intensity,
				.power						 = snapshot.post_process.ssao.power,
				.blur_sharpness				 = snapshot.post_process.ssao.blur_sharpness,
				.small_scale				 = snapshot.post_process.ssao.small_scale,
				.large_scale				 = snapshot.post_process.ssao.large_scale,
				.num_dirs					 = snapshot.post_process.ssao.direction_count,
				.num_steps					 = snapshot.post_process.ssao.step_count,
				.random_rot_strength		 = snapshot.post_process.ssao.random_rotation_strength,
			};

			SFG_MEMCPY(ctx.get_ssao_context().get_mapped_ssao_render_pass_data(frame_index), &ssao_render_pass_data, sizeof(stock_world_renderer_render_pass_data_ssao_gpu_t));
		}

		if (snapshot.post_process.bloom.enabled != 0)
		{
			const stock_world_renderer_render_pass_data_bloom_gpu_t bloom_render_pass_data = {
				.filter_radius = snapshot.post_process.bloom.filter_radius,
			};

			SFG_MEMCPY(ctx.get_bloom_context().get_mapped_bloom_render_pass_data(frame_index), &bloom_render_pass_data, sizeof(stock_world_renderer_render_pass_data_bloom_gpu_t));
		}
	}
}
