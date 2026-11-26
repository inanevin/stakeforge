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

#include "stock_world_renderer_gi_context.hpp"
#include "stock_world_renderer_context.hpp"
#include "stock_world_renderer_gi_state.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "world_render_config.hpp"
#include "world_renderer_view.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/engine/perf_metrics.hpp"
#include "core/runtime/render/render_globals.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"
#include <tracy/Tracy.hpp>

namespace sfg
{
	void stock_world_renderer_gi_context_t::init(const world_render_context_config_t& config)
	{
		SFG_ASSERT(config.gi.cascade_count > 0 && config.gi.cascade_count <= brixelizer_gi_settings_t::MAX_CASCADES);
		SFG_ASSERT(config.gi.voxel_size > 0.0f && std::isfinite(config.gi.voxel_size));
		SFG_ASSERT(config.gi.resolution < gi_resolution_e::count);
		SFG_ASSERT(config.gi.max_bricks_per_bake > 0 && config.gi.max_bricks_per_bake <= (1u << 18));

		_record_timings	 = config.record_timings;
		_config			 = config.gi;
		_mesh_capacity	 = config.mesh_draw_max;
		_entity_capacity = config.entity_max;
		_bone_capacity	 = config.bone_max;
		_active			 = false;
		_failed			 = false;

		// cache shaders before the render thread needs them
		const shader_internals_t* shader = resource_manager_t::get().find_internals<shader_internals_t>("shaders/lighting/brixelizer_prepare.hlsl"_hs);
		_prepare_shader					 = render_resources_t::get().get_shader_hw(shader->psos[0]);

		const shader_internals_t* environment_shader = resource_manager_t::get().find_internals<shader_internals_t>("shaders/lighting/brixelizer_environment.hlsl"_hs);
		_environment_shader							 = render_resources_t::get().get_shader_hw(environment_shader->psos[0]);
	}

	void stock_world_renderer_gi_context_t::uninit()
	{
		if (_state != nullptr)
			destroy_resources();

		_prepare_shader		= {};
		_environment_shader = {};
		_config				= {};
		_mesh_capacity		= 0;
		_entity_capacity	= 0;
		_bone_capacity		= 0;
		_active				= false;
		_failed				= false;
	}

	void stock_world_renderer_gi_context_t::create_resources(vec2u16_t size)
	{
		SFG_ASSERT(_state == nullptr);

		if (_failed)
			return;

		_state				   = new stock_world_renderer_gi_state_t{};
		const bool initialized = _state->init(size, _mesh_capacity, _entity_capacity, _bone_capacity, _config, _record_timings);

		if (!initialized)
		{
			destroy_resources();
			_failed = true;
		}
	}

	void stock_world_renderer_gi_context_t::destroy_resources()
	{
		SFG_ASSERT(_state != nullptr);
		_state->uninit();
		delete _state;
		_state			 = nullptr;
		_active			 = false;
		_failed			 = false;
		_compute_pending = false;
	}

	void stock_world_renderer_gi_context_t::resize(vec2u16_t size)
	{
		_failed = false;
		if (_state == nullptr)
			return;

		destroy_resources();
		create_resources(size);
	}

