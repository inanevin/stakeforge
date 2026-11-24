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

#include "stock_world_renderer_ssao_context.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"

namespace sfg
{
	void stock_world_renderer_ssao_context_t::init(bool record_timings)
	{
		_record_timings							   = record_timings;
		const render_resources_t& render_resources = render_resources_t::get();
		const shader_internals_t* sh			   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/lighting/ssao.hlsl"_hs);
		_shaders.ssao							   = render_resources.get_shader_hw(sh->psos[0]);
		sh										   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/lighting/ssao_blur.hlsl"_hs);
		_shaders.ssao_blur						   = render_resources.get_shader_hw(sh->psos[0]);
		sh										   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/lighting/ssao_deinterleave.hlsl"_hs);
		_shaders.ssao_deinterleave				   = render_resources.get_shader_hw(sh->psos[0]);
	}

	void stock_world_renderer_ssao_context_t::uninit()
	{
		if (_resources_created)
			destroy_resources();

		_shaders = {};
	}

	void stock_world_renderer_ssao_context_t::create_resources(vec2u16_t size)
	{
		SFG_ASSERT(!_resources_created);

		gfx_backend&	backend					   = gfx_backend::get();
		resource_desc_t ssao_render_pass_data_desc = {};
		ssao_render_pass_data_desc.size			   = static_cast<u32>(sizeof(stock_world_renderer_render_pass_data_ssao_gpu_t));
		ssao_render_pass_data_desc.flags		   = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible;
		ssao_render_pass_data_desc.set_name("world_ssao_render_pass_data");

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_pfd[i].cmd_ssao			  = backend.create_command_buffer({.type = command_type::compute, .debug_name = "world_ssao", .record_timings = _record_timings});
			_pfd[i].ssao_semaphore		  = backend.create_semaphore();
			_pfd[i].ssao_render_pass_data = backend.create_resource(ssao_render_pass_data_desc);
			backend.map_resource(_pfd[i].ssao_render_pass_data, _pfd[i].mapped_ssao_render_pass_data);
			_pfd[i].ssao_render_pass_data_index = backend.get_resource_gpu_index(_pfd[i].ssao_render_pass_data);
		}

		create_texture(size);
		_resources_created = true;
	}

	void stock_world_renderer_ssao_context_t::destroy_resources()
	{
		SFG_ASSERT(_resources_created);
		destroy_texture();

		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			backend.destroy_resource(_pfd[i].ssao_render_pass_data);
			backend.destroy_command_buffer(_pfd[i].cmd_ssao);
			backend.destroy_semaphore(_pfd[i].ssao_semaphore);
			_pfd[i] = {};
		}

		_resources_created = false;
	}

	void stock_world_renderer_ssao_context_t::resize(vec2u16_t size)
	{
		if (!_resources_created)
			return;

		destroy_texture();
		create_texture(size);
	}

	void stock_world_renderer_ssao_context_t::create_texture(vec2u16_t size)
	{
		texture_desc_t ao_desc	= {};
		ao_desc.texture_format	= format_e::r8_unorm;
		ao_desc.initial_states	= resource_state_non_ps_resource;
		ao_desc.size			= size;
		ao_desc.flags			= texture_flags::tf_sampled | texture_flags::tf_gpu_write | texture_flags::tf_is_2d;
		ao_desc.view_count		= 2;
		ao_desc.views[0]		= {.type = view_type::sampled};
		ao_desc.views[1]		= {.type = view_type::gpu_write};
		ao_desc.clear_values[0] = 1.0f;
		ao_desc.set_name("world_ao");

		texture_desc_t ao_raw_desc = ao_desc;
		ao_raw_desc.texture_format = format_e::r16g16_sfloat;
		ao_raw_desc.set_name("world_ao_raw");

		texture_desc_t ao_blur_desc = ao_raw_desc;
		ao_blur_desc.set_name("world_ao_blur");

		texture_desc_t ssao_depth_desc = ao_desc;
		ssao_depth_desc.texture_format = format_e::r32_sfloat;
		ssao_depth_desc.size		   = {static_cast<u16>((size.x + 3) / 4), static_cast<u16>((size.y + 3) / 4)};
		ssao_depth_desc.array_length   = 16;
		ssao_depth_desc.views[0]	   = {.type = view_type::sampled, .level_count = 16};
		ssao_depth_desc.views[1]	   = {.type = view_type::gpu_write, .level_count = 16};
		ssao_depth_desc.set_name("world_ssao_depth");

		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			SFG_ASSERT(_pfd[i].ao_texture.is_null());
			SFG_ASSERT(_pfd[i].ao_raw_texture.is_null());
			SFG_ASSERT(_pfd[i].ao_blur_texture.is_null());
			SFG_ASSERT(_pfd[i].ssao_depth_texture.is_null());
			_pfd[i].ao_texture					 = backend.create_texture(ao_desc);
			_pfd[i].ao_raw_texture				 = backend.create_texture(ao_raw_desc);
			_pfd[i].ao_blur_texture				 = backend.create_texture(ao_blur_desc);
			_pfd[i].ssao_depth_texture			 = backend.create_texture(ssao_depth_desc);
			_pfd[i].ao_texture_index			 = backend.get_texture_gpu_index(_pfd[i].ao_texture, 0);
			_pfd[i].ao_texture_uav_index		 = backend.get_texture_gpu_index(_pfd[i].ao_texture, 1);
			_pfd[i].ao_raw_texture_index		 = backend.get_texture_gpu_index(_pfd[i].ao_raw_texture, 0);
			_pfd[i].ao_blur_texture_index		 = backend.get_texture_gpu_index(_pfd[i].ao_blur_texture, 0);
			_pfd[i].ssao_depth_texture_index	 = backend.get_texture_gpu_index(_pfd[i].ssao_depth_texture, 0);
			_pfd[i].ao_raw_texture_uav_index	 = backend.get_texture_gpu_index(_pfd[i].ao_raw_texture, 1);
			_pfd[i].ao_blur_texture_uav_index	 = backend.get_texture_gpu_index(_pfd[i].ao_blur_texture, 1);
			_pfd[i].ssao_depth_texture_uav_index = backend.get_texture_gpu_index(_pfd[i].ssao_depth_texture, 1);
		}
	}

	void stock_world_renderer_ssao_context_t::destroy_texture()
	{
		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			backend.destroy_texture(_pfd[i].ao_texture);
			_pfd[i].ao_texture = {};
			backend.destroy_texture(_pfd[i].ao_raw_texture);
			_pfd[i].ao_raw_texture = {};
			backend.destroy_texture(_pfd[i].ao_blur_texture);
			_pfd[i].ao_blur_texture = {};
			backend.destroy_texture(_pfd[i].ssao_depth_texture);
			_pfd[i].ssao_depth_texture = {};
		}
	}

}
