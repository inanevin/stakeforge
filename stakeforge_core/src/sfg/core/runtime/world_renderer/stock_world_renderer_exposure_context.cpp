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

#include "stock_world_renderer_exposure_context.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/runtime/render/render_globals.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/memory/memory.hpp"

namespace sfg
{
	struct exposure_data_t
	{
		post_process_auto_exposure_t settings	   = {};
		u32							 reset_history = 0;
	};
	static_assert(sizeof(exposure_data_t) == 32);

	void stock_world_renderer_exposure_context_t::init()
	{
		const render_resources_t& resources		   = render_resources_t::get();
		const shader_internals_t* histogram_shader = resource_manager_t::get().find_internals<shader_internals_t>("shaders/exposure/exposure_histogram.hlsl"_hs);
		const shader_internals_t* reduce_shader	   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/exposure/exposure_reduce.hlsl"_hs);
		_histogram_shader						   = resources.get_shader_hw(histogram_shader->psos[0]);
		_reduce_shader							   = resources.get_shader_hw(reduce_shader->psos[0]);
	}

	void stock_world_renderer_exposure_context_t::create_resources()
	{
		SFG_ASSERT(!_resources_created);
		gfx_backend& backend = gfx_backend::get();

		texture_desc_t desc{
			.texture_format = format_e::r32_uint,
			.initial_states = resource_state_non_ps_resource,
			.size			= {256, 1},
			.flags			= texture_flags::tf_sampled | texture_flags::tf_gpu_write | texture_flags::tf_is_2d,
			.views			= {{.type = view_type::sampled}, {.type = view_type::gpu_write}},
			.view_count		= 2,
		};

		desc.set_name("world_exposure_histogram");
		_histogram = backend.create_texture(desc);

		if (_histogram.is_null())
		{
			SFG_ERR("failed to create exposure histogram");
			throw std::runtime_error("failed to create exposure histogram");
		}

		_histogram_index	 = backend.get_texture_gpu_index(_histogram, 0);
		_histogram_uav_index = backend.get_texture_gpu_index(_histogram, 1);
		desc.texture_format	 = format_e::r32_sfloat;
		desc.initial_states	 = resource_state_ps_resource;
		desc.size			 = {1, 1};
		desc.set_name("world_exposure_history");
		_exposure = backend.create_texture(desc);

		if (_exposure.is_null())
		{
			backend.destroy_texture(_histogram);
			_histogram = {};
			SFG_ERR("failed to create exposure history");
			throw std::runtime_error("failed to create exposure history");
		}

		_exposure_index		= backend.get_texture_gpu_index(_exposure, 0);
		_exposure_uav_index = backend.get_texture_gpu_index(_exposure, 1);

		resource_desc_t buffer_desc{.size = sizeof(exposure_data_t), .flags = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible};
		buffer_desc.set_name("world_exposure_data");

		for (frame_data_t& frame : _pfd)
		{
			frame.buffer = backend.create_resource(buffer_desc);
			backend.map_resource(frame.buffer, frame.mapped);
			frame.index = backend.get_resource_gpu_index(frame.buffer);
		}

		_resources_created = true;
	}

	void stock_world_renderer_exposure_context_t::uninit()
	{
		if (_resources_created)
			destroy_resources();
		_histogram_shader = {};
		_reduce_shader	  = {};
	}

	void stock_world_renderer_exposure_context_t::destroy_resources()
	{
		SFG_ASSERT(_resources_created);
		gfx_backend& backend = gfx_backend::get();
		for (frame_data_t& frame : _pfd)
		{
			backend.destroy_resource(frame.buffer);
			frame = {};
		}
		backend.destroy_texture(_histogram);
		backend.destroy_texture(_exposure);
		_histogram		   = {};
		_exposure		   = {};
		_history_valid	   = false;
		_camera_id		   = NULL_ENTITY_ID;
		_resources_created = false;
	}