	i64 stock_world_renderer_gi_context_t::collect_timings(u8 frame_index) const
	{
		if (_state == nullptr)
			return 0;

		gfx_backend&	backend			 = gfx_backend::get();
		perf_metrics_t& metrics			 = perf_metrics_t::get();
		i64				graphics_time_us = 0;
		perf_metric_t	gi_metric{.name = "GI", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
		const bool		gi_collected = backend.get_timing(_state->commands[frame_index], gi_metric);

		if (gi_collected)
		{
			metrics.add_metric_render(SFG_PERF_METRIC_GPU_GI, gi_metric);

			if (gi_metric.queue == gpu_timing_queue_e::graphics)
				graphics_time_us += gi_metric.value;
		}

		perf_metric_t history_metric{.name = "GI history", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
		const bool	  history_collected = backend.get_timing(_state->history_commands[frame_index], history_metric);

		if (history_collected)
		{
			metrics.add_metric_render(SFG_PERF_METRIC_GPU_GI_HISTORY, history_metric);

			if (history_metric.queue == gpu_timing_queue_e::graphics)
				graphics_time_us += history_metric.value;
		}

		return graphics_time_us;
	}

	void stock_world_renderer_gi_context_t::prepare(const stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, const world_renderer_view_t& view, u8 frame_index)
	{
		ZoneScoped;

		_active = snapshot.environment.gi.enabled;

		if (_failed)
			return;

		if (!_active)
		{
			// discard old history while waiting for resource retirement
			if (_state != nullptr)
				_state->history_valid = false;

			return;
		}

		// sync geometry and live lighting settings from the snapshot
		const bool updated = _state->update_instances(snapshot, prep_data);

		if (!updated)
		{
			_failed = true;
			return;
		}

		_state->settings = snapshot.environment.gi;

		if (_state->camera_id != snapshot.post_process.camera_id)
			_state->history_valid = false;

		_state->camera_id = snapshot.post_process.camera_id;
		_state->prepare_motion(snapshot, prep_data, frame_index, ctx.get_core_context().get_command_buffer_prepare(frame_index));

		const stock_world_renderer_gi_state_t::prepare_data_t data{
			.previous_view_proj = _state->history_valid ? _state->previous_projection * _state->previous_view : view.view_proj,
			.size				= {ctx.get_core_context().get_size().x, ctx.get_core_context().get_size().y},
			.previous_entities	= gfx_backend::get().get_resource_gpu_index(_state->previous_entities[frame_index]),
			.reset_history		= _state->history_valid ? 0u : 1u,
			.previous_bones		= gfx_backend::get().get_resource_gpu_index(_state->previous_bones[frame_index]),
		};

		SFG_MEMCPY(_state->mapped_constants[frame_index], &data, sizeof(data));
	}

	void stock_world_renderer_gi_context_t::begin_compute(u8 frame_index)
	{
		stock_world_renderer_gi_state_t& state		  = *_state;
		gfx_backend&					 backend	  = gfx_backend::get();
		const gfx_handle_t				 semaphore	  = state.semaphores[frame_index];
		const u64						 inputs_ready = ++state.semaphore_values[frame_index];
		backend.queue_signal(backend.get_queue_gfx(), &semaphore, &inputs_ready, 1);
		backend.queue_wait(backend.get_queue_compute(), &semaphore, &inputs_ready, 1);
	}

	void stock_world_renderer_gi_context_t::render(const stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& view, u8 frame_index, gpu_index_t global_cbv_index)
	{
		ZoneScoped;

		if (!is_active())
			return;

		stock_world_renderer_gi_state_t& state	 = *_state;
		gfx_backend&					 backend = gfx_backend::get();
		const gfx_handle_t				 command = state.commands[frame_index];
		backend.reset_command_buffer(command);
		BEGIN_DEBUG_EVENT((&backend), command, "brixelizer_gi");

		// unpack normals before the sdk reads them
		const gfx_handle_t writable[] = {state.normals, state.history_light};

		for (gfx_handle_t texture : writable)
		{
			const barrier_t barrier{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = texture, .flags = baf_is_texture};
			backend.cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
		}

		backend.cmd_bind_layout_compute(command, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(command, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const gpu_index_t indices[] = {
			backend.get_resource_gpu_index(state.constants[frame_index]),
			ctx.get_core_context().get_gbuffer_normal_index(frame_index),
			backend.get_texture_gpu_index(state.normals, 1),
			backend.get_texture_gpu_index(state.history_light, 1),
		};

		backend.cmd_bind_constants_compute(command, {.data = indices, .offset = constant_rp0, .count = 4, .param_index = 0});
		backend.cmd_bind_pipeline_compute(command, {.pipeline = _prepare_shader});
		backend.cmd_dispatch(command, {.group_size_x = (state.size.x + 7u) / 8u, .group_size_y = (state.size.y + 7u) / 8u, .group_size_z = 1});

		for (gfx_handle_t texture : writable)
		{
			const barrier_t barrier{.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = texture, .flags = baf_is_texture};
			backend.cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
		}

		// the graphics adapter records amd's passes into this command buffer
		const gfx_handle_t environment = state.prepare_environment(ctx, snapshot, command, _environment_shader);

		const brixelizer_gi_dispatch_t dispatch{
			.view						  = view.view,
			.projection					  = view.proj,
			.previous_view				  = state.history_valid ? state.previous_view : view.view,
			.previous_projection		  = state.history_valid ? state.previous_projection : view.proj,
			.camera_position			  = view.pos,
			.depth						  = ctx.get_core_context().get_depth_texture(frame_index),
			.normals					  = state.normals,
			.roughness					  = ctx.get_core_context().get_gbuffer_orm_texture(frame_index),
			.motion						  = state.motion,
			.history_depth				  = state.history_valid ? state.history_depth : ctx.get_core_context().get_depth_texture(frame_index),
			.history_normals			  = state.history_valid ? state.history_normals : state.normals,
			.history_light				  = state.history_light,
			.diffuse					  = state.diffuse,
			.specular					  = state.specular,
			.environment				  = environment,
			.environment_map_intensity	  = state.settings.environment_map_intensity,
			.max_ray_distance			  = state.settings.max_ray_distance,
			.diffuse_ray_pushoff		  = state.settings.diffuse_ray_pushoff,
			.specular_ray_pushoff		  = state.settings.specular_ray_pushoff,
			.specular_roughness_threshold = state.settings.specular_roughness_threshold,
		};

		const bool succeeded = state.gi.dispatch(command, dispatch);

		// expose the outputs to deferred lighting only after a successful dispatch
		if (succeeded)
		{
			auto* lighting				= reinterpret_cast<stock_world_renderer_render_pass_data_deferred_lighting_gpu_t*>(ctx.get_core_context().get_mapped_deferred_lighting_render_pass_data(frame_index));
			lighting->gi_diffuse_index	= backend.get_texture_gpu_index(state.diffuse, 0);
			lighting->gi_specular_index = backend.get_texture_gpu_index(state.specular, 0);
			lighting->gi_motion_index	= backend.get_texture_gpu_index(state.motion, 0);

			lighting->gi_diffuse_intensity	= state.settings.diffuse_intensity;
			lighting->gi_specular_intensity = state.settings.specular_intensity;
		}
		else
			_failed = true;

		END_DEBUG_EVENT((&backend), command);
		backend.close_command_buffer(command);
		backend.submit_commands(backend.get_queue_compute(), &command, 1);

		const gfx_handle_t semaphore = state.semaphores[frame_index];
		const u64		   gi_ready	 = ++state.semaphore_values[frame_index];
		backend.queue_signal(backend.get_queue_compute(), &semaphore, &gi_ready, 1);
		backend.queue_wait(backend.get_queue_gfx(), &semaphore, &gi_ready, 1);
		_compute_pending = true;

		state.previous_view		  = view.view;
		state.previous_projection = view.proj;
	}

	void stock_world_renderer_gi_context_t::finish_compute(const stock_world_renderer_context_t& ctx, gfx_handle_t command, u8 frame_index)
	{
		if (!_compute_pending)
			return;

		stock_world_renderer_gi_state_t& state	 = *_state;
		gfx_backend&					 backend = gfx_backend::get();

		const barrier_t inputs[] = {
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = ctx.get_core_context().get_gbuffer_orm_texture(frame_index), .flags = baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_depth_read | resource_state_ps_resource | resource_state_non_ps_resource, .texture = ctx.get_core_context().get_depth_texture(frame_index), .flags = baf_is_texture},
		};

		backend.cmd_barrier(command, {.barriers = inputs, .barrier_count = 2});

		if (!_failed)
		{
			const gfx_handle_t outputs[] = {state.diffuse, state.specular, state.motion};

			for (gfx_handle_t output : outputs)
			{
				const barrier_t barrier{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = output, .flags = baf_is_texture};
				backend.cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
			}
		}

		_compute_pending = false;
	}

	void stock_world_renderer_gi_context_t::prepare_motion(gfx_handle_t command, render_pass_color_attachment_t& attachment, u8 frame_index) const
	{
		gfx_backend& backend = gfx_backend::get();

		const barrier_t barrier{
			.from_states = resource_state_non_ps_resource,
			.to_states	 = resource_state_render_target,
			.texture	 = _state->motion,
			.flags		 = baf_is_texture,
		};

		backend.cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});

		attachment = {
			.clear_color = vec4f_t::zero,
			.texture	 = _state->motion,
			.load_op	 = load_op::clear,
			.store_op	 = store_op::store,
			.view_index	 = 1,
		};

		const gpu_index_t constants = backend.get_resource_gpu_index(_state->constants[frame_index]);
		backend.cmd_bind_constants(command, {.data = &constants, .offset = constant_rp7, .count = 1, .param_index = 0});
	}

	void stock_world_renderer_gi_context_t::finish_motion(gfx_handle_t command) const
	{
		const barrier_t barrier{
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_non_ps_resource,
			.texture	 = _state->motion,
			.flags		 = baf_is_texture,
		};

		gfx_backend::get().cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
	}

	void stock_world_renderer_gi_context_t::prepare_feedback(gfx_handle_t command, render_pass_color_attachment_t& attachment) const
	{
		const barrier_t barrier{
			.from_states = resource_state_non_ps_resource,
			.to_states	 = resource_state_render_target,
			.texture	 = _state->history_light,
			.flags		 = baf_is_texture,
		};
		gfx_backend::get().cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
		attachment = {
			.clear_color = vec4f_t::zero,
			.texture	 = _state->history_light,
			.load_op	 = load_op::clear,
			.store_op	 = store_op::store,
			.view_index	 = 2,
		};
	}

	void stock_world_renderer_gi_context_t::capture_history(const stock_world_renderer_context_t& ctx, u8 frame_index)
	{
		ZoneScoped;

		if (!is_active())
			return;

		stock_world_renderer_gi_state_t& state	 = *_state;
		gfx_backend&					 backend = gfx_backend::get();
		const gfx_handle_t				 command = state.history_commands[frame_index];
		backend.reset_command_buffer(command);

		// save the opaque result now, before forward rendering changes it
		const gfx_handle_t sources[]	   = {ctx.get_core_context().get_depth_texture(frame_index), state.normals};
		const gfx_handle_t destinations[]  = {state.history_depth, state.history_normals};
		const u32		   source_states[] = {resource_state_depth_read | resource_state_ps_resource | resource_state_non_ps_resource, resource_state_non_ps_resource};

		for (u32 i = 0; i < 2; ++i)
		{
			barrier_t barriers[] = {
				{.from_states = source_states[i], .to_states = resource_state_copy_source, .texture = sources[i], .flags = baf_is_texture},
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_copy_dest, .texture = destinations[i], .flags = baf_is_texture},
			};

			backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = 2});

			backend.cmd_copy_texture_to_texture(command, {.source = sources[i], .destination = destinations[i], .source_total_mips = 1, .destination_total_mips = 1});

			for (barrier_t& barrier : barriers)
				std::swap(barrier.from_states, barrier.to_states);

			backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = 2});
		}

		const barrier_t feedback_barrier{
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_non_ps_resource,
			.texture	 = state.history_light,
			.flags		 = baf_is_texture,
		};

		backend.cmd_barrier(command, {.barriers = &feedback_barrier, .barrier_count = 1});

		const gfx_handle_t outputs[] = {state.diffuse, state.specular, state.motion};

		for (gfx_handle_t output : outputs)
		{
			const barrier_t barrier{.from_states = resource_state_ps_resource, .to_states = resource_state_non_ps_resource, .texture = output, .flags = baf_is_texture};
			backend.cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
		}

		backend.close_command_buffer(command);
		backend.submit_commands(backend.get_queue_gfx(), &command, 1);

		state.history_valid = true;
		++state.frame;
	}
}
