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
#include "stock_world_renderer_core_context.hpp"
#include "stock_world_renderer_gpu_data.hpp"
#include "stock_world_renderer_shaders.hpp"
#include "stock_world_renderer_snapshot.hpp"

#include "core/data/frame_vector.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/barrier_description.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/runtime/engine/perf_metrics.hpp"
#include "core/runtime/render/render_globals.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

#include <algorithm>
#include <cmath>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		static constexpr u16 GI_ENVIRONMENT_SIZE = 128;

		struct gi_environment_params_t
		{
			vec4f_t		row0				= vec4f_t::zero;
			vec4f_t		row1				= vec4f_t::zero;
			vec4f_t		row2				= vec4f_t::zero;
			gpu_index_t source_texture		= NULL_GPU_INDEX;
			gpu_index_t destination_texture = NULL_GPU_INDEX;
			f32			mip_level			= 0.0f;
			u32			pad					= 0;
		};

		static_assert(sizeof(gi_environment_params_t) == 64);

		struct gi_candidate_t
		{
			u64 key			 = 0;
			u32 draw_index	 = 0;
			u32 start_vertex = 0;
			u32 start_index	 = 0;
			u32 index_count	 = 0;
			u8	dynamic		 = 0;
		};
	}

	void stock_world_renderer_gi_context_t::init(const world_render_context_config_t& config)
	{
		SFG_ASSERT(config.gi.cascade_count > 0 && config.gi.cascade_count <= brixelizer_gi_settings_t::MAX_CASCADES);
		SFG_ASSERT(config.gi.voxel_size > 0.0f && std::isfinite(config.gi.voxel_size));
		SFG_ASSERT(config.gi.resolution < gi_resolution_e::count);
		SFG_ASSERT(config.gi.max_bricks_per_bake > 0 && config.gi.max_bricks_per_bake <= (1u << 18));

		_record_timings			= config.record_timings;
		_config					= config.gi;
		_mesh_capacity			= config.mesh_draw_max;
		_gi_backend_initialized = false;
		_initialized			= false;
		_active					= false;
		_failed					= false;
		_history_valid			= false;
		_compute_pending		= false;
		_camera_id				= NULL_ENTITY_ID;
		_frame					= 0;
	}

	void stock_world_renderer_gi_context_t::uninit()
	{
		if (_initialized)
			destroy_resources();

		_config			= {};
		_settings		= {};
		_mesh_capacity	= 0;
		_record_timings = false;
		_active			= false;
		_failed			= false;
	}

	void stock_world_renderer_gi_context_t::create_resources(vec2u16_t size)
	{
		ZoneScoped;

		SFG_ASSERT(!_initialized);

		if (_failed)
			return;

		_size = size;
		_instances.reserve(_mesh_capacity);
		_next_instances.reserve(_mesh_capacity);

		_gi_backend_initialized = _gi.init(size, _config);

		if (!_gi_backend_initialized)
		{
			_initialized = true;
			destroy_resources();
			_failed = true;
			return;
		}

		gfx_backend_t&	backend		 = gfx_backend_t::get();
		resource_desc_t env_cbv_desc = {};
		env_cbv_desc.size			 = static_cast<u32>(sizeof(gi_environment_params_t));
		env_cbv_desc.flags			 = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
		env_cbv_desc.set_name("world_gi_env_cbv");

		bool ok = true;

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_semaphores[i]		 = backend.create_semaphore();
			_semaphore_values[i] = 0;
			_commands[i]		 = backend.create_command_buffer({.type = command_type_e::compute, .debug_name = "world_brixelizer_gi", .record_timings = _record_timings});
			_history_commands[i] = backend.create_command_buffer({.type = command_type_e::graphics, .debug_name = "world_gi_history", .record_timings = _record_timings});
			_env_cbvs[i].create(env_cbv_desc);

			if (_semaphores[i].is_null() || _commands[i].is_null() || _history_commands[i].is_null())
			{
				SFG_ERR("Failed to create GI command/sync resources");
				ok = false;
				break;
			}
		}

		if (ok)
		{
			_normals		 = create_texture(format_e::r16g16b16a16_sfloat, "world_gi_normals");
			_history_depth	 = create_texture(format_e::r32_sfloat, "world_gi_history_depth");
			_history_normals = create_texture(format_e::r16g16b16a16_sfloat, "world_gi_history_normals");
			_diffuse		 = create_texture(format_e::r16g16b16a16_sfloat, "world_gi_diffuse");
			_specular		 = create_texture(format_e::r16g16b16a16_sfloat, "world_gi_specular");

			texture_desc_t motion_desc{
				.texture_format = format_e::r16g16_sfloat,
				.initial_states = resource_state_non_ps_resource,
				.size			= _size,
				.flags			= tf_is_2d | tf_sampled | tf_render_target,
				.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::render_target}},
				.view_count		= 2,
			};

			motion_desc.set_name("world_gi_motion");
			_motion = backend.create_texture(motion_desc);

			texture_desc_t history_light_desc{
				.texture_format = format_e::r16g16b16a16_sfloat,
				.initial_states = resource_state_non_ps_resource,
				.size			= _size,
				.flags			= tf_is_2d | tf_sampled | tf_gpu_write | tf_render_target,
				.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::gpu_write}, {.type = view_type_e::render_target}},
				.view_count		= 3,
			};

			history_light_desc.set_name("world_gi_history_light");
			_history_light = backend.create_texture(history_light_desc);

			texture_desc_t environment_desc{
				.texture_format = format_e::r16g16b16a16_sfloat,
				.initial_states = resource_state_non_ps_resource,
				.size			= {GI_ENVIRONMENT_SIZE, GI_ENVIRONMENT_SIZE},
				.flags			= tf_is_2d | tf_cubemap | tf_sampled | tf_gpu_write,
				.views =
					{
						{.type = view_type_e::sampled, .level_count = 6, .is_cubemap = 1},
						{.type = view_type_e::gpu_write, .level_count = 6},
					},
				.view_count	  = 2,
				.array_length = 6,
			};

			environment_desc.set_name("world_gi_environment");
			_environment = backend.create_texture(environment_desc);

			const gfx_handle_t textures[] = {_normals, _motion, _history_depth, _history_normals, _history_light, _diffuse, _specular, _environment};

			for (gfx_handle_t texture : textures)
			{
				if (texture.is_null())
				{
					ok = false;
					break;
				}
			}
		}

		_initialized = true;

		if (!ok)
		{
			destroy_resources();
			_failed = true;
			return;
		}

		_normals_uav_index		 = backend.get_texture_gpu_index(_normals, 1);
		_history_light_uav_index = backend.get_texture_gpu_index(_history_light, 1);
		_diffuse_index			 = backend.get_texture_gpu_index(_diffuse, 0);
		_specular_index			 = backend.get_texture_gpu_index(_specular, 0);
		_motion_index			 = backend.get_texture_gpu_index(_motion, 0);
		_environment_uav_index	 = backend.get_texture_gpu_index(_environment, 1);
	}

	void stock_world_renderer_gi_context_t::destroy_resources()
	{
		ZoneScoped;

		SFG_ASSERT(_initialized);

		if (_gi_backend_initialized)
		{
			_gi.uninit();
			_gi_backend_initialized = false;
		}

		gfx_backend_t&	   backend	  = gfx_backend_t::get();
		const gfx_handle_t textures[] = {_normals, _motion, _history_depth, _history_normals, _history_light, _diffuse, _specular, _environment};

		for (gfx_handle_t texture : textures)
		{
			if (!texture.is_null())
				backend.destroy_texture(texture);
		}

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			if (!_semaphores[i].is_null())
				backend.destroy_semaphore(_semaphores[i]);

			if (!_commands[i].is_null())
				backend.destroy_command_buffer(_commands[i]);

			if (!_history_commands[i].is_null())
				backend.destroy_command_buffer(_history_commands[i]);

			if (!_env_cbvs[i].get_gpu().is_null())
				_env_cbvs[i].destroy();

			_semaphores[i]		 = {};
			_commands[i]		 = {};
			_history_commands[i] = {};
			_semaphore_values[i] = 0;
		}

		_instances.resize(0);
		_next_instances.resize(0);

		_normals					  = {};
		_motion						  = {};
		_history_depth				  = {};
		_history_normals			  = {};
		_history_light				  = {};
		_diffuse					  = {};
		_specular					  = {};
		_environment				  = {};
		_environment_source			  = {};
		_normals_uav_index			  = NULL_GPU_INDEX;
		_history_light_uav_index	  = NULL_GPU_INDEX;
		_diffuse_index				  = NULL_GPU_INDEX;
		_specular_index				  = NULL_GPU_INDEX;
		_motion_index				  = NULL_GPU_INDEX;
		_environment_uav_index		  = NULL_GPU_INDEX;
		_environment_capture_revision = 0;
		_camera_id					  = NULL_ENTITY_ID;
		_frame						  = 0;
		_size						  = vec2u16_t::zero;
		_previous_view				  = mat4x4_t::identity;
		_previous_projection		  = mat4x4_t::identity;
		_initialized				  = false;
		_active						  = false;
		_failed						  = false;
		_history_valid				  = false;
		_compute_pending			  = false;
	}

	void stock_world_renderer_gi_context_t::resize(vec2u16_t size)
	{
		_failed = false;

		if (!_initialized)
			return;

		destroy_resources();
		create_resources(size);
	}

	void stock_world_renderer_gi_context_t::prepare(const stock_world_renderer_snapshot_t& snapshot, span_t<const mat4x3_t> entity_models)
	{
		ZoneScoped;

		_active = snapshot.environment.gi.enabled;

		if (_failed || !_initialized)
			return;

		if (!_active)
		{
			_history_valid = false;
			return;
		}

		if (!update_instances(snapshot, entity_models))
		{
			_failed = true;
			return;
		}

		_settings = snapshot.environment.gi;

		if (_camera_id != snapshot.main_view.entity)
			_history_valid = false;

		_camera_id = snapshot.main_view.entity;
	}

	void stock_world_renderer_gi_context_t::begin_compute(u8 frame_index)
	{
		gfx_backend_t&	   backend		= gfx_backend_t::get();
		const gfx_handle_t semaphore	= _semaphores[frame_index];
		const u64		   inputs_ready = ++_semaphore_values[frame_index];

		backend.queue_signal(backend.get_queue_gfx(), &semaphore, &inputs_ready, 1);
		backend.queue_wait(backend.get_queue_compute(), &semaphore, &inputs_ready, 1);
	}

	void stock_world_renderer_gi_context_t::render(
		const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& view, u8 frame_index, gpu_index_t global_cbv_index)
	{
		ZoneScoped;

		if (!is_active())
			return;

		gfx_backend_t&	   backend = gfx_backend_t::get();
		const gfx_handle_t command = _commands[frame_index];

		backend.reset_command_buffer(command);
		BEGIN_DEBUG_EVENT((&backend), command, "world_brixelizer_gi");

		const barrier_t prepare_begin[2] = {
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = _normals, .flags = baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = _history_light, .flags = baf_is_texture},
		};
		backend.cmd_barrier(command, {.barriers = prepare_begin, .barrier_count = 2});

		const gpu_index_t scene_cbv_index = core.get_scene_cbv(frame_index).get_index();
		const u32		  pass_indices[2] = {_normals_uav_index, _history_light_uav_index};

		backend.cmd_bind_layout_compute(command, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(command, {.data = &global_cbv_index, .offset = constant_global0, .count = 1, .param_index = 0});
		backend.cmd_bind_constants_compute(command, {.data = &scene_cbv_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::scene_cbv), .count = 1, .param_index = 0});
		backend.cmd_bind_constants_compute(command, {.data = pass_indices, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 2, .param_index = 0});
		backend.cmd_bind_pipeline_compute(command, {.pipeline = shaders[stock_world_renderer_shader_e::brixelizer_prepare]});
		backend.cmd_dispatch(command, {.group_size_x = (_size.x + 7u) / 8u, .group_size_y = (_size.y + 7u) / 8u, .group_size_z = 1});

		const barrier_t prepare_end[2] = {
			{.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = _normals, .flags = baf_is_texture},
			{.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = _history_light, .flags = baf_is_texture},
		};
		backend.cmd_barrier(command, {.barriers = prepare_end, .barrier_count = 2});

		const gfx_handle_t environment = prepare_environment(core, shaders, snapshot, frame_index, command);

		const brixelizer_gi_dispatch_t dispatch{
			.view						  = view.view,
			.projection					  = view.proj,
			.previous_view				  = _history_valid ? _previous_view : view.view,
			.previous_projection		  = _history_valid ? _previous_projection : view.proj,
			.camera_position			  = view.pos,
			.depth						  = core.get_depth_texture(frame_index),
			.normals					  = _normals,
			.roughness					  = core.get_gbuffer_orm(frame_index),
			.motion						  = _motion,
			.history_depth				  = _history_valid ? _history_depth : core.get_depth_texture(frame_index),
			.history_normals			  = _history_valid ? _history_normals : _normals,
			.history_light				  = _history_light,
			.diffuse					  = _diffuse,
			.specular					  = _specular,
			.environment				  = environment,
			.environment_map_intensity	  = _settings.environment_map_intensity,
			.max_ray_distance			  = _settings.max_ray_distance,
			.diffuse_ray_pushoff		  = _settings.diffuse_ray_pushoff,
			.specular_ray_pushoff		  = _settings.specular_ray_pushoff,
			.specular_roughness_threshold = _settings.specular_roughness_threshold,
		};

		const bool succeeded = _gi.dispatch(command, dispatch);

		if (!succeeded)
			_failed = true;

		END_DEBUG_EVENT((&backend), command);
		backend.close_command_buffer(command);
		backend.submit_commands(backend.get_queue_compute(), &command, 1);

		const gfx_handle_t semaphore = _semaphores[frame_index];
		const u64		   gi_ready	 = ++_semaphore_values[frame_index];
		backend.queue_signal(backend.get_queue_compute(), &semaphore, &gi_ready, 1);
		backend.queue_wait(backend.get_queue_gfx(), &semaphore, &gi_ready, 1);
		_compute_pending = true;

		_previous_view		 = view.view;
		_previous_projection = view.proj;
	}

	void stock_world_renderer_gi_context_t::finish_compute(const stock_world_renderer_core_context_t& core, gfx_handle_t command, u8 frame_index)
	{
		if (!_compute_pending)
			return;

		gfx_backend_t& backend = gfx_backend_t::get();

		barrier_t barriers[5] = {
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = core.get_gbuffer_orm(frame_index), .flags = baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_depth_read | resource_state_ps_resource | resource_state_non_ps_resource, .texture = core.get_depth_texture(frame_index), .flags = baf_is_texture},
		};
		u16 count = 2;

		if (!_failed)
		{
			barriers[count++] = {.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = _diffuse, .flags = baf_is_texture};
			barriers[count++] = {.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = _specular, .flags = baf_is_texture};
			barriers[count++] = {.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = _motion, .flags = baf_is_texture};
		}

		backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = count});
		_compute_pending = false;
	}

	void stock_world_renderer_gi_context_t::prepare_motion(gfx_handle_t command, render_pass_color_attachment_t& attachment) const
	{
		const barrier_t barrier = {
			.from_states = resource_state_non_ps_resource,
			.to_states	 = resource_state_render_target,
			.texture	 = _motion,
			.flags		 = baf_is_texture,
		};

		gfx_backend_t::get().cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});

		attachment = {
			.clear_color = vec4f_t::zero,
			.texture	 = _motion,
			.load_op	 = load_op_e::clear,
			.store_op	 = store_op_e::store,
			.view_index	 = 1,
		};
	}

	void stock_world_renderer_gi_context_t::finish_motion(gfx_handle_t command) const
	{
		const barrier_t barrier = {
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_non_ps_resource,
			.texture	 = _motion,
			.flags		 = baf_is_texture,
		};

		gfx_backend_t::get().cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});
	}

	void stock_world_renderer_gi_context_t::prepare_feedback(gfx_handle_t command, render_pass_color_attachment_t& attachment) const
	{
		const barrier_t barrier = {
			.from_states = resource_state_non_ps_resource,
			.to_states	 = resource_state_render_target,
			.texture	 = _history_light,
			.flags		 = baf_is_texture,
		};

		gfx_backend_t::get().cmd_barrier(command, {.barriers = &barrier, .barrier_count = 1});

		attachment = {
			.clear_color = vec4f_t::zero,
			.texture	 = _history_light,
			.load_op	 = load_op_e::clear,
			.store_op	 = store_op_e::store,
			.view_index	 = 2,
		};
	}

	void stock_world_renderer_gi_context_t::capture_history(const stock_world_renderer_core_context_t& core, u8 frame_index)
	{
		ZoneScoped;

		if (!is_active())
			return;

		gfx_backend_t&	   backend = gfx_backend_t::get();
		const gfx_handle_t command = _history_commands[frame_index];

		backend.reset_command_buffer(command);
		BEGIN_DEBUG_EVENT((&backend), command, "world_gi_history");

		const gfx_handle_t sources[2]		= {core.get_depth_texture(frame_index), _normals};
		const gfx_handle_t destinations[2]	= {_history_depth, _history_normals};
		const u32		   source_states[2] = {resource_state_depth_read | resource_state_ps_resource | resource_state_non_ps_resource, resource_state_non_ps_resource};

		for (u32 i = 0; i < 2; ++i)
		{
			barrier_t copy_barriers[2] = {
				{.from_states = source_states[i], .to_states = resource_state_copy_source, .texture = sources[i], .flags = baf_is_texture},
				{.from_states = resource_state_non_ps_resource, .to_states = resource_state_copy_dest, .texture = destinations[i], .flags = baf_is_texture},
			};
			backend.cmd_barrier(command, {.barriers = copy_barriers, .barrier_count = 2});

			backend.cmd_copy_texture_to_texture(command, {.source = sources[i], .destination = destinations[i], .source_total_mips = 1, .destination_total_mips = 1});

			std::swap(copy_barriers[0].from_states, copy_barriers[0].to_states);
			std::swap(copy_barriers[1].from_states, copy_barriers[1].to_states);
			backend.cmd_barrier(command, {.barriers = copy_barriers, .barrier_count = 2});
		}

		const barrier_t end_barriers[4] = {
			{.from_states = resource_state_render_target, .to_states = resource_state_non_ps_resource, .texture = _history_light, .flags = baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_non_ps_resource, .texture = _diffuse, .flags = baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_non_ps_resource, .texture = _specular, .flags = baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_non_ps_resource, .texture = _motion, .flags = baf_is_texture},
		};
		backend.cmd_barrier(command, {.barriers = end_barriers, .barrier_count = 4});

		END_DEBUG_EVENT((&backend), command);
		backend.close_command_buffer(command);
		backend.submit_commands(backend.get_queue_gfx(), &command, 1);

		_history_valid = true;
		++_frame;
	}

	i64 stock_world_renderer_gi_context_t::collect_timings(u8 frame_index) const
	{
		if (!_initialized)
			return 0;

		gfx_backend_t&	backend			 = gfx_backend_t::get();
		perf_metrics_t& metrics			 = perf_metrics_t::get();
		i64				graphics_time_us = 0;

		perf_metric_t gi_metric{.name = "GI", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
		const bool	  gi_collected = backend.get_timing(_commands[frame_index], gi_metric);

		if (gi_collected)
		{
			metrics.add_metric_render(SFG_PERF_METRIC_GPU_GI, gi_metric);

			if (gi_metric.queue == gpu_timing_queue_e::graphics)
				graphics_time_us += gi_metric.value;
		}

		perf_metric_t history_metric{.name = "GI history", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
		const bool	  history_collected = backend.get_timing(_history_commands[frame_index], history_metric);

		if (history_collected)
		{
			metrics.add_metric_render(SFG_PERF_METRIC_GPU_GI_HISTORY, history_metric);

			if (history_metric.queue == gpu_timing_queue_e::graphics)
				graphics_time_us += history_metric.value;
		}

		return graphics_time_us;
	}

	gfx_handle_t stock_world_renderer_gi_context_t::create_texture(format_e format, const char* name)
	{
		texture_desc_t desc{
			.texture_format = format,
			.initial_states = resource_state_non_ps_resource,
			.size			= _size,
			.flags			= tf_is_2d | tf_sampled | tf_gpu_write,
			.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::gpu_write}},
			.view_count		= 2,
		};
		desc.set_name(name);

		const gfx_handle_t texture = gfx_backend_t::get().create_texture(desc);

		if (texture.is_null())
			SFG_ERR("Failed to create GI texture {0}", name);

		return texture;
	}

	gfx_handle_t stock_world_renderer_gi_context_t::prepare_environment(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gfx_handle_t command)
	{
		ZoneScoped;

		if (_settings.environment_map_intensity == 0.0f)
			return {};

		if (snapshot.environment.gi_environment_probe_id == NULL_ENTITY_ID)
			return {};

		const stock_world_renderer_reflection_context_t&	reflection_context = core.get_reflection_context();
		const stock_world_renderer_reflection_allocation_t* source			   = reflection_context.find_allocation(snapshot.environment.gi_environment_probe_id);

		if (source == nullptr || source->ready == 0)
			return {};

		if (_environment_source == source->radiance_texture && _environment_capture_revision == source->capture_revision)
			return _environment;

		const mat4x4_t rotation = mat4x4_t::rotation(source->capture_rotation.conjugate());

		const gi_environment_params_t params = {
			.row0				 = {rotation.m[0], rotation.m[4], rotation.m[8], 0.0f},
			.row1				 = {rotation.m[1], rotation.m[5], rotation.m[9], 0.0f},
			.row2				 = {-rotation.m[2], -rotation.m[6], -rotation.m[10], 0.0f},
			.source_texture		 = source->radiance_texture_index,
			.destination_texture = _environment_uav_index,
			.mip_level			 = std::max(0.0f, std::log2(static_cast<f32>(source->resolution) / static_cast<f32>(GI_ENVIRONMENT_SIZE))),
		};

		_env_cbvs[frame_index].buffer_data(0, &params, sizeof(params));

		gfx_backend_t& backend	   = gfx_backend_t::get();
		barrier_t	   barriers[2] = {
			{.from_states = resource_state_common, .to_states = resource_state_non_ps_resource, .texture = source->radiance_texture, .flags = baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = _environment, .flags = baf_is_texture},
		};

		backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = 2});
		backend.cmd_bind_pipeline_compute(command, {.pipeline = shaders[stock_world_renderer_shader_e::brixelizer_environment]});

		const gpu_index_t env_cbv_index = _env_cbvs[frame_index].get_index();
		backend.cmd_bind_constants_compute(command, {.data = &env_cbv_index, .offset = static_cast<u8>(stock_world_renderer_gpu_constant_e::pass0), .count = 1, .param_index = 0});
		backend.cmd_dispatch(command, {.group_size_x = GI_ENVIRONMENT_SIZE / 8u, .group_size_y = GI_ENVIRONMENT_SIZE / 8u, .group_size_z = 6u});

		std::swap(barriers[0].from_states, barriers[0].to_states);
		std::swap(barriers[1].from_states, barriers[1].to_states);
		backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = 2});

		_environment_source			  = source->radiance_texture;
		_environment_capture_revision = source->capture_revision;
		return _environment;
	}

	bool stock_world_renderer_gi_context_t::update_instances(const stock_world_renderer_snapshot_t& snapshot, span_t<const mat4x3_t> entity_models)
	{
		ZoneScoped;

		if (!_gi.begin_frame(_frame))
			return false;

		const render_resources_t&			   resources	 = render_resources_t::get();
		const render_resources_mesh_context_t& mesh_context	 = resources.get_mesh_context();
		const gfx_handle_t					   vertex_buffer = mesh_context.get_static_vertices_buffer();
		const gfx_handle_t					   index_buffer	 = mesh_context.get_indices_buffer();

		frame_vector_t<u32>			   ordinals	  = {};
		frame_vector_t<gi_candidate_t> candidates = {};
		ordinals.resize(snapshot.entities.size(), 0);
		candidates.reserve(snapshot.mesh_draws.size());

		bool sorted	  = true;
		u64	 last_key = 0;

		for (u32 i = 0; i < snapshot.mesh_draws.size(); ++i)
		{
			const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[i];
			const u32								ord	 = ordinals[draw.entity_index]++;

			if ((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::gbuffer)) == 0)
				continue;

			if ((draw.flags & static_cast<u8>(stock_world_renderer_renderable_flags_e::view_model)) != 0)
				continue;

			if (draw.skinning_index != UINT32_MAX || draw.index_count == 0 || draw.mesh_handle.is_null())
				continue;

			const render_mesh_allocation_t& alloc = resources.get_mesh(draw.mesh_handle);

			if (!alloc.is_valid())
				continue;

			const u64 key = (static_cast<u64>(snapshot.entities[draw.entity_index].entity_id) << 32) | ord;

			if (!candidates.empty() && key < last_key)
				sorted = false;

			last_key = key;

			candidates.push_back({
				.key		  = key,
				.draw_index	  = i,
				.start_vertex = alloc.vertex_offset + draw.start_vertex,
				.start_index  = alloc.index_offset + draw.start_index,
				.index_count  = draw.index_count,
				.dynamic	  = static_cast<u8>((draw.flags & static_cast<u8>(stock_world_renderer_renderable_flags_e::dynamic_gi)) != 0 ? 1 : 0),
			});
		}

		if (!sorted && candidates.size() > 1)
			std::sort(candidates.begin(), candidates.end(), [](const gi_candidate_t& a, const gi_candidate_t& b) -> bool { return a.key < b.key; });

		_next_instances.resize(0);

		size_t old_i = 0;
		size_t new_i = 0;

		while (old_i < _instances.size() && new_i < candidates.size())
		{
			instance_t&			  old_inst = _instances[old_i];
			const gi_candidate_t& cand	   = candidates[new_i];

			if (old_inst.key < cand.key)
			{
				if (old_inst.backend_instance.is_valid())
				{
					if (!_gi.destroy_instance(old_inst.backend_instance))
						return false;
				}

				++old_i;
				continue;
			}

			const stock_world_renderer_mesh_draw_t& draw	  = snapshot.mesh_draws[cand.draw_index];
			const mat4x4_t							transform = entity_models.data[draw.entity_index].to_matrix4x4();
			const bool								dynamic	  = cand.dynamic != 0;

			if (old_inst.key == cand.key)
			{
				const bool unchanged = old_inst.start_vertex == cand.start_vertex && old_inst.start_index == cand.start_index && old_inst.index_count == cand.index_count && old_inst.transform == transform;

				if (!dynamic && old_inst.backend_instance.is_valid() && unchanged)
				{
					_next_instances.push_back(old_inst);
					++old_i;
					++new_i;
					continue;
				}

				if (old_inst.backend_instance.is_valid())
				{
					if (!_gi.destroy_instance(old_inst.backend_instance))
						return false;
				}

				++old_i;
			}

			instance_t created_inst = {
				.transform	  = transform,
				.key		  = cand.key,
				.start_vertex = cand.start_vertex,
				.start_index  = cand.start_index,
				.index_count  = cand.index_count,
			};

			const brixelizer_gi_instance_desc_t desc = {
				.transform	   = transform,
				.bounds		   = draw.aabb,
				.vertex_buffer = vertex_buffer,
				.index_buffer  = index_buffer,
				.start_vertex  = cand.start_vertex,
				.start_index   = cand.start_index,
				.index_count   = cand.index_count,
				.vertex_stride = static_cast<u32>(sizeof(stock_world_renderer_gpu_vertex_t)),
				.index_stride  = static_cast<u32>(sizeof(primitive_index_t)),
				.dynamic	   = dynamic,
			};

			if (!_gi.create_instance(desc, created_inst.backend_instance))
				return false;

			_next_instances.push_back(created_inst);
			++new_i;
		}

		while (old_i < _instances.size())
		{
			instance_t& old_inst = _instances[old_i++];

			if (old_inst.backend_instance.is_valid())
			{
				if (!_gi.destroy_instance(old_inst.backend_instance))
					return false;
			}
		}

		while (new_i < candidates.size())
		{
			const gi_candidate_t&					cand	  = candidates[new_i++];
			const stock_world_renderer_mesh_draw_t& draw	  = snapshot.mesh_draws[cand.draw_index];
			const mat4x4_t							transform = entity_models.data[draw.entity_index].to_matrix4x4();
			const bool								dynamic	  = cand.dynamic != 0;

			instance_t created_inst = {
				.transform	  = transform,
				.key		  = cand.key,
				.start_vertex = cand.start_vertex,
				.start_index  = cand.start_index,
				.index_count  = cand.index_count,
			};

			const brixelizer_gi_instance_desc_t desc = {
				.transform	   = transform,
				.bounds		   = draw.aabb,
				.vertex_buffer = vertex_buffer,
				.index_buffer  = index_buffer,
				.start_vertex  = cand.start_vertex,
				.start_index   = cand.start_index,
				.index_count   = cand.index_count,
				.vertex_stride = static_cast<u32>(sizeof(stock_world_renderer_gpu_vertex_t)),
				.index_stride  = static_cast<u32>(sizeof(primitive_index_t)),
				.dynamic	   = dynamic,
			};

			if (!_gi.create_instance(desc, created_inst.backend_instance))
				return false;

			_next_instances.push_back(created_inst);
		}

		_instances.swap(_next_instances);
		return true;
	}
}