	void stock_world_renderer_exposure_context_t::render(gfx_handle_t cmd, const stock_world_renderer_post_process_t& settings, gfx_handle_t lighting_texture, gpu_index_t lighting_index, vec2u16_t size, gpu_index_t global_index, u8 frame_index)
	{
		if (settings.exposure_mode == exposure_mode_e::fixed)
		{
			_history_valid = false;
			return;
		}

		exposure_data_t data{.settings = settings.auto_exposure, .reset_history = !_history_valid || _camera_id != settings.camera_id};
		data.settings.min_ev		  = std::clamp(data.settings.min_ev, -16.0f, 16.0f);
		data.settings.max_ev		  = std::clamp(data.settings.max_ev, data.settings.min_ev, 16.0f);
		data.settings.low_percentile  = std::clamp(data.settings.low_percentile, 0.0f, 0.99f);
		data.settings.high_percentile = std::clamp(data.settings.high_percentile, data.settings.low_percentile + 0.001f, 1.0f);
		data.settings.middle_gray	  = std::max(data.settings.middle_gray, 0.001f);
		data.settings.brighten_speed  = std::max(data.settings.brighten_speed, 0.01f);
		data.settings.darken_speed	  = std::max(data.settings.darken_speed, 0.01f);

		SFG_MEMCPY(_pfd[frame_index].mapped, &data, sizeof(data));
		_camera_id	   = settings.camera_id;
		_history_valid = true;

		gfx_backend& backend = gfx_backend::get();
		backend.cmd_bind_layout_compute(cmd, {.layout = render_globals_t::get_global_compute_bind_layout()});
		backend.cmd_bind_constants_compute(cmd, {.data = &global_index, .offset = constant_global0, .count = 1, .param_index = 0});

		const barrier_t begin[] = {
			{.from_states = resource_state_ps_resource, .to_states = resource_state_non_ps_resource, .texture = lighting_texture, .flags = barrier_flags::baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = _histogram, .flags = barrier_flags::baf_is_texture},
			{.from_states = resource_state_ps_resource, .to_states = resource_state_uav, .texture = _exposure, .flags = barrier_flags::baf_is_texture},
		};

		backend.cmd_barrier(cmd, {.barriers = begin, .barrier_count = 3});

		struct histogram_constants_t
		{
			gpu_index_t input  = NULL_GPU_INDEX;
			gpu_index_t output = NULL_GPU_INDEX;
			u32			clear  = 0;
		};

		const histogram_constants_t clear_constants{.input = lighting_index, .output = _histogram_uav_index, .clear = 1};
		backend.cmd_bind_constants_compute(cmd, {.data = &clear_constants, .offset = constant_rp0, .count = 3, .param_index = 0});
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = _histogram_shader});
		backend.cmd_dispatch(cmd, {.group_size_x = 1, .group_size_y = 1, .group_size_z = 1});

		const barrier_t cleared{.texture = _histogram, .flags = barrier_flags::baf_is_texture | barrier_flags::baf_is_uav};
		backend.cmd_barrier(cmd, {.barriers = &cleared, .barrier_count = 1});

		const histogram_constants_t build_constants{.input = lighting_index, .output = _histogram_uav_index, .clear = 0};
		backend.cmd_bind_constants_compute(cmd, {.data = &build_constants, .offset = constant_rp0, .count = 3, .param_index = 0});
		backend.cmd_dispatch(cmd, {.group_size_x = (static_cast<u32>(size.x) + 31) / 32, .group_size_y = (static_cast<u32>(size.y) + 31) / 32, .group_size_z = 1});

		const barrier_t histogram_read{.from_states = resource_state_uav, .to_states = resource_state_non_ps_resource, .texture = _histogram, .flags = barrier_flags::baf_is_texture};
		backend.cmd_barrier(cmd, {.barriers = &histogram_read, .barrier_count = 1});

		const gpu_index_t reduce_constants[] = {_pfd[frame_index].index, _histogram_index, _exposure_uav_index};
		backend.cmd_bind_constants_compute(cmd, {.data = reduce_constants, .offset = constant_rp0, .count = 3, .param_index = 0});
		backend.cmd_bind_pipeline_compute(cmd, {.pipeline = _reduce_shader});
		backend.cmd_dispatch(cmd, {.group_size_x = 1, .group_size_y = 1, .group_size_z = 1});

		const barrier_t end[] = {
			{.from_states = resource_state_uav, .to_states = resource_state_ps_resource, .texture = _exposure, .flags = barrier_flags::baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_ps_resource, .texture = lighting_texture, .flags = barrier_flags::baf_is_texture},
		};
		backend.cmd_barrier(cmd, {.barriers = end, .barrier_count = 2});
	}
}
