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

#include "stock_world_renderer_passes.hpp"
#include "stock_world_renderer_core_context.hpp"
#include "stock_world_renderer_gpu_data.hpp"
#include "stock_world_renderer_prepare.hpp"
#include "stock_world_renderer_shaders.hpp"
#include "stock_world_renderer_snapshot.hpp"

#include "core/data/frame_vector.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/barrier_description.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/io/assert.hpp"
#include "core/runtime/render/render_globals.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/vertex.hpp"
#include "core/runtime/ui/glyph_atlas.hpp"
#include "core/runtime/ui/ui_renderer.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

#include <algorithm>
#include <bit>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		u32 execute_mesh_batches(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, span_t<const stock_world_renderer_draw_batch_t> batches, u8 frame_index, u32 view_index)
		{
			if (batches.size == 0)
				return 0;

			gfx_backend_t&			  backend		   = gfx_backend_t::get();
			const render_resources_t& render_resources = render_resources_t::get();

			const u32 rp_constants[2] = {
				core.get_scene_cbv(frame_index).get_index(),
				view_index,
			};

			backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = static_cast<u8>(std::size(rp_constants)), .param_index = 0});
			backend.cmd_bind_index_buffers(cmd,
										   {
											   .buffer	   = render_resources.get_mesh_context().get_indices_buffer(),
											   .offset	   = 0,
											   .index_size = static_cast<u8>(sizeof(primitive_index_t)),
										   });

			gfx_handle_t bound_pipeline = {};

			for (size_t i = 0; i < batches.size; ++i)
			{
				const stock_world_renderer_draw_batch_t& batch = batches.data[i];

				if (batch.pipeline != bound_pipeline)
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = batch.pipeline});
					bound_pipeline = batch.pipeline;
				}

				backend.cmd_bind_constants(cmd, {.data = &batch.draw_id, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::draw_id), .count = 1, .param_index = 0});
				backend.cmd_draw_indexed_instanced(cmd,
												   {
													   .index_count_per_instance = batch.index_count,
													   .instance_count			 = batch.instance_count,
													   .start_index_location	 = batch.start_index,
													   .base_vertex_location	 = 0,
													   .start_instance_location	 = 0,
												   });
			}

			return static_cast<u32>(batches.size);
		}

		u32 execute_primitive_batches(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, span_t<const stock_world_renderer_primitive_batch_t> batches, u8 frame_index, u32 view_index)
		{
			if (batches.size == 0)
				return 0;

			gfx_backend_t& backend = gfx_backend_t::get();

			const u32 rp_constants[2] = {
				core.get_scene_cbv(frame_index).get_index(),
				view_index,
			};

			backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = static_cast<u8>(std::size(rp_constants)), .param_index = 0});

			gfx_handle_t bound_pipeline = {};

			for (size_t i = 0; i < batches.size; ++i)
			{
				const stock_world_renderer_primitive_batch_t& batch = batches.data[i];

				if (batch.pipeline != bound_pipeline)
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = batch.pipeline});
					bound_pipeline = batch.pipeline;
				}

				backend.cmd_bind_constants(cmd, {.data = &batch.draw_id, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::draw_id), .count = 1, .param_index = 0});
				backend.cmd_draw_instanced(cmd,
										   {
											   .vertex_count_per_instance = batch.vertex_count,
											   .instance_count			  = batch.instance_count,
											   .start_vertex_location	  = 0,
											   .start_instance_location	  = 0,
										   });
			}

			return static_cast<u32>(batches.size);
		}

		u32 execute_forward_batches(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, span_t<const stock_world_renderer_forward_batch_t> batches, u8 frame_index, u32 view_index)
		{
			if (batches.size == 0)
				return 0;

			gfx_backend_t&			  backend		   = gfx_backend_t::get();
			const render_resources_t& render_resources = render_resources_t::get();

			const u32 rp_constants[2] = {
				core.get_scene_cbv(frame_index).get_index(),
				view_index,
			};

			backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = static_cast<u8>(std::size(rp_constants)), .param_index = 0});

			gfx_handle_t bound_pipeline	 = {};
			bool		 index_buf_bound = false;

			for (size_t i = 0; i < batches.size; ++i)
			{
				const stock_world_renderer_forward_batch_t& batch = batches.data[i];

				if (batch.pipeline != bound_pipeline)
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = batch.pipeline});
					bound_pipeline = batch.pipeline;
				}

				backend.cmd_bind_constants(cmd, {.data = &batch.draw_id, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::draw_id), .count = 1, .param_index = 0});

				if (batch.kind == stock_world_renderer_primitive_kind_e::mesh)
				{
					if (!index_buf_bound)
					{
						backend.cmd_bind_index_buffers(cmd,
													   {
														   .buffer	   = render_resources.get_mesh_context().get_indices_buffer(),
														   .offset	   = 0,
														   .index_size = static_cast<u8>(sizeof(primitive_index_t)),
													   });
						index_buf_bound = true;
					}

					backend.cmd_draw_indexed_instanced(cmd,
													   {
														   .index_count_per_instance = batch.element_count,
														   .instance_count			 = batch.instance_count,
														   .start_index_location	 = batch.start_index,
														   .base_vertex_location	 = 0,
														   .start_instance_location	 = 0,
													   });
				}
				else
				{
					backend.cmd_draw_instanced(cmd,
											   {
												   .vertex_count_per_instance = batch.element_count,
												   .instance_count			  = batch.instance_count,
												   .start_vertex_location	  = 0,
												   .start_instance_location	  = 0,
											   });
				}
			}

			return static_cast<u32>(batches.size);
		}

		u32 draw_skybox(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, u32 view_index)
		{
			if (snapshot.environment.material_index == UINT32_MAX)
				return 0;

			const stock_world_renderer_material_t& sky_mat	  = snapshot.materials[snapshot.environment.material_index];
			const render_resource_handle_t		   pso_handle = snapshot.shaders[sky_mat.shader_index].find_pso(0);

			if (pso_handle.is_null())
				return 0;

			const gfx_handle_t pipeline = render_resources_t::get().get_shader_hw(pso_handle);

			if (pipeline.is_null())
				return 0;

			gfx_backend_t& backend = gfx_backend_t::get();

			const u32 rp_constants[3] = {
				core.get_scene_cbv(frame_index).get_index(),
				view_index,
				snapshot.environment.material_index,
			};

			BEGIN_DEBUG_EVENT((&backend), cmd, "world_skybox");
			backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = static_cast<u8>(std::size(rp_constants)), .param_index = 0});
			backend.cmd_bind_pipeline(cmd, {.pipeline = pipeline});
			backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 36, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
			END_DEBUG_EVENT((&backend), cmd);

			return 1;
		}

		u32 render_canvas(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const world_canvas_draw_snapshot_t& canvas, ui::ui_renderer_t& renderer, gfx_handle_t target, u8 frame_index)
		{
			ZoneScoped;

			const ui::vg_draw_snapshot_t draw_snapshot = canvas.get_snapshot();

			if (draw_snapshot.batch_count == 0)
				return 0;

			gfx_backend_t&					 backend		  = gfx_backend_t::get();
			const bool						 has_world_canvas = !canvas.canvas_data.empty();
			const ui::ui_world_render_data_t world_data		  = {
				.canvas_data	   = canvas.canvas_data.data(),
				.canvas_data_count = static_cast<u32>(canvas.canvas_data.size()),
				.view_index		   = has_world_canvas ? core.get_views_buffer(frame_index).get_index() : NULL_GPU_INDEX,
				.entity_index	   = has_world_canvas ? core.get_entities_buffer(frame_index).get_index() : NULL_GPU_INDEX,
			};

			const vec2u16_t size = core.get_size();

			if (!renderer.upload(draw_snapshot, frame_index, size, world_data))
				return 0;

			if (has_world_canvas)
			{
				const barrier_t barrier = {
					.from_states = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
					.to_states	 = resource_state_depth_write,
					.texture	 = core.get_depth_texture(frame_index),
					.flags		 = barrier_flags_e::baf_is_texture,
				};
				backend.cmd_barrier(cmd, {.barriers = &barrier, .barrier_count = 1});
			}

			const render_pass_color_attachment_t color_attachment = {
				.texture	= target,
				.load_op	= load_op_e::load,
				.store_op	= store_op_e::store,
				.view_index = 1,
			};

			u32 draw_count	= 0;
			u32 first_batch = 0;

			while (first_batch < draw_snapshot.batch_count)
			{
				const bool is_3d	 = draw_snapshot.batches[first_batch].is_3d;
				u32		   end_batch = first_batch + 1;

				while (end_batch < draw_snapshot.batch_count && draw_snapshot.batches[end_batch].is_3d == is_3d)
					++end_batch;

				if (is_3d)
				{
					backend.cmd_begin_render_pass_depth(cmd,
														{
															.color_attachments = &color_attachment,
															.depth_stencil_attachment =
																{
																	.texture		= core.get_depth_texture(frame_index),
																	.depth_load_op	= load_op_e::load,
																	.depth_store_op = store_op_e::store,
																	.view_index		= 0,
																},
															.color_attachment_count = 1,
														});
				}
				else
				{
					backend.cmd_begin_render_pass(cmd, {.color_attachments = &color_attachment, .color_attachment_count = 1});
				}

				backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
				renderer.draw(cmd, draw_snapshot.batches + first_batch, end_batch - first_batch, frame_index, size, world_data);
				draw_count += end_batch - first_batch;
				backend.cmd_end_render_pass(cmd, {});
				first_batch = end_batch;
			}

			if (has_world_canvas)
			{
				const barrier_t barrier = {
					.from_states = resource_state_depth_write,
					.to_states	 = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
					.texture	 = core.get_depth_texture(frame_index),
					.flags		 = barrier_flags_e::baf_is_texture,
				};
				backend.cmd_barrier(cmd, {.barriers = &barrier, .barrier_count = 1});
			}

			return draw_count;
		}
	}

	void stock_world_renderer_passes_t::record_prepare(
		stock_world_renderer_core_context_t& core, stock_world_renderer_prepare_t& prepare, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index)
	{
		ZoneScoped;

		gfx_backend_t&	   backend = gfx_backend_t::get();
		const gfx_handle_t cmd	   = core.get_command_buffer_prepare(frame_index);

		backend.reset_command_buffer(cmd);
		BEGIN_DEBUG_EVENT((&backend), cmd, "world_prepare");

		prepare.prepare(core, snapshot, main_view, interpolation_alpha, frame_index, cmd);

		const u32 shader_read = resource_state_non_ps_resource | resource_state_ps_resource;

		inplace_vector_t<barrier_t, 17> barriers = {};
		barriers.push_back({
			.from_states = resource_state_copy_dest,
			.to_states	 = shader_read,
			.resource	 = core.get_views_buffer(frame_index).get_gpu(),
			.flags		 = barrier_flags_e::baf_is_resource,
		});

		if (prepare.get_shadow_views().size != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_shadow_context().get_shadow_views_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (!snapshot.lights.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_lights_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_reflection_probe_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_reflection_context().get_probes_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (!snapshot.entities.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_entities_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});

			if (!prepare.is_motion_off())
			{
				barriers.push_back({
					.from_states = resource_state_copy_dest,
					.to_states	 = shader_read,
					.resource	 = core.get_previous_entities_buffer(frame_index).get_gpu(),
					.flags		 = barrier_flags_e::baf_is_resource,
				});
			}
		}

		if (!snapshot.bones.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_bones_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});

			if (!prepare.is_motion_off())
			{
				barriers.push_back({
					.from_states = resource_state_copy_dest,
					.to_states	 = shader_read,
					.resource	 = core.get_previous_bones_buffer(frame_index).get_gpu(),
					.flags		 = barrier_flags_e::baf_is_resource,
				});
			}
		}

		if (!snapshot.materials.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_materials_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_mesh_instance_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource	 = core.get_mesh_instances_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_sprite_instance_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource	 = core.get_sprite_instances_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_line_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource	 = core.get_lines_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_line_instance_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource	 = core.get_line_instances_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_particle_emitter_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource	 = core.get_particle_emitters_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_decal_batches().size != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource	 = core.get_decals_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		if (prepare.get_particle_instance_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource	 = core.get_particle_instances_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = barriers.data(), .barrier_count = static_cast<u16>(barriers.size())});

		END_DEBUG_EVENT((&backend), cmd);
		backend.close_command_buffer(cmd);
	}

	void stock_world_renderer_passes_t::record_clustered_lighting(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index)
	{
		ZoneScoped;

		gfx_backend_t&											  backend		  = gfx_backend_t::get();
		const gfx_handle_t										  cmd			  = core.get_command_buffer_clustered_lighting(frame_index);
		const gfx_handle_t										  cluster_buffer  = core.get_light_cluster_buffer(frame_index);
		const gfx_handle_t										  indices_buffer  = core.get_light_cluster_indices_buffer(frame_index);
		const gpu_index_t										  scene_cbv_index = core.get_scene_cbv(frame_index).get_index();
		const span_t<const stock_world_renderer_clustered_view_t> views			  = prepare.get_clustered_views();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout_compute(cmd, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
		backend.cmd_bind_constants_compute(cmd, {.data = &scene_cbv_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 1, .param_index = 0});

		const barrier_t begin_barriers[2] = {
			{
				.from_states = resource_state_common,
				.to_states	 = resource_state_uav,
				.resource	 = cluster_buffer,
				.flags		 = barrier_flags_e::baf_is_resource,
			},
			{
				.from_states = resource_state_common,
				.to_states	 = resource_state_uav,
				.resource	 = indices_buffer,
				.flags		 = barrier_flags_e::baf_is_resource,
			},
		};

		backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = static_cast<u16>(std::size(begin_barriers))});
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::clustered_light_culling]});

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_clustered_light_culling");

		for (size_t i = 0; i < views.size; ++i)
		{
			const stock_world_renderer_clustered_view_t& view = views.data[i];

			backend.cmd_bind_constants_compute(cmd, {.data = &view.gpu_view_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::view_index), .count = 1, .param_index = 0});
			backend.cmd_dispatch(cmd,
								 {
									 .group_size_x = (view.cluster_count_x + 3u) / 4u,
									 .group_size_y = (view.cluster_count_y + 3u) / 4u,
									 .group_size_z = view.cluster_count_z,
								 });
		}

		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t end_barriers[2] = {
			{
				.from_states = resource_state_uav,
				.to_states	 = resource_state_common,
				.resource	 = cluster_buffer,
				.flags		 = barrier_flags_e::baf_is_resource,
			},
			{
				.from_states = resource_state_uav,
				.to_states	 = resource_state_common,
				.resource	 = indices_buffer,
				.flags		 = barrier_flags_e::baf_is_resource,
			},
		};

		backend.cmd_barrier(cmd, {.barriers = end_barriers, .barrier_count = static_cast<u16>(std::size(end_barriers))});
		backend.close_command_buffer(cmd);
	}

	void stock_world_renderer_passes_t::record_ssao(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index)
	{
		ZoneScoped;

		const stock_world_renderer_ssao_context_t& ssao			  = core.get_ssao_context();
		gfx_backend_t&							   backend		  = gfx_backend_t::get();
		const gfx_handle_t						   cmd			  = ssao.get_command_buffer(frame_index);
		const gfx_handle_t						   ssao_depth	  = ssao.get_ssao_depth_texture(frame_index);
		const gfx_handle_t						   ao_raw		  = ssao.get_ao_raw_texture(frame_index);
		const gfx_handle_t						   ao_blur		  = ssao.get_ao_blur_texture(frame_index);
		const gfx_handle_t						   ao_full		  = ssao.get_ao_texture(frame_index);
		const vec2u16_t							   size			  = core.get_size();
		const u32								   quarter_width  = (static_cast<u32>(size.x) + 3u) / 4u;
		const u32								   quarter_height = (static_cast<u32>(size.y) + 3u) / 4u;

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout_compute(cmd, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const u32 scene_and_view[2] = {core.get_scene_cbv(frame_index).get_index(), 0u};
		backend.cmd_bind_constants_compute(cmd, {.data = scene_and_view, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 2, .param_index = 0});

		const barrier_t begin_barriers[4] = {
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = ssao_depth, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = ao_raw, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = ao_blur, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = ao_full, .flags = barrier_flags_e::baf_is_texture},
		};
		backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = 4});

		const gpu_index_t deinterleave_dst = ssao.get_ssao_depth_texture_uav_index(frame_index);
		backend.cmd_bind_constants_compute(cmd, {.data = &deinterleave_dst, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 1, .param_index = 0});
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::ssao_deinterleave]});
		BEGIN_DEBUG_EVENT((&backend), cmd, "world_ssao_deinterleave");
		backend.cmd_dispatch(cmd, {.group_size_x = (quarter_width + 7u) / 8u, .group_size_y = (quarter_height + 7u) / 8u, .group_size_z = 16u});
		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t depth_read_barrier = {.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = ssao_depth, .flags = barrier_flags_e::baf_is_texture};
		backend.cmd_barrier(cmd, {.barriers = &depth_read_barrier, .barrier_count = 1});

		const gpu_index_t hbao_params[2] = {ssao.get_ssao_depth_texture_index(frame_index), ssao.get_ao_raw_texture_uav_index(frame_index)};
		backend.cmd_bind_constants_compute(cmd, {.data = hbao_params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 2, .param_index = 0});
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::ssao]});
		BEGIN_DEBUG_EVENT((&backend), cmd, "world_ssao_hbao_plus");
		backend.cmd_dispatch(cmd, {.group_size_x = (quarter_width + 7u) / 8u, .group_size_y = (quarter_height + 7u) / 8u, .group_size_z = 16u});
		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t raw_read_barrier = {.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = ao_raw, .flags = barrier_flags_e::baf_is_texture};
		backend.cmd_barrier(cmd, {.barriers = &raw_read_barrier, .barrier_count = 1});

		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::ssao_blur]});

		for (u32 axis = 0; axis < 2; ++axis)
		{
			const u32 blur_params[3] = {
				axis == 0 ? ssao.get_ao_raw_texture_index(frame_index) : ssao.get_ao_blur_texture_index(frame_index),
				axis == 0 ? ssao.get_ao_blur_texture_uav_index(frame_index) : ssao.get_ao_texture_uav_index(frame_index),
				axis,
			};
			backend.cmd_bind_constants_compute(cmd, {.data = blur_params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 3, .param_index = 0});
			BEGIN_DEBUG_EVENT((&backend), cmd, axis == 0 ? "world_ssao_blur_x" : "world_ssao_blur_y");
			backend.cmd_dispatch(cmd, {.group_size_x = (static_cast<u32>(size.x) + 7u) / 8u, .group_size_y = (static_cast<u32>(size.y) + 7u) / 8u, .group_size_z = 1u});
			END_DEBUG_EVENT((&backend), cmd);

			const barrier_t blur_read_barrier = {.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = axis == 0 ? ao_blur : ao_full, .flags = barrier_flags_e::baf_is_texture};
			backend.cmd_barrier(cmd, {.barriers = &blur_read_barrier, .barrier_count = 1});
		}

		backend.close_command_buffer(cmd);
	}

	u32 stock_world_renderer_passes_t::record_shadows(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		const stock_world_renderer_shadow_context_t& shadow_context = core.get_shadow_context();

		if (shadow_context.get_view_max() == 0)
			return 0;

		gfx_backend_t&	   backend = gfx_backend_t::get();
		const gfx_handle_t cmd	   = shadow_context.get_command_buffer(frame_index);

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const span_t<const stock_world_renderer_shadow_view_t>	   shadow_views			 = prepare.get_shadow_views();
		const span_t<const stock_world_renderer_draw_batch_t>	   shadow_batches		 = prepare.get_shadow_batches();
		const span_t<const stock_world_renderer_primitive_batch_t> shadow_sprite_batches = prepare.get_shadow_sprite_batches();

		if (shadow_views.size == 0)
		{
			backend.close_command_buffer(cmd);
			return 0;
		}

		inplace_vector_t<barrier_t, STOCK_WORLD_RENDERER_SHADOW_ALLOCATION_CAPACITY> barriers = {};

		for (size_t i = 0; i < shadow_views.size; ++i)
		{
			const stock_world_renderer_shadow_view_t& view = shadow_views.data[i];

			if (view.layer_index != 0)
				continue;

			barriers.push_back({
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_depth_write,
				.texture	 = view.texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = barriers.data(), .barrier_count = static_cast<u16>(barriers.size())});

		u32 draw_count = 0;

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_shadows");

		for (size_t i = 0; i < shadow_views.size; ++i)
		{
			const stock_world_renderer_shadow_view_t& view = shadow_views.data[i];

			backend.cmd_begin_render_pass_depth_only(cmd,
													 {
														 .depth_stencil_attachment =
															 {
																 .texture		 = view.texture,
																 .clear_stencil	 = 0,
																 .clear_depth	 = 1.0f,
																 .depth_load_op	 = load_op_e::clear,
																 .depth_store_op = store_op_e::store,
																 .view_index	 = view.layer_index,
															 },
													 });

			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = view.resolution.x, .height = view.resolution.y});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = view.resolution.x, .height = view.resolution.y});

			draw_count += execute_mesh_batches(cmd, core, {.data = shadow_batches.data + view.batch_offset, .size = view.batch_count}, frame_index, view.gpu_view_index);
			draw_count += execute_primitive_batches(cmd, core, {.data = shadow_sprite_batches.data + view.sprite_batch_offset, .size = view.sprite_batch_count}, frame_index, view.gpu_view_index);

			backend.cmd_end_render_pass(cmd, {});
		}

		END_DEBUG_EVENT((&backend), cmd);

		barriers.resize(0);

		for (size_t i = 0; i < shadow_views.size; ++i)
		{
			const stock_world_renderer_shadow_view_t& view = shadow_views.data[i];

			if (view.layer_index != 0)
				continue;

			barriers.push_back({
				.from_states = resource_state_depth_write,
				.to_states	 = resource_state_ps_resource,
				.texture	 = view.texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = barriers.data(), .barrier_count = static_cast<u16>(barriers.size())});
		backend.close_command_buffer(cmd);

		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_depth_prepass(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend_t&	   backend		 = gfx_backend_t::get();
		const gfx_handle_t cmd			 = core.get_command_buffer_depth(frame_index);
		const gfx_handle_t depth_texture = core.get_depth_texture(frame_index);
		const vec2u16_t	   size			 = core.get_size();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const barrier_t begin_barrier = {
			.from_states = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
			.to_states	 = resource_state_depth_write,
			.texture	 = depth_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		};

		backend.cmd_barrier(cmd, {.barriers = &begin_barrier, .barrier_count = 1});

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_depth_prepass");
		backend.cmd_begin_render_pass_depth_only(cmd,
												 {
													 .depth_stencil_attachment =
														 {
															 .texture		 = depth_texture,
															 .clear_stencil	 = 0,
															 .clear_depth	 = 0.0f,
															 .depth_load_op	 = load_op_e::clear,
															 .depth_store_op = store_op_e::store,
															 .view_index	 = 0,
														 },
												 });

		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		u32 draw_count = 0;
		draw_count += execute_mesh_batches(cmd, core, prepare.get_depth_batches(), frame_index, 0u);
		draw_count += execute_primitive_batches(cmd, core, prepare.get_depth_sprite_batches(), frame_index, 0u);
		draw_count += execute_primitive_batches(cmd, core, prepare.get_depth_line_batches(), frame_index, 0u);

		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t end_barrier = {
			.from_states = resource_state_depth_write,
			.to_states	 = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
			.texture	 = depth_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		};

		backend.cmd_barrier(cmd, {.barriers = &end_barrier, .barrier_count = 1});
		backend.close_command_buffer(cmd);

		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_gbuffer(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend_t&	   backend			= gfx_backend_t::get();
		const gfx_handle_t cmd				= core.get_command_buffer_gbuffer(frame_index);
		const gfx_handle_t depth_texture	= core.get_depth_texture(frame_index);
		const gfx_handle_t gbuffer_albedo	= core.get_gbuffer_albedo(frame_index);
		const gfx_handle_t gbuffer_normal	= core.get_gbuffer_normal(frame_index);
		const gfx_handle_t gbuffer_orm		= core.get_gbuffer_orm(frame_index);
		const gfx_handle_t gbuffer_emissive = core.get_gbuffer_emissive(frame_index);
		const vec2u16_t	   size				= core.get_size();
		const bool		   gi_active		= core.get_gi_context().is_active();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const barrier_t begin_barriers[4] = {
			{.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = gbuffer_albedo, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_non_ps_resource | resource_state_ps_resource, .to_states = resource_state_render_target, .texture = gbuffer_normal, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = gbuffer_orm, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = gbuffer_emissive, .flags = barrier_flags_e::baf_is_texture},
		};

		backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = 4});

		render_pass_color_attachment_t color_attachments[5] = {
			{.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f), .texture = gbuffer_albedo, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 0},
			{.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f), .texture = gbuffer_normal, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 0},
			{.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f), .texture = gbuffer_orm, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 0},
			{.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f), .texture = gbuffer_emissive, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 0},
		};

		if (gi_active)
			core.get_gi_context().prepare_motion(cmd, color_attachments[4]);

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_gbuffer");
		backend.cmd_begin_render_pass_depth_read_only(cmd,
													  {
														  .color_attachments = color_attachments,
														  .depth_stencil_attachment =
															  {
																  .texture			= depth_texture,
																  .clear_stencil	= 0,
																  .clear_depth		= 0.0f,
																  .depth_load_op	= load_op_e::load,
																  .stencil_load_op	= load_op_e::none,
																  .depth_store_op	= store_op_e::store,
																  .stencil_store_op = store_op_e::none,
																  .view_index		= 1,
															  },
														  .color_attachment_count = static_cast<u8>(gi_active ? 5 : 4),
													  });

		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		u32 draw_count = 0;
		draw_count += execute_mesh_batches(cmd, core, prepare.get_gbuffer_batches(), frame_index, 0u);
		draw_count += execute_primitive_batches(cmd, core, prepare.get_gbuffer_sprite_batches(), frame_index, 0u);
		draw_count += execute_primitive_batches(cmd, core, prepare.get_gbuffer_line_batches(), frame_index, 0u);

		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		draw_count += record_decals(cmd, core, prepare, frame_index);

		const barrier_t end_barriers[4] = {
			{.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = gbuffer_albedo, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = prepare.get_decal_batches().size != 0 ? resource_state_ps_resource : resource_state_render_target,
			 .to_states	  = resource_state_non_ps_resource | resource_state_ps_resource,
			 .texture	  = gbuffer_normal,
			 .flags		  = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_render_target, .to_states = gi_active ? resource_state_non_ps_resource : resource_state_ps_resource, .texture = gbuffer_orm, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = gbuffer_emissive, .flags = barrier_flags_e::baf_is_texture},
		};

		backend.cmd_barrier(cmd, {.barriers = end_barriers, .barrier_count = 4});

		if (gi_active)
		{
			core.get_gi_context().finish_motion(cmd);

			const barrier_t depth_gi_barrier = {
				.from_states = resource_state_depth_read | resource_state_ps_resource | resource_state_non_ps_resource,
				.to_states	 = resource_state_non_ps_resource,
				.texture	 = depth_texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};
			backend.cmd_barrier(cmd, {.barriers = &depth_gi_barrier, .barrier_count = 1});
		}

		backend.close_command_buffer(cmd);
		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_decals(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index)
	{
		const span_t<const stock_world_renderer_primitive_batch_t> batches = prepare.get_decal_batches();

		if (batches.size == 0)
			return 0;

		gfx_backend_t&	   backend = gfx_backend_t::get();
		const gfx_handle_t normal  = core.get_gbuffer_normal(frame_index);
		const barrier_t	   normal_read{.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = normal, .flags = barrier_flags_e::baf_is_texture};
		backend.cmd_barrier(cmd, {.barriers = &normal_read, .barrier_count = 1});

		const render_pass_color_attachment_t attachments[] = {
			{.texture = core.get_gbuffer_albedo(frame_index), .load_op = load_op_e::load, .store_op = store_op_e::store, .view_index = 0},
			{.texture = core.get_gbuffer_orm(frame_index), .load_op = load_op_e::load, .store_op = store_op_e::store, .view_index = 0},
			{.texture = core.get_gbuffer_emissive(frame_index), .load_op = load_op_e::load, .store_op = store_op_e::store, .view_index = 0},
		};

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_decals");
		backend.cmd_begin_render_pass(cmd, {.color_attachments = attachments, .color_attachment_count = static_cast<u8>(std::size(attachments))});

		const gpu_index_t decal_index = core.get_decals_buffer(frame_index).get_index();
		backend.cmd_bind_constants(cmd, {.data = &decal_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 1, .param_index = 0});
		const u32 draw_count = execute_primitive_batches(cmd, core, batches, frame_index, 0u);
		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_reflection_capture(
		const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		const stock_world_renderer_reflection_capture_t& capture = prepare.get_reflection_capture();

		if (capture.allocation == nullptr)
			return 0;

		const stock_world_renderer_reflection_context_t&	reflection_context = core.get_reflection_context();
		const stock_world_renderer_reflection_allocation_t& allocation		   = *capture.allocation;
		const gfx_handle_t									cmd				   = reflection_context.get_command_buffer_graphics(frame_index);
		gfx_backend_t&										backend			   = gfx_backend_t::get();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		inplace_vector_t<barrier_t, 3> begin_barriers = {};
		begin_barriers.push_back({
			.from_states = resource_state_common,
			.to_states	 = resource_state_render_target,
			.texture	 = allocation.radiance_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		});

		if (capture.skybox_only == 0)
		{
			begin_barriers.push_back({
				.from_states = resource_state_common,
				.to_states	 = resource_state_ps_resource,
				.resource	 = core.get_light_cluster_buffer(frame_index),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
			begin_barriers.push_back({
				.from_states = resource_state_common,
				.to_states	 = resource_state_ps_resource,
				.resource	 = core.get_light_cluster_indices_buffer(frame_index),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = begin_barriers.data(), .barrier_count = static_cast<u16>(begin_barriers.size())});

		const span_t<const stock_world_renderer_draw_batch_t>	   depth_batches		= prepare.get_reflection_depth_batches();
		const span_t<const stock_world_renderer_primitive_batch_t> depth_sprite_batches = prepare.get_reflection_depth_sprite_batches();
		const span_t<const stock_world_renderer_primitive_batch_t> depth_line_batches	= prepare.get_reflection_depth_line_batches();
		const span_t<const stock_world_renderer_forward_batch_t>   forward_batches		= prepare.get_reflection_forward_batches();

		u32 draw_count = 0;

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_reflection_probe");

		for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
		{
			const stock_world_renderer_reflection_capture_face_t& face_data = capture.faces[face];

			const barrier_t depth_write_barrier = {
				.from_states = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
				.to_states	 = resource_state_depth_write,
				.texture	 = allocation.depth_texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};

			backend.cmd_barrier(cmd, {.barriers = &depth_write_barrier, .barrier_count = 1});

			backend.cmd_begin_render_pass_depth_only(cmd,
													 {
														 .depth_stencil_attachment =
															 {
																 .texture		 = allocation.depth_texture,
																 .clear_stencil	 = 0,
																 .clear_depth	 = 0.0f,
																 .depth_load_op	 = load_op_e::clear,
																 .depth_store_op = store_op_e::store,
																 .view_index	 = 0,
															 },
													 });

			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = allocation.resolution, .height = allocation.resolution});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = allocation.resolution, .height = allocation.resolution});

			if (capture.skybox_only == 0)
			{
				draw_count += execute_mesh_batches(cmd, core, {.data = depth_batches.data + face_data.depth_batch_offset, .size = face_data.depth_batch_count}, frame_index, face_data.gpu_view_index);
				draw_count += execute_primitive_batches(cmd, core, {.data = depth_sprite_batches.data + face_data.sprite_depth_batch_offset, .size = face_data.sprite_depth_batch_count}, frame_index, face_data.gpu_view_index);
				draw_count += execute_primitive_batches(cmd, core, {.data = depth_line_batches.data + face_data.line_depth_batch_offset, .size = face_data.line_depth_batch_count}, frame_index, face_data.gpu_view_index);
			}

			backend.cmd_end_render_pass(cmd, {});

			const barrier_t depth_read_barrier = {
				.from_states = resource_state_depth_write,
				.to_states	 = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
				.texture	 = allocation.depth_texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};

			backend.cmd_barrier(cmd, {.barriers = &depth_read_barrier, .barrier_count = 1});

			const render_pass_color_attachment_t color_attachment = {
				.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
				.texture	 = allocation.radiance_texture,
				.load_op	 = load_op_e::clear,
				.store_op	 = store_op_e::store,
				.view_index	 = face,
			};

			backend.cmd_begin_render_pass_depth_read_only(cmd,
														  {
															  .color_attachments = &color_attachment,
															  .depth_stencil_attachment =
																  {
																	  .texture			= allocation.depth_texture,
																	  .clear_stencil	= 0,
																	  .clear_depth		= 0.0f,
																	  .depth_load_op	= load_op_e::load,
																	  .stencil_load_op	= load_op_e::none,
																	  .depth_store_op	= store_op_e::store,
																	  .stencil_store_op = store_op_e::none,
																	  .view_index		= 1,
																  },
															  .color_attachment_count = 1,
														  });

			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = allocation.resolution, .height = allocation.resolution});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = allocation.resolution, .height = allocation.resolution});

			draw_count += draw_skybox(cmd, core, snapshot, frame_index, face_data.gpu_view_index);

			if (capture.skybox_only == 0)
				draw_count += execute_forward_batches(cmd, core, {.data = forward_batches.data + face_data.forward_batch_offset, .size = face_data.forward_batch_count}, frame_index, face_data.gpu_view_index);

			backend.cmd_end_render_pass(cmd, {});
		}

		END_DEBUG_EVENT((&backend), cmd);

		inplace_vector_t<barrier_t, 3> end_barriers = {};
		end_barriers.push_back({
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_common,
			.texture	 = allocation.radiance_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		});

		if (capture.skybox_only == 0)
		{
			end_barriers.push_back({
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_common,
				.resource	 = core.get_light_cluster_buffer(frame_index),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
			end_barriers.push_back({
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_common,
				.resource	 = core.get_light_cluster_indices_buffer(frame_index),
				.flags		 = barrier_flags_e::baf_is_resource,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = end_barriers.data(), .barrier_count = static_cast<u16>(end_barriers.size())});
		backend.close_command_buffer(cmd);

		return draw_count;
	}

	void stock_world_renderer_passes_t::record_reflection_prefilter(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index)
	{
		ZoneScoped;

		const stock_world_renderer_reflection_capture_t& capture = prepare.get_reflection_capture();

		if (capture.allocation == nullptr)
			return;

		const stock_world_renderer_reflection_context_t&	reflection_context = core.get_reflection_context();
		const stock_world_renderer_reflection_allocation_t& allocation		   = *capture.allocation;
		const gfx_handle_t									cmd				   = reflection_context.get_command_buffer_compute(frame_index);
		gfx_backend_t&										backend			   = gfx_backend_t::get();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout_compute(cmd, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const barrier_t begin_barriers[3] = {
			{.from_states = resource_state_common, .to_states = resource_state_non_ps_resource, .texture = allocation.radiance_texture, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_common, .to_states = resource_state_uav, .texture = allocation.specular_texture, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_common, .to_states = resource_state_uav, .resource = reflection_context.get_diffuse_sh_buffer(), .flags = barrier_flags_e::baf_is_resource},
		};

		backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = 3});

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_reflection_specular_prefilter");
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::reflection_specular_prefilter]});

		for (u8 mip = 1; mip < allocation.specular_mip_count; ++mip)
		{
			const u32 mip_size = std::max<u32>(1u, static_cast<u32>(allocation.resolution) >> mip);

			const u32 downsample_constants[4] = {
				allocation.radiance_texture_index,
				allocation.specular_texture_uav_indices[mip],
				0u,
				static_cast<u32>(mip) << 16u,
			};

			backend.cmd_bind_constants_compute(cmd, {.data = downsample_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 4, .param_index = 0});
			backend.cmd_dispatch(cmd, {.group_size_x = (mip_size + 7u) / 8u, .group_size_y = (mip_size + 7u) / 8u, .group_size_z = STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT});

			const barrier_t copy_barriers[2] = {
				{.from_states = resource_state_uav, .to_states = resource_state_copy_source, .texture = allocation.specular_texture, .flags = barrier_flags_e::baf_is_texture, .base_mip_level = mip, .mip_count = 1},
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_copy_dest, .texture = allocation.radiance_texture, .flags = barrier_flags_e::baf_is_texture, .base_mip_level = mip, .mip_count = 1},
			};

			backend.cmd_barrier(cmd, {.barriers = copy_barriers, .barrier_count = 2});

			for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
			{
				backend.cmd_copy_texture_to_texture(cmd,
													{
														.source					= allocation.specular_texture,
														.destination			= allocation.radiance_texture,
														.source_layer			= face,
														.destination_layer		= face,
														.source_mip				= mip,
														.source_total_mips		= allocation.specular_mip_count,
														.destination_mip		= mip,
														.destination_total_mips = allocation.specular_mip_count,
													});
			}

			const barrier_t filter_barriers[2] = {
				{.from_states = resource_state_copy_source, .to_states = resource_state_uav, .texture = allocation.specular_texture, .flags = barrier_flags_e::baf_is_texture, .base_mip_level = mip, .mip_count = 1},
				{.from_states = resource_state_copy_dest, .to_states = resource_state_non_ps_resource, .texture = allocation.radiance_texture, .flags = barrier_flags_e::baf_is_texture, .base_mip_level = mip, .mip_count = 1},
			};

			backend.cmd_barrier(cmd, {.barriers = filter_barriers, .barrier_count = 2});
		}

		const u32 sample_count = capture.capture_mode == stock_world_renderer_reflection_probe_capture_mode_e::realtime ? STOCK_WORLD_RENDERER_REFLECTION_REALTIME_SPECULAR_SAMPLE_COUNT : STOCK_WORLD_RENDERER_REFLECTION_SPECULAR_SAMPLE_COUNT;

		for (u8 mip = 0; mip < allocation.specular_mip_count; ++mip)
		{
			const u32 mip_size	= std::max<u32>(1u, static_cast<u32>(allocation.resolution) >> mip);
			const f32 roughness = allocation.specular_mip_count > 1 ? static_cast<f32>(mip) / static_cast<f32>(allocation.specular_mip_count - 1) : 0.0f;

			const u32 filter_constants[4] = {
				allocation.radiance_texture_index,
				allocation.specular_texture_uav_indices[mip],
				std::bit_cast<u32>(roughness),
				sample_count & 0xFFFFu,
			};

			backend.cmd_bind_constants_compute(cmd, {.data = filter_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 4, .param_index = 0});
			backend.cmd_dispatch(cmd, {.group_size_x = (mip_size + 7u) / 8u, .group_size_y = (mip_size + 7u) / 8u, .group_size_z = STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT});
		}

		END_DEBUG_EVENT((&backend), cmd);

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_reflection_diffuse_sh");
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::reflection_diffuse_sh]});

		const u32 sh_constants[4] = {
			allocation.radiance_texture_index,
			reflection_context.get_diffuse_sh_buffer_uav_index(),
			allocation.diffuse_sh_coefficient_offset,
			STOCK_WORLD_RENDERER_REFLECTION_SH_SAMPLE_COUNT,
		};

		backend.cmd_bind_constants_compute(cmd, {.data = sh_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 4, .param_index = 0});
		backend.cmd_dispatch(cmd, {.group_size_x = 1, .group_size_y = 1, .group_size_z = 1});
		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t end_barriers[3] = {
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_common, .texture = allocation.radiance_texture, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_uav, .to_states = resource_state_common, .texture = allocation.specular_texture, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_uav, .to_states = resource_state_common, .resource = reflection_context.get_diffuse_sh_buffer(), .flags = barrier_flags_e::baf_is_resource},
		};

		backend.cmd_barrier(cmd, {.barriers = end_barriers, .barrier_count = 3});
		backend.close_command_buffer(cmd);
	}

	u32 stock_world_renderer_passes_t::record_lighting(
		stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend_t&	   backend			= gfx_backend_t::get();
		const gfx_handle_t cmd				= core.get_command_buffer_lighting(frame_index);
		const gfx_handle_t lighting_texture = core.get_lighting_texture(frame_index);
		const vec2u16_t	   size				= core.get_size();
		const bool		   ssao_active		= snapshot.post_process.ssao.enabled != 0 && core.get_ssao_context().is_created();
		const bool		   gi_active		= core.get_gi_context().is_active();

		backend.reset_command_buffer(cmd);

		core.get_gi_context().finish_compute(core, cmd, frame_index);

		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		barrier_t begin_barriers[4] = {
			{.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = lighting_texture, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_common, .to_states = resource_state_ps_resource, .resource = core.get_light_cluster_buffer(frame_index), .flags = barrier_flags_e::baf_is_resource},
			{.from_states = resource_state_common, .to_states = resource_state_ps_resource, .resource = core.get_light_cluster_indices_buffer(frame_index), .flags = barrier_flags_e::baf_is_resource},
		};
		u16 begin_count = 3;

		if (ssao_active)
			begin_barriers[begin_count++] = {.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = core.get_ssao_context().get_ao_texture(frame_index), .flags = barrier_flags_e::baf_is_texture};

		backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = begin_count});

		render_pass_color_attachment_t color_attachments[2] = {
			{.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f), .texture = lighting_texture, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 1},
		};

		if (gi_active)
			core.get_gi_context().prepare_feedback(cmd, color_attachments[1]);

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_lighting");
		backend.cmd_begin_render_pass(cmd, {.color_attachments = color_attachments, .color_attachment_count = static_cast<u8>(gi_active ? 2 : 1)});

		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		const u32 rp_constants[2] = {
			core.get_scene_cbv(frame_index).get_index(),
			0u,
		};

		backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 2, .param_index = 0});
		backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[gi_active ? stock_world_renderer_shader_e::deferred_lighting_gi : stock_world_renderer_shader_e::deferred_lighting]});
		backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});

		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		if (ssao_active)
		{
			const barrier_t ao_end_barrier = {
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_non_ps_resource,
				.texture	 = core.get_ssao_context().get_ao_texture(frame_index),
				.flags		 = barrier_flags_e::baf_is_texture,
			};
			backend.cmd_barrier(cmd, {.barriers = &ao_end_barrier, .barrier_count = 1});
		}

		backend.close_command_buffer(cmd);
		return 1;
	}

	u32 stock_world_renderer_passes_t::record_forward(
		stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend_t&	   backend			= gfx_backend_t::get();
		const gfx_handle_t cmd				= core.get_command_buffer_forward(frame_index);
		const gfx_handle_t lighting_texture = core.get_lighting_texture(frame_index);
		const gfx_handle_t depth_texture	= core.get_depth_texture(frame_index);
		const vec2u16_t	   size				= core.get_size();
		const bool		   bloom_active		= snapshot.post_process.bloom.enabled != 0 && core.get_post_context().is_bloom_created();
		u32				   draw_count		= 0;

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const render_pass_color_attachment_t color_attachment = {
			.texture	= lighting_texture,
			.load_op	= load_op_e::load,
			.store_op	= store_op_e::store,
			.view_index = 1,
		};

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_forward");
		backend.cmd_begin_render_pass_depth_read_only(cmd,
													  {
														  .color_attachments = &color_attachment,
														  .depth_stencil_attachment =
															  {
																  .texture			= depth_texture,
																  .clear_stencil	= 0,
																  .clear_depth		= 0.0f,
																  .depth_load_op	= load_op_e::load,
																  .stencil_load_op	= load_op_e::none,
																  .depth_store_op	= store_op_e::store,
																  .stencil_store_op = store_op_e::none,
																  .view_index		= 1,
															  },
														  .color_attachment_count = 1,
													  });

		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		draw_count += draw_skybox(cmd, core, snapshot, frame_index, 0u);
		draw_count += execute_forward_batches(cmd, core, prepare.get_forward_batches(), frame_index, 0u);

		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		const span_t<const stock_world_renderer_draw_batch_t> vm_forward = prepare.get_view_model_forward_batches();

		if (vm_forward.size != 0)
		{
			const gfx_handle_t vm_depth = core.get_view_model_depth_texture(frame_index);

			const barrier_t vm_depth_write = {
				.from_states = resource_state_depth_read,
				.to_states	 = resource_state_depth_write,
				.texture	 = vm_depth,
				.flags		 = barrier_flags_e::baf_is_texture,
			};
			backend.cmd_barrier(cmd, {.barriers = &vm_depth_write, .barrier_count = 1});

			BEGIN_DEBUG_EVENT((&backend), cmd, "world_view_model");
			backend.cmd_begin_render_pass_depth_only(cmd,
													 {
														 .depth_stencil_attachment =
															 {
																 .texture		 = vm_depth,
																 .clear_stencil	 = 0,
																 .clear_depth	 = 0.0f,
																 .depth_load_op	 = load_op_e::clear,
																 .depth_store_op = store_op_e::store,
																 .view_index	 = 0,
															 },
													 });

			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

			draw_count += execute_mesh_batches(cmd, core, prepare.get_view_model_depth_batches(), frame_index, 0u);
			backend.cmd_end_render_pass(cmd, {});

			const barrier_t vm_depth_read = {
				.from_states = resource_state_depth_write,
				.to_states	 = resource_state_depth_read,
				.texture	 = vm_depth,
				.flags		 = barrier_flags_e::baf_is_texture,
			};
			backend.cmd_barrier(cmd, {.barriers = &vm_depth_read, .barrier_count = 1});

			backend.cmd_begin_render_pass_depth_read_only(cmd,
														  {
															  .color_attachments = &color_attachment,
															  .depth_stencil_attachment =
																  {
																	  .texture		  = vm_depth,
																	  .clear_depth	  = 0.0f,
																	  .depth_load_op  = load_op_e::load,
																	  .depth_store_op = store_op_e::store,
																	  .view_index	  = 1,
																  },
															  .color_attachment_count = 1,
														  });

			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

			draw_count += execute_mesh_batches(cmd, core, vm_forward, frame_index, 0u);
			backend.cmd_end_render_pass(cmd, {});
			END_DEBUG_EVENT((&backend), cmd);
		}

		draw_count += render_canvas(cmd, core, snapshot.canvas.before_post_process, core.get_canvas_before_renderer(), lighting_texture, frame_index);

		const barrier_t end_barriers[3] = {
			{.from_states = resource_state_render_target, .to_states = bloom_active ? resource_state_non_ps_resource : resource_state_ps_resource, .texture = lighting_texture, .flags = barrier_flags_e::baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_common, .resource = core.get_light_cluster_buffer(frame_index), .flags = barrier_flags_e::baf_is_resource},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_common, .resource = core.get_light_cluster_indices_buffer(frame_index), .flags = barrier_flags_e::baf_is_resource},
		};

		backend.cmd_barrier(cmd, {.barriers = end_barriers, .barrier_count = 3});
		backend.close_command_buffer(cmd);
		return draw_count;
	}

	void stock_world_renderer_passes_t::record_bloom(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index)
	{
		ZoneScoped;

		const stock_world_renderer_post_context_t& post				  = core.get_post_context();
		gfx_backend_t&							   backend			  = gfx_backend_t::get();
		const gfx_handle_t						   cmd				  = post.get_bloom_command_buffer(frame_index);
		const vec2u16_t							   size				  = core.get_size();
		const gfx_handle_t						   downsample_texture = post.get_bloom_downsample_texture(frame_index);
		const gfx_handle_t						   upsample_texture	  = post.get_bloom_upsample_texture(frame_index);
		const gpu_index_t						   scene_cbv_index	  = core.get_scene_cbv(frame_index).get_index();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout_compute(cmd, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
		backend.cmd_bind_constants_compute(cmd, {.data = &scene_cbv_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 1, .param_index = 0});

		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::bloom_downsample]});

		gpu_index_t input_index = core.get_lighting_texture_index(frame_index);

		for (u8 level = 0; level < STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT; ++level)
		{
			const u32 width	 = std::max<u32>(1u, size.x >> (level + 1u));
			const u32 height = std::max<u32>(1u, size.y >> (level + 1u));

			const barrier_t write_barrier = {
				.from_states	= resource_state_non_ps_resource,
				.to_states		= resource_state_uav,
				.texture		= downsample_texture,
				.flags			= barrier_flags_e::baf_is_texture,
				.base_mip_level = level,
				.mip_count		= 1,
			};
			backend.cmd_barrier(cmd, {.barriers = &write_barrier, .barrier_count = 1});

			const u32 constants[3] = {
				input_index,
				post.get_bloom_downsample_uav_index(frame_index, level),
				static_cast<u32>(level),
			};
			backend.cmd_bind_constants_compute(cmd, {.data = constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 3, .param_index = 0});

			BEGIN_DEBUG_EVENT((&backend), cmd, "world_bloom_downsample");
			backend.cmd_dispatch(cmd, {.group_size_x = (width + 7u) / 8u, .group_size_y = (height + 7u) / 8u, .group_size_z = 1u});
			END_DEBUG_EVENT((&backend), cmd);

			const barrier_t read_barrier = {
				.from_states	= resource_state_uav,
				.to_states		= resource_state_non_ps_resource,
				.texture		= downsample_texture,
				.flags			= barrier_flags_e::baf_is_texture,
				.base_mip_level = level,
				.mip_count		= 1,
			};
			backend.cmd_barrier(cmd, {.barriers = &read_barrier, .barrier_count = 1});
			input_index = post.get_bloom_downsample_index(frame_index, level);
		}

		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::bloom_upsample]});
		input_index = post.get_bloom_downsample_index(frame_index, STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT - 1);

		for (i32 level = STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT - 2; level >= 0; --level)
		{
			const u32 width	 = std::max<u32>(1u, size.x >> (level + 1));
			const u32 height = std::max<u32>(1u, size.y >> (level + 1));

			const barrier_t write_barrier = {
				.from_states	= resource_state_non_ps_resource,
				.to_states		= resource_state_uav,
				.texture		= upsample_texture,
				.flags			= barrier_flags_e::baf_is_texture,
				.base_mip_level = static_cast<u8>(level),
				.mip_count		= 1,
			};
			backend.cmd_barrier(cmd, {.barriers = &write_barrier, .barrier_count = 1});

			const u32 constants[3] = {
				input_index,
				post.get_bloom_downsample_index(frame_index, static_cast<u8>(level)),
				post.get_bloom_upsample_uav_index(frame_index, static_cast<u8>(level)),
			};
			backend.cmd_bind_constants_compute(cmd, {.data = constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 3, .param_index = 0});

			BEGIN_DEBUG_EVENT((&backend), cmd, "world_bloom_upsample");
			backend.cmd_dispatch(cmd, {.group_size_x = (width + 7u) / 8u, .group_size_y = (height + 7u) / 8u, .group_size_z = 1u});
			END_DEBUG_EVENT((&backend), cmd);

			const barrier_t read_barrier = {
				.from_states	= resource_state_uav,
				.to_states		= resource_state_non_ps_resource,
				.texture		= upsample_texture,
				.flags			= barrier_flags_e::baf_is_texture,
				.base_mip_level = static_cast<u8>(level),
				.mip_count		= 1,
			};
			backend.cmd_barrier(cmd, {.barriers = &read_barrier, .barrier_count = 1});
			input_index = post.get_bloom_upsample_index(frame_index, static_cast<u8>(level));
		}

		backend.close_command_buffer(cmd);
	}

	u32 stock_world_renderer_passes_t::record_post_process(
		const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend_t&							   backend			= gfx_backend_t::get();
		const stock_world_renderer_post_context_t& post				= core.get_post_context();
		const gfx_handle_t						   cmd				= core.get_command_buffer_post(frame_index);
		const gfx_handle_t						   lighting_texture = core.get_lighting_texture(frame_index);
		const gfx_handle_t						   world_texture	= core.get_world_texture(frame_index);
		const vec2u16_t							   size				= core.get_size();
		const gpu_index_t						   scene_cbv_index	= core.get_scene_cbv(frame_index).get_index();
		const bool								   bloom_active		= snapshot.post_process.bloom.enabled != 0 && post.is_bloom_created();
		const bool								   smaa_active		= snapshot.post_process.smaa.enabled != 0 && post.is_smaa_created();
		const bool								   exposure_active	= snapshot.post_process.exposure_mode == exposure_mode_e::automatic && post.is_exposure_created();
		const gfx_handle_t						   tonemap_target	= smaa_active ? post.get_smaa_input_texture(frame_index) : world_texture;
		u32										   draw_count		= 0;

		backend.reset_command_buffer(cmd);
		BEGIN_DEBUG_EVENT((&backend), cmd, "world_post_process");

		if (bloom_active)
		{
			const barrier_t bloom_barriers[2] = {
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = lighting_texture, .flags = barrier_flags_e::baf_is_texture},
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = post.get_bloom_upsample_texture(frame_index), .flags = barrier_flags_e::baf_is_texture, .base_mip_level = 0, .mip_count = 1},
			};
			backend.cmd_barrier(cmd, {.barriers = bloom_barriers, .barrier_count = 2});
		}

		if (exposure_active)
		{
			const gfx_handle_t histogram = post.get_exposure_histogram_texture();
			const gfx_handle_t history	 = post.get_exposure_history_texture();

			backend.cmd_bind_layout_compute(cmd, {.layout = render_globals_t::get_global_compute_bind_layout()});
			backend.cmd_bind_constants_compute(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
			backend.cmd_bind_constants_compute(cmd, {.data = &scene_cbv_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 1, .param_index = 0});

			const barrier_t exp_begin[3] = {
				{.from_states = resource_state_ps_resource, .to_states = resource_state_non_ps_resource, .texture = lighting_texture, .flags = barrier_flags_e::baf_is_texture},
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = histogram, .flags = barrier_flags_e::baf_is_texture},
				{.from_states = resource_state_ps_resource, .to_states = resource_state_uav, .texture = history, .flags = barrier_flags_e::baf_is_texture},
			};
			backend.cmd_barrier(cmd, {.barriers = exp_begin, .barrier_count = 3});

			const u32 clear_params[2] = {post.get_exposure_histogram_uav_index(), 1u};
			backend.cmd_bind_constants_compute(cmd, {.data = clear_params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 2, .param_index = 0});
			backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::exposure_histogram]});
			backend.cmd_dispatch(cmd, {.group_size_x = 1, .group_size_y = 1, .group_size_z = 1});

			const barrier_t cleared = {.texture = histogram, .flags = barrier_flags_e::baf_is_texture | barrier_flags_e::baf_is_uav};
			backend.cmd_barrier(cmd, {.barriers = &cleared, .barrier_count = 1});

			const u32 build_params[2] = {post.get_exposure_histogram_uav_index(), 0u};
			backend.cmd_bind_constants_compute(cmd, {.data = build_params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 2, .param_index = 0});
			backend.cmd_dispatch(cmd, {.group_size_x = (static_cast<u32>(size.x) + 31u) / 32u, .group_size_y = (static_cast<u32>(size.y) + 31u) / 32u, .group_size_z = 1u});

			const barrier_t hist_read = {.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = histogram, .flags = barrier_flags_e::baf_is_texture};
			backend.cmd_barrier(cmd, {.barriers = &hist_read, .barrier_count = 1});

			const u32 reduce_params[2] = {post.get_exposure_histogram_index(), post.get_exposure_history_uav_index()};
			backend.cmd_bind_constants_compute(cmd, {.data = reduce_params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 2, .param_index = 0});
			backend.cmd_bind_pipeline_compute(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::exposure_reduce]});
			backend.cmd_dispatch(cmd, {.group_size_x = 1, .group_size_y = 1, .group_size_z = 1});

			const barrier_t exp_end[2] = {
				{.from_states = resource_state_uav, .to_states = resource_state_ps_resource, .texture = history, .flags = barrier_flags_e::baf_is_texture},
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = lighting_texture, .flags = barrier_flags_e::baf_is_texture},
			};
			backend.cmd_barrier(cmd, {.barriers = exp_end, .barrier_count = 2});
		}

		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
		backend.cmd_bind_constants(cmd, {.data = &scene_cbv_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 1, .param_index = 0});
		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		const barrier_t tonemap_barrier = {.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = tonemap_target, .flags = barrier_flags_e::baf_is_texture};
		backend.cmd_barrier(cmd, {.barriers = &tonemap_barrier, .barrier_count = 1});

		const render_pass_color_attachment_t tonemap_attachment = {
			.texture	= tonemap_target,
			.load_op	= load_op_e::dont_care,
			.store_op	= store_op_e::store,
			.view_index = 1,
		};
		backend.cmd_begin_render_pass(cmd, {.color_attachments = &tonemap_attachment, .color_attachment_count = 1});

		const gpu_index_t bloom_index = bloom_active ? post.get_bloom_upsample_index(frame_index, 0) : NULL_GPU_INDEX;
		backend.cmd_bind_constants(cmd, {.data = &bloom_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 1, .param_index = 0});
		backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::post_combiner]});
		backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
		draw_count += 1;

		backend.cmd_end_render_pass(cmd, {});

		if (smaa_active)
		{
			const gfx_handle_t smaa_input	= post.get_smaa_input_texture(frame_index);
			const gfx_handle_t smaa_edges	= post.get_smaa_edges_texture(frame_index);
			const gfx_handle_t smaa_weights = post.get_smaa_weights_texture(frame_index);

			const barrier_t input_read = {.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = smaa_input, .flags = barrier_flags_e::baf_is_texture};
			backend.cmd_barrier(cmd, {.barriers = &input_read, .barrier_count = 1});

			// pass 0: edges
			{
				BEGIN_DEBUG_EVENT((&backend), cmd, "world_smaa_edges");
				const barrier_t write_b = {.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = smaa_edges, .flags = barrier_flags_e::baf_is_texture};
				backend.cmd_barrier(cmd, {.barriers = &write_b, .barrier_count = 1});

				const render_pass_color_attachment_t att = {.clear_color = vec4f_t::zero, .texture = smaa_edges, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 1};
				backend.cmd_begin_render_pass(cmd, {.color_attachments = &att, .color_attachment_count = 1});

				const gpu_index_t src = post.get_smaa_input_texture_index(frame_index);
				backend.cmd_bind_constants(cmd, {.data = &src, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 1, .param_index = 0});
				backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::smaa_edges]});
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
				backend.cmd_end_render_pass(cmd, {});
				draw_count += 1;

				const barrier_t read_b = {.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = smaa_edges, .flags = barrier_flags_e::baf_is_texture};
				backend.cmd_barrier(cmd, {.barriers = &read_b, .barrier_count = 1});
				END_DEBUG_EVENT((&backend), cmd);
			}

			// pass 1: weights
			{
				BEGIN_DEBUG_EVENT((&backend), cmd, "world_smaa_weights");
				const barrier_t write_b = {.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = smaa_weights, .flags = barrier_flags_e::baf_is_texture};
				backend.cmd_barrier(cmd, {.barriers = &write_b, .barrier_count = 1});

				const render_pass_color_attachment_t att = {.clear_color = vec4f_t::zero, .texture = smaa_weights, .load_op = load_op_e::clear, .store_op = store_op_e::store, .view_index = 1};
				backend.cmd_begin_render_pass(cmd, {.color_attachments = &att, .color_attachment_count = 1});

				const gpu_index_t params[3] = {post.get_smaa_edges_texture_index(frame_index), post.get_smaa_area_index(), post.get_smaa_search_index()};
				backend.cmd_bind_constants(cmd, {.data = params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 3, .param_index = 0});
				backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::smaa_weights]});
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
				backend.cmd_end_render_pass(cmd, {});
				draw_count += 1;

				const barrier_t read_b = {.from_states = resource_state_render_target, .to_states = resource_state_ps_resource, .texture = smaa_weights, .flags = barrier_flags_e::baf_is_texture};
				backend.cmd_barrier(cmd, {.barriers = &read_b, .barrier_count = 1});
				END_DEBUG_EVENT((&backend), cmd);
			}

			// pass 2: neighborhood blend into world_texture (stays in render_target for finalize)
			{
				BEGIN_DEBUG_EVENT((&backend), cmd, "world_smaa_blend");
				const barrier_t write_b = {.from_states = resource_state_ps_resource, .to_states = resource_state_render_target, .texture = world_texture, .flags = barrier_flags_e::baf_is_texture};
				backend.cmd_barrier(cmd, {.barriers = &write_b, .barrier_count = 1});

				const render_pass_color_attachment_t att = {.texture = world_texture, .load_op = load_op_e::dont_care, .store_op = store_op_e::store, .view_index = 1};
				backend.cmd_begin_render_pass(cmd, {.color_attachments = &att, .color_attachment_count = 1});

				const gpu_index_t params[2] = {post.get_smaa_input_texture_index(frame_index), post.get_smaa_weights_texture_index(frame_index)};
				backend.cmd_bind_constants(cmd, {.data = params, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 2, .param_index = 0});
				backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::smaa_blend]});
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
				backend.cmd_end_render_pass(cmd, {});
				draw_count += 1;
				END_DEBUG_EVENT((&backend), cmd);
			}
		}

		END_DEBUG_EVENT((&backend), cmd);

		if (bloom_active)
		{
			const barrier_t bloom_end = {
				.from_states	= resource_state_ps_resource,
				.to_states		= resource_state_non_ps_resource,
				.texture		= post.get_bloom_upsample_texture(frame_index),
				.flags			= barrier_flags_e::baf_is_texture,
				.base_mip_level = 0,
				.mip_count		= 1,
			};
			backend.cmd_barrier(cmd, {.barriers = &bloom_end, .barrier_count = 1});
		}

		backend.close_command_buffer(cmd);
		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_finalize(
		stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend_t&	   backend		 = gfx_backend_t::get();
		const gfx_handle_t cmd			 = core.get_command_buffer_finalize(frame_index);
		const gfx_handle_t world_texture = core.get_world_texture(frame_index);
		const vec2u16_t	   size			 = core.get_size();
		u32				   draw_count	 = 0;

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_finalize");

		const f32 letterbox_opacity = std::clamp(snapshot.screen.letterbox_opacity, 0.0f, 1.0f);
		const f32 letterbox_amount	= std::clamp(snapshot.screen.letterbox_amount, 0.0f, 1.0f);

		if (letterbox_opacity > 0.0f && letterbox_amount > 0.0f && snapshot.screen.letterbox_aspect > 0.0f && size.x > 0 && size.y > 0)
		{
			const f32 viewport_aspect = static_cast<f32>(size.x) / static_cast<f32>(size.y);
			const f32 target_aspect	  = snapshot.screen.letterbox_aspect;
			f32		  half_open_x	  = 1.0f;
			f32		  half_open_y	  = 1.0f;

			if (target_aspect > viewport_aspect)
			{
				const f32 bar_y = 0.5f * (1.0f - viewport_aspect / target_aspect) * letterbox_amount;
				half_open_y		= 0.5f - bar_y;
			}
			else if (target_aspect < viewport_aspect)
			{
				const f32 bar_x = 0.5f * (1.0f - target_aspect / viewport_aspect) * letterbox_amount;
				half_open_x		= 0.5f - bar_x;
			}

			if (half_open_x < 0.5f - MATH_EPS || half_open_y < 0.5f - MATH_EPS)
			{
				const render_pass_color_attachment_t letterbox_attachment = {
					.texture	= world_texture,
					.load_op	= load_op_e::load,
					.store_op	= store_op_e::store,
					.view_index = 1,
				};

				backend.cmd_begin_render_pass(cmd, {.color_attachments = &letterbox_attachment, .color_attachment_count = 1});

				const f32 letterbox_constants[6] = {
					snapshot.screen.letterbox_color.x,
					snapshot.screen.letterbox_color.y,
					snapshot.screen.letterbox_color.z,
					letterbox_opacity,
					half_open_x,
					half_open_y,
				};

				backend.cmd_bind_constants(cmd, {.data = letterbox_constants, .offset = constant_rp0, .count = 6, .param_index = 0});
				backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::screen_overlay]});
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
				draw_count += 1;

				backend.cmd_end_render_pass(cmd, {});
			}
		}

		draw_count += render_canvas(cmd, core, snapshot.canvas.after_post_process, core.get_canvas_after_renderer(), world_texture, frame_index);

		const world_debug_render_snapshot_t& debug_draw		 = snapshot.debug_draw;
		const bool							 has_debug_draws = !debug_draw.textures.empty() || !debug_draw.line_indices.empty() || !debug_draw.text_indices.empty() || !debug_draw.triangle_indices.empty();
		const f32							 fade_opacity	 = std::clamp(snapshot.screen.fade_opacity, 0.0f, 1.0f);
		const bool							 has_fade		 = fade_opacity > 0.0f;

		if (has_debug_draws || has_fade)
		{
			const render_pass_color_attachment_t overlay_attachment = {
				.texture	= world_texture,
				.load_op	= load_op_e::load,
				.store_op	= store_op_e::store,
				.view_index = 1,
			};

			backend.cmd_begin_render_pass(cmd, {.color_attachments = &overlay_attachment, .color_attachment_count = 1});
			backend.cmd_bind_layout(cmd, {.layout = global_layout});
			backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

			if (has_debug_draws)
			{
				const u32 rp_constants[3] = {
					core.get_scene_cbv(frame_index).get_index(),
					0u,
					0u,
				};

				backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 3, .param_index = 0});

				if (!debug_draw.textures.empty())
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::debug_texture]});
					backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 6, .instance_count = static_cast<u32>(debug_draw.textures.size()), .start_vertex_location = 0, .start_instance_location = 0});
					draw_count += 1;
				}

				if (!debug_draw.line_indices.empty())
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::debug_line]});
					backend.cmd_bind_vertex_buffers(cmd, {.buffer = core.get_debug_line_vb(frame_index).get_gpu(), .slot = 0, .vertex_size = static_cast<u16>(sizeof(vertex_debug_line_t)), .offset = 0});
					backend.cmd_bind_index_buffers(cmd, {.buffer = core.get_debug_line_ib(frame_index).get_gpu(), .offset = 0, .index_size = static_cast<u8>(sizeof(primitive_index_t))});
					backend.cmd_draw_indexed_instanced(cmd, {.index_count_per_instance = static_cast<u32>(debug_draw.line_indices.size()), .instance_count = 1, .start_index_location = 0, .base_vertex_location = 0, .start_instance_location = 0});
					draw_count += 1;
				}

				if (!debug_draw.text_indices.empty())
				{
					const gpu_index_t glyph_atlas_index = render_resources_t::get().get_texture_gpu_index(resource_manager_t::get().get_glyph_atlas().get_texture(), 0);
					backend.cmd_bind_constants(cmd, {.data = &glyph_atlas_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 1, .param_index = 0});
					backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::debug_text]});
					backend.cmd_bind_vertex_buffers(cmd, {.buffer = core.get_debug_text_vb(frame_index).get_gpu(), .slot = 0, .vertex_size = static_cast<u16>(sizeof(vertex_debug_text_t)), .offset = 0});
					backend.cmd_bind_index_buffers(cmd, {.buffer = core.get_debug_text_ib(frame_index).get_gpu(), .offset = 0, .index_size = static_cast<u8>(sizeof(primitive_index_t))});
					backend.cmd_draw_indexed_instanced(cmd, {.index_count_per_instance = static_cast<u32>(debug_draw.text_indices.size()), .instance_count = 1, .start_index_location = 0, .base_vertex_location = 0, .start_instance_location = 0});
					draw_count += 1;
				}

				if (!debug_draw.triangle_indices.empty())
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::debug_triangle]});
					backend.cmd_bind_vertex_buffers(cmd, {.buffer = core.get_debug_triangle_vb(frame_index).get_gpu(), .slot = 0, .vertex_size = static_cast<u16>(sizeof(vertex_debug_triangle_t)), .offset = 0});
					backend.cmd_bind_index_buffers(cmd, {.buffer = core.get_debug_triangle_ib(frame_index).get_gpu(), .offset = 0, .index_size = static_cast<u8>(sizeof(primitive_index_t))});
					backend.cmd_draw_indexed_instanced(cmd, {.index_count_per_instance = static_cast<u32>(debug_draw.triangle_indices.size()), .instance_count = 1, .start_index_location = 0, .base_vertex_location = 0, .start_instance_location = 0});
					draw_count += 1;
				}
			}

			if (has_fade)
			{
				const f32 fade_constants[6] = {snapshot.screen.fade_color.x, snapshot.screen.fade_color.y, snapshot.screen.fade_color.z, fade_opacity, -1.0f, -1.0f};
				backend.cmd_bind_constants(cmd, {.data = fade_constants, .offset = constant_rp0, .count = 6, .param_index = 0});
				backend.cmd_bind_pipeline(cmd, {.pipeline = shaders[stock_world_renderer_shader_e::screen_overlay]});
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
				draw_count += 1;
			}

			backend.cmd_end_render_pass(cmd, {});
		}

		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t final_barrier = {
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_ps_resource,
			.texture	 = world_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		};
		backend.cmd_barrier(cmd, {.barriers = &final_barrier, .barrier_count = 1});
		backend.close_command_buffer(cmd);

		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_selection(
		gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		if (selected_entities.size == 0)
			return 0;

		const span_t<const stock_world_renderer_editor_item_t> items = prepare.get_editor_items();

		if (items.size == 0)
			return 0;

		gfx_backend_t&			  backend		   = gfx_backend_t::get();
		const render_resources_t& render_resources = render_resources_t::get();

		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const u32 rp_constants[2] = {core.get_scene_cbv(frame_index).get_index(), 0u};
		backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 2, .param_index = 0});

		gfx_handle_t bound_pipeline	 = {};
		bool		 index_buf_bound = false;
		u32			 draw_count		 = 0;

		for (size_t i = 0; i < items.size; ++i)
		{
			const stock_world_renderer_editor_item_t& item = items.data[i];

			if (item.kind == stock_world_renderer_primitive_kind_e::particle || item.selection_pipeline.is_null())
				continue;

			if (std::find(selected_entities.begin(), selected_entities.end(), item.entity_id) == selected_entities.end())
				continue;

			if (item.selection_pipeline != bound_pipeline)
			{
				backend.cmd_bind_pipeline(cmd, {.pipeline = item.selection_pipeline});
				bound_pipeline = item.selection_pipeline;
			}

			backend.cmd_bind_constants(cmd, {.data = &item.draw_id, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::draw_id), .count = 1, .param_index = 0});

			if (item.kind == stock_world_renderer_primitive_kind_e::mesh)
			{
				if (!index_buf_bound)
				{
					backend.cmd_bind_index_buffers(cmd, {.buffer = render_resources.get_mesh_context().get_indices_buffer(), .offset = 0, .index_size = static_cast<u8>(sizeof(primitive_index_t))});
					index_buf_bound = true;
				}

				backend.cmd_draw_indexed_instanced(cmd, {.index_count_per_instance = item.element_count, .instance_count = 1, .start_index_location = item.start_index, .base_vertex_location = 0, .start_instance_location = 0});
			}
			else
			{
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = item.element_count, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
			}

			++draw_count;
		}

		return draw_count;
	}

	u32 stock_world_renderer_passes_t::record_entity_ids(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		const span_t<const stock_world_renderer_editor_item_t> items = prepare.get_editor_items();

		if (items.size == 0)
			return 0;

		gfx_backend_t&			  backend		   = gfx_backend_t::get();
		const render_resources_t& render_resources = render_resources_t::get();

		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const u32 rp_constants[2] = {core.get_scene_cbv(frame_index).get_index(), 0u};
		backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 2, .param_index = 0});

		gfx_handle_t bound_pipeline	 = {};
		bool		 index_buf_bound = false;
		u32			 draw_count		 = 0;

		size_t i = 0;

		while (i < items.size)
		{
			const stock_world_renderer_editor_item_t& item = items.data[i];

			if (item.has_id_pass == 0 || item.id_pipeline.is_null())
			{
				++i;
				continue;
			}

			u32	   instance_count = item.instance_count;
			size_t run_end		  = i + 1;

			if (item.kind != stock_world_renderer_primitive_kind_e::particle)
			{
				while (run_end < items.size)
				{
					const stock_world_renderer_editor_item_t& next = items.data[run_end];

					if (next.has_id_pass == 0 || next.kind != item.kind || next.id_pipeline != item.id_pipeline || next.element_count != item.element_count || next.start_index != item.start_index || next.draw_id != item.draw_id + instance_count)
						break;

					++instance_count;
					++run_end;
				}
			}

			if (item.id_pipeline != bound_pipeline)
			{
				backend.cmd_bind_pipeline(cmd, {.pipeline = item.id_pipeline});
				bound_pipeline = item.id_pipeline;
			}

			backend.cmd_bind_constants(cmd, {.data = &item.draw_id, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::draw_id), .count = 1, .param_index = 0});

			if (item.kind == stock_world_renderer_primitive_kind_e::mesh)
			{
				if (!index_buf_bound)
				{
					backend.cmd_bind_index_buffers(cmd, {.buffer = render_resources.get_mesh_context().get_indices_buffer(), .offset = 0, .index_size = static_cast<u8>(sizeof(primitive_index_t))});
					index_buf_bound = true;
				}

				backend.cmd_draw_indexed_instanced(cmd, {.index_count_per_instance = item.element_count, .instance_count = instance_count, .start_index_location = item.start_index, .base_vertex_location = 0, .start_instance_location = 0});
			}
			else
			{
				backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = item.element_count, .instance_count = instance_count, .start_vertex_location = 0, .start_instance_location = 0});
			}

			++draw_count;
			i = run_end;
		}

		return draw_count;
	}
}
