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

#include "stock_world_renderer_bloom_context.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"

namespace sfg
{
	void stock_world_renderer_bloom_context_t::init(bool record_timings)
	{
		_record_timings							   = record_timings;
		const render_resources_t& render_resources = render_resources_t::get();
		const shader_internals_t* sh			   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/bloom/bloom_downsample.hlsl"_hs);
		_shaders.bloom_downsample				   = render_resources.get_shader_hw(sh->psos[0]);
		sh										   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/bloom/bloom_upsample.hlsl"_hs);
		_shaders.bloom_upsample					   = render_resources.get_shader_hw(sh->psos[0]);
	}

	void stock_world_renderer_bloom_context_t::uninit()
	{
		if (_resources_created)
			destroy_resources();

		_shaders = {};
	}

	void stock_world_renderer_bloom_context_t::create_resources(vec2u16_t size)
	{
		SFG_ASSERT(!_resources_created);

		gfx_backend&	backend						= gfx_backend::get();
		resource_desc_t bloom_render_pass_data_desc = {};
		bloom_render_pass_data_desc.size			= static_cast<u32>(sizeof(stock_world_renderer_render_pass_data_bloom_gpu_t));
		bloom_render_pass_data_desc.flags			= resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible;
		bloom_render_pass_data_desc.set_name("world_bloom_render_pass_data");

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_pfd[i].cmd_bloom			   = backend.create_command_buffer({.type = command_type::compute, .debug_name = "world_bloom", .record_timings = _record_timings});
			_pfd[i].bloom_semaphore		   = backend.create_semaphore();
			_pfd[i].bloom_render_pass_data = backend.create_resource(bloom_render_pass_data_desc);
			backend.map_resource(_pfd[i].bloom_render_pass_data, _pfd[i].mapped_bloom_render_pass_data);
			_pfd[i].bloom_render_pass_data_index = backend.get_resource_gpu_index(_pfd[i].bloom_render_pass_data);
		}

		create_texture(size);
		_resources_created = true;
	}

	void stock_world_renderer_bloom_context_t::destroy_resources()
	{
		SFG_ASSERT(_resources_created);
		destroy_texture();

		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			backend.destroy_resource(_pfd[i].bloom_render_pass_data);
			backend.destroy_command_buffer(_pfd[i].cmd_bloom);
			backend.destroy_semaphore(_pfd[i].bloom_semaphore);
			_pfd[i] = {};
		}

		_resources_created = false;
	}

	void stock_world_renderer_bloom_context_t::resize(vec2u16_t size)
	{
		if (!_resources_created)
			return;

		destroy_texture();
		create_texture(size);
	}

	void stock_world_renderer_bloom_context_t::create_texture(vec2u16_t size)
	{
		texture_desc_t bloom_downsample_desc = {};
		bloom_downsample_desc.texture_format = format_e::r16g16b16a16_sfloat;
		bloom_downsample_desc.initial_states = resource_state_non_ps_resource;
		bloom_downsample_desc.size			 = {
			static_cast<u16>(std::max<u32>(1, size.x / 2)),
			static_cast<u16>(std::max<u32>(1, size.y / 2)),
		};
		bloom_downsample_desc.flags		 = texture_flags::tf_sampled | texture_flags::tf_gpu_write | texture_flags::tf_is_2d;
		bloom_downsample_desc.view_count = STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT * 2;
		bloom_downsample_desc.mip_levels = STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT;

		for (u8 level = 0; level < STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT; ++level)
		{
			bloom_downsample_desc.views[level] = {
				.type			= view_type::sampled,
				.base_mip_level = level,
				.mip_count		= 1,
			};

			bloom_downsample_desc.views[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT + level] = {
				.type			= view_type::gpu_write,
				.base_mip_level = level,
				.mip_count		= 1,
			};
		}

		bloom_downsample_desc.set_name("world_bloom_downsample");

		texture_desc_t bloom_upsample_desc = bloom_downsample_desc;
		bloom_upsample_desc.set_name("world_bloom_upsample");

		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_pfd[i].bloom_downsample = backend.create_texture(bloom_downsample_desc);
			_pfd[i].bloom_upsample	 = backend.create_texture(bloom_upsample_desc);
			for (u8 level = 0; level < STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT; ++level)
			{
				_pfd[i].bloom_downsample_index[level]	  = backend.get_texture_gpu_index(_pfd[i].bloom_downsample, level);
				_pfd[i].bloom_downsample_uav_index[level] = backend.get_texture_gpu_index(_pfd[i].bloom_downsample, STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT + level);
				_pfd[i].bloom_upsample_index[level]		  = backend.get_texture_gpu_index(_pfd[i].bloom_upsample, level);
				_pfd[i].bloom_upsample_uav_index[level]	  = backend.get_texture_gpu_index(_pfd[i].bloom_upsample, STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT + level);
			}
		}
	}

	void stock_world_renderer_bloom_context_t::destroy_texture()
	{
		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			backend.destroy_texture(_pfd[i].bloom_downsample);
			_pfd[i].bloom_downsample = {};
			backend.destroy_texture(_pfd[i].bloom_upsample);
			_pfd[i].bloom_upsample = {};
		}
	}

}
