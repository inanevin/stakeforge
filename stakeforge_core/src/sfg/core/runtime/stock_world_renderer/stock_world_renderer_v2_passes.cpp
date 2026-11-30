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

#include "stock_world_renderer_v2_passes.hpp"
#include "stock_world_renderer_v2_core_context.hpp"
#include "stock_world_renderer_v2_gpu_data.hpp"
#include "stock_world_renderer_v2_prepare.hpp"
#include "stock_world_renderer_v2_snapshot.hpp"

#include "core/data/inplace_vector.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/barrier_description.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/runtime/render/render_resources.hpp"

#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		void execute_mesh_batches(gfx_handle_t cmd, const stock_world_renderer_v2_core_context_t& core, span_t<const stock_world_renderer_v2_draw_batch_t> batches, u8 frame_index, u32 view_index)
		{
			if (batches.size == 0)
				return;

			gfx_backend&			  backend		   = gfx_backend::get();
			const render_resources_t& render_resources = render_resources_t::get();

			const u32 rp_constants[2] = {
				core.get_scene_cbv(frame_index).get_index(),
				view_index,
			};

			backend.cmd_bind_constants(cmd, {.data = rp_constants, .offset = stock_world_renderer_v2_constant_scene_cbv, .count = static_cast<u8>(std::size(rp_constants)), .param_index = 0});
			backend.cmd_bind_index_buffers(cmd,
										   {
											   .buffer	   = render_resources.get_mesh_context().get_indices_buffer(),
											   .offset	   = 0,
											   .index_size = static_cast<u8>(sizeof(primitive_index)),
										   });

			gfx_handle_t bound_pipeline = {};

			for (size_t i = 0; i < batches.size; ++i)
			{
				const stock_world_renderer_v2_draw_batch_t& batch = batches.data[i];

				if (batch.pipeline != bound_pipeline)
				{
					backend.cmd_bind_pipeline(cmd, {.pipeline = batch.pipeline});
					bound_pipeline = batch.pipeline;
				}

				backend.cmd_bind_constants(cmd, {.data = &batch.draw_id, .offset = stock_world_renderer_v2_constant_draw_id, .count = 1, .param_index = 0});
				backend.cmd_draw_indexed_instanced(cmd,
												   {
													   .index_count_per_instance = batch.index_count,
													   .instance_count			 = batch.instance_count,
													   .start_index_location	 = batch.start_index,
													   .base_vertex_location	 = 0,
													   .start_instance_location	 = 0,
												   });
			}
		}
	}

	void stock_world_renderer_v2_passes_t::record_prepare(
		stock_world_renderer_v2_core_context_t& core, stock_world_renderer_v2_prepare_t& prepare, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index)
	{
		ZoneScoped;

		gfx_backend&	   backend = gfx_backend::get();
		const gfx_handle_t cmd	   = core.get_command_buffer_prepare(frame_index);

		backend.reset_command_buffer(cmd);
		BEGIN_DEBUG_EVENT((&backend), cmd, "world_v2_prepare");

		prepare.prepare(core, snapshot, main_view, interpolation_alpha, frame_index, cmd);

		const u32 shader_read = resource_state_non_ps_resource | resource_state_ps_resource;

		inplace_vector_t<barrier_t, 12> barriers = {};
		barriers.push_back({
			.from_states = resource_state_copy_dest,
			.to_states	 = shader_read,
			.resource_t	 = core.get_views_buffer(frame_index).get_gpu(),
			.flags		 = barrier_flags::baf_is_resource,
		});

		if (prepare.get_shadow_views().size != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource_t	 = core.get_shadow_context().get_shadow_views_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags::baf_is_resource,
			});
		}

		if (!snapshot.entities.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource_t	 = core.get_entities_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags::baf_is_resource,
			});

			if (!prepare.is_motion_off())
			{
				barriers.push_back({
					.from_states = resource_state_copy_dest,
					.to_states	 = shader_read,
					.resource_t	 = core.get_previous_entities_buffer(frame_index).get_gpu(),
					.flags		 = barrier_flags::baf_is_resource,
				});
			}
		}

		if (!snapshot.bones.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource_t	 = core.get_bones_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags::baf_is_resource,
			});

			if (!prepare.is_motion_off())
			{
				barriers.push_back({
					.from_states = resource_state_copy_dest,
					.to_states	 = shader_read,
					.resource_t	 = core.get_previous_bones_buffer(frame_index).get_gpu(),
					.flags		 = barrier_flags::baf_is_resource,
				});
			}
		}

		if (!snapshot.materials.empty())
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = shader_read,
				.resource_t	 = core.get_materials_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags::baf_is_resource,
			});
		}

		if (prepare.get_mesh_instance_count() != 0)
		{
			barriers.push_back({
				.from_states = resource_state_copy_dest,
				.to_states	 = resource_state_non_ps_resource,
				.resource_t	 = core.get_mesh_instances_buffer(frame_index).get_gpu(),
				.flags		 = barrier_flags::baf_is_resource,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = barriers.data(), .barrier_count = static_cast<u16>(barriers.size())});

		END_DEBUG_EVENT((&backend), cmd);
		backend.close_command_buffer(cmd);
	}

	void stock_world_renderer_v2_passes_t::record_shadows(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		const stock_world_renderer_v2_shadow_context_t& shadow_context = core.get_shadow_context();

		if (shadow_context.get_view_max() == 0)
			return;

		gfx_backend&	   backend = gfx_backend::get();
		const gfx_handle_t cmd	   = shadow_context.get_command_buffer(frame_index);

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const span_t<const stock_world_renderer_v2_shadow_view_t> shadow_views	 = prepare.get_shadow_views();
		const span_t<const stock_world_renderer_v2_draw_batch_t>  shadow_batches = prepare.get_shadow_batches();

		if (shadow_views.size == 0)
		{
			backend.close_command_buffer(cmd);
			return;
		}

		inplace_vector_t<barrier_t, STOCK_WORLD_RENDERER_V2_SHADOW_ALLOCATION_CAPACITY> barriers = {};

		for (size_t i = 0; i < shadow_views.size; ++i)
		{
			const stock_world_renderer_v2_shadow_view_t& view = shadow_views.data[i];

			if (view.layer_index != 0)
				continue;

			barriers.push_back({
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_depth_write,
				.texture	 = view.texture,
				.flags		 = barrier_flags::baf_is_texture,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = barriers.data(), .barrier_count = static_cast<u16>(barriers.size())});

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_v2_shadows");

		for (size_t i = 0; i < shadow_views.size; ++i)
		{
			const stock_world_renderer_v2_shadow_view_t& view = shadow_views.data[i];

			backend.cmd_begin_render_pass_depth_only(cmd,
													 {
														 .depth_stencil_attachment =
															 {
																 .texture		 = view.texture,
																 .clear_stencil	 = 0,
																 .clear_depth	 = 1.0f,
																 .depth_load_op	 = load_op::clear,
																 .depth_store_op = store_op::store,
																 .view_index	 = view.layer_index,
															 },
													 });

			backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = view.resolution.x, .height = view.resolution.y});
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = view.resolution.x, .height = view.resolution.y});

			const span_t<const stock_world_renderer_v2_draw_batch_t> view_batches = {
				.data = shadow_batches.data + view.batch_offset,
				.size = view.batch_count,
			};

			execute_mesh_batches(cmd, core, view_batches, frame_index, view.gpu_view_index);

			backend.cmd_end_render_pass(cmd, {});
		}

		END_DEBUG_EVENT((&backend), cmd);

		barriers.resize(0);

		for (size_t i = 0; i < shadow_views.size; ++i)
		{
			const stock_world_renderer_v2_shadow_view_t& view = shadow_views.data[i];

			if (view.layer_index != 0)
				continue;

			barriers.push_back({
				.from_states = resource_state_depth_write,
				.to_states	 = resource_state_ps_resource,
				.texture	 = view.texture,
				.flags		 = barrier_flags::baf_is_texture,
			});
		}

		backend.cmd_barrier(cmd, {.barriers = barriers.data(), .barrier_count = static_cast<u16>(barriers.size())});
		backend.close_command_buffer(cmd);
	}

	void stock_world_renderer_v2_passes_t::record_depth_prepass(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend&	   backend		 = gfx_backend::get();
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
			.flags		 = barrier_flags::baf_is_texture,
		};

		backend.cmd_barrier(cmd, {.barriers = &begin_barrier, .barrier_count = 1});

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_v2_depth_prepass");
		backend.cmd_begin_render_pass_depth_only(cmd,
												 {
													 .depth_stencil_attachment =
														 {
															 .texture		 = depth_texture,
															 .clear_stencil	 = 0,
															 .clear_depth	 = 0.0f,
															 .depth_load_op	 = load_op::clear,
															 .depth_store_op = store_op::store,
															 .view_index	 = 0,
														 },
												 });

		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		execute_mesh_batches(cmd, core, prepare.get_depth_batches(), frame_index, 0u);

		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t end_barrier = {
			.from_states = resource_state_depth_write,
			.to_states	 = resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource,
			.texture	 = depth_texture,
			.flags		 = barrier_flags::baf_is_texture,
		};

		backend.cmd_barrier(cmd, {.barriers = &end_barrier, .barrier_count = 1});
		backend.close_command_buffer(cmd);
	}

	void stock_world_renderer_v2_passes_t::record_gbuffer(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		gfx_backend&	   backend			= gfx_backend::get();
		const gfx_handle_t cmd				= core.get_command_buffer_gbuffer(frame_index);
		const gfx_handle_t depth_texture	= core.get_depth_texture(frame_index);
		const gfx_handle_t gbuffer_albedo	= core.get_gbuffer_albedo(frame_index);
		const gfx_handle_t gbuffer_normal	= core.get_gbuffer_normal(frame_index);
		const gfx_handle_t gbuffer_orm		= core.get_gbuffer_orm(frame_index);
		const gfx_handle_t gbuffer_emissive = core.get_gbuffer_emissive(frame_index);
		const vec2u16_t	   size				= core.get_size();

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = global_layout});
		backend.cmd_bind_constants(cmd, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const barrier_t begin_barriers[4] = {
			{
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_render_target,
				.texture	 = gbuffer_albedo,
				.flags		 = barrier_flags::baf_is_texture,
			},
			{
				.from_states = resource_state_non_ps_resource | resource_state_ps_resource,
				.to_states	 = resource_state_render_target,
				.texture	 = gbuffer_normal,
				.flags		 = barrier_flags::baf_is_texture,
			},
			{
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_render_target,
				.texture	 = gbuffer_orm,
				.flags		 = barrier_flags::baf_is_texture,
			},
			{
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_render_target,
				.texture	 = gbuffer_emissive,
				.flags		 = barrier_flags::baf_is_texture,
			},
		};

		backend.cmd_barrier(cmd, {.barriers = begin_barriers, .barrier_count = static_cast<u16>(std::size(begin_barriers))});

		const render_pass_color_attachment_t color_attachments[4] = {
			{
				.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
				.texture	 = gbuffer_albedo,
				.load_op	 = load_op::clear,
				.store_op	 = store_op::store,
				.view_index	 = 0,
			},
			{
				.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
				.texture	 = gbuffer_normal,
				.load_op	 = load_op::clear,
				.store_op	 = store_op::store,
				.view_index	 = 0,
			},
			{
				.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
				.texture	 = gbuffer_orm,
				.load_op	 = load_op::clear,
				.store_op	 = store_op::store,
				.view_index	 = 0,
			},
			{
				.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
				.texture	 = gbuffer_emissive,
				.load_op	 = load_op::clear,
				.store_op	 = store_op::store,
				.view_index	 = 0,
			},
		};

		BEGIN_DEBUG_EVENT((&backend), cmd, "world_v2_gbuffer");
		backend.cmd_begin_render_pass_depth_read_only(cmd,
													  {
														  .color_attachments = color_attachments,
														  .depth_stencil_attachment =
															  {
																  .texture			= depth_texture,
																  .clear_stencil	= 0,
																  .clear_depth		= 0.0f,
																  .depth_load_op	= load_op::load,
																  .stencil_load_op	= load_op::none,
																  .depth_store_op	= store_op::store,
																  .stencil_store_op = store_op::none,
																  .view_index		= 1,
															  },
														  .color_attachment_count = static_cast<u8>(std::size(color_attachments)),
													  });

		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = size.x, .height = size.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = size.x, .height = size.y});

		execute_mesh_batches(cmd, core, prepare.get_gbuffer_batches(), frame_index, 0u);

		backend.cmd_end_render_pass(cmd, {});
		END_DEBUG_EVENT((&backend), cmd);

		const barrier_t end_barriers[4] = {
			{
				.from_states = resource_state_render_target,
				.to_states	 = resource_state_ps_resource,
				.texture	 = gbuffer_albedo,
				.flags		 = barrier_flags::baf_is_texture,
			},
			{
				.from_states = resource_state_render_target,
				.to_states	 = resource_state_non_ps_resource | resource_state_ps_resource,
				.texture	 = gbuffer_normal,
				.flags		 = barrier_flags::baf_is_texture,
			},
			{
				.from_states = resource_state_render_target,
				.to_states	 = resource_state_ps_resource,
				.texture	 = gbuffer_orm,
				.flags		 = barrier_flags::baf_is_texture,
			},
			{
				.from_states = resource_state_render_target,
				.to_states	 = resource_state_ps_resource,
				.texture	 = gbuffer_emissive,
				.flags		 = barrier_flags::baf_is_texture,
			},
		};

		backend.cmd_barrier(cmd, {.barriers = end_barriers, .barrier_count = static_cast<u16>(std::size(end_barriers))});
		backend.close_command_buffer(cmd);
	}
}
