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

#include "stock_world_renderer_v2_ssao_context.hpp"
#include "stock_world_renderer_v2_gpu_data.hpp"
#include "stock_world_renderer_v2_snapshot.hpp"

#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/io/assert.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

namespace sfg
{
	void stock_world_renderer_v2_ssao_context_t::init(bool record_timings)
	{
		_record_timings	   = record_timings;
		_resources_created = false;
	}

	void stock_world_renderer_v2_ssao_context_t::uninit()
	{
		if (_resources_created)
			destroy_resources();

		_record_timings = false;
	}

	void stock_world_renderer_v2_ssao_context_t::create_resources(vec2u16_t size)
	{
		SFG_ASSERT(!_resources_created);

		gfx_backend&	backend	 = gfx_backend::get();
		resource_desc_t cbv_desc = {};
		cbv_desc.size			 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_ssao_t));
		cbv_desc.flags			 = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible;
		cbv_desc.set_name("world_v2_ssao_cbv");

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			frame.cmd_ssao	= backend.create_command_buffer({
				.type			= command_type::compute,
				.debug_name		= "world_v2_ssao",
				.record_timings = _record_timings,
			});
			frame.semaphore = backend.create_semaphore();
			frame.cbv.create(cbv_desc);
		}

		create_textures(size);
		_resources_created = true;
	}

	void stock_world_renderer_v2_ssao_context_t::destroy_resources()
	{
		SFG_ASSERT(_resources_created);

		destroy_textures();

		gfx_backend& backend = gfx_backend::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];
			frame.cbv.destroy();
			backend.destroy_command_buffer(frame.cmd_ssao);
			backend.destroy_semaphore(frame.semaphore);
			frame = {};
		}

		_resources_created = false;
	}

	void stock_world_renderer_v2_ssao_context_t::resize(vec2u16_t size)
	{
		if (!_resources_created)
			return;

		destroy_textures();
		create_textures(size);
	}

	void stock_world_renderer_v2_ssao_context_t::update_cbv(u8 frame_index, const stock_world_renderer_v2_ssao_t& ssao, const world_renderer_view_t& main_view, vec2u16_t size)
	{
		SFG_ASSERT(_resources_created);

		const f32 inverse_focal_x = 1.0f / main_view.proj[0];
		const f32 inverse_focal_y = 1.0f / main_view.proj[5];
		const f32 radius		  = ssao.radius_world;

		const stock_world_renderer_v2_gpu_ssao_t gpu_ssao = {
			.view_matrix				 = main_view.view,
			.uv_to_view					 = {2.0f * inverse_focal_x, -2.0f * inverse_focal_y, -inverse_focal_x, inverse_focal_y},
			.full_size					 = {size.x, size.y},
			.quarter_size				 = {(static_cast<u32>(size.x) + 3u) / 4u, (static_cast<u32>(size.y) + 3u) / 4u},
			.inv_full					 = {1.0f / static_cast<f32>(size.x), 1.0f / static_cast<f32>(size.y)},
			.depth_unpack				 = {main_view.proj[14], main_view.proj[10]},
			.radius_to_screen			 = radius * 0.5f * main_view.proj[5] * static_cast<f32>(size.y),
			.negative_inv_radius_squared = -1.0f / (radius * radius),
			.bias						 = ssao.bias,
			.intensity					 = ssao.intensity,
			.power						 = ssao.power,
			.blur_sharpness				 = ssao.blur_sharpness,
			.small_scale				 = ssao.small_scale,
			.large_scale				 = ssao.large_scale,
			.num_dirs					 = ssao.direction_count,
			.num_steps					 = ssao.step_count,
			.random_rot_strength		 = ssao.random_rotation_strength,
		};

		_pfd[frame_index].cbv.buffer_data(0, &gpu_ssao, sizeof(gpu_ssao));
	}

	void stock_world_renderer_v2_ssao_context_t::create_textures(vec2u16_t size)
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
		ao_desc.set_name("world_v2_ao");

		texture_desc_t ao_raw_desc = ao_desc;
		ao_raw_desc.texture_format = format_e::r16g16_sfloat;
		ao_raw_desc.set_name("world_v2_ao_raw");

		texture_desc_t ao_blur_desc = ao_raw_desc;
		ao_blur_desc.set_name("world_v2_ao_blur");

		texture_desc_t ssao_depth_desc = ao_desc;
		ssao_depth_desc.texture_format = format_e::r32_sfloat;
		ssao_depth_desc.size		   = {static_cast<u16>((size.x + 3u) / 4u), static_cast<u16>((size.y + 3u) / 4u)};
		ssao_depth_desc.array_length   = 16;
		ssao_depth_desc.views[0]	   = {.type = view_type::sampled, .level_count = 16};
		ssao_depth_desc.views[1]	   = {.type = view_type::gpu_write, .level_count = 16};
		ssao_depth_desc.set_name("world_v2_ssao_depth");

		gfx_backend& backend = gfx_backend::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			SFG_ASSERT(frame.ao_texture.is_null());
			SFG_ASSERT(frame.ao_raw_texture.is_null());
			SFG_ASSERT(frame.ao_blur_texture.is_null());
			SFG_ASSERT(frame.ssao_depth_texture.is_null());

			frame.ao_texture				   = backend.create_texture(ao_desc);
			frame.ao_raw_texture			   = backend.create_texture(ao_raw_desc);
			frame.ao_blur_texture			   = backend.create_texture(ao_blur_desc);
			frame.ssao_depth_texture		   = backend.create_texture(ssao_depth_desc);
			frame.ao_texture_index			   = backend.get_texture_gpu_index(frame.ao_texture, 0);
			frame.ao_texture_uav_index		   = backend.get_texture_gpu_index(frame.ao_texture, 1);
			frame.ao_raw_texture_index		   = backend.get_texture_gpu_index(frame.ao_raw_texture, 0);
			frame.ao_raw_texture_uav_index	   = backend.get_texture_gpu_index(frame.ao_raw_texture, 1);
			frame.ao_blur_texture_index		   = backend.get_texture_gpu_index(frame.ao_blur_texture, 0);
			frame.ao_blur_texture_uav_index	   = backend.get_texture_gpu_index(frame.ao_blur_texture, 1);
			frame.ssao_depth_texture_index	   = backend.get_texture_gpu_index(frame.ssao_depth_texture, 0);
			frame.ssao_depth_texture_uav_index = backend.get_texture_gpu_index(frame.ssao_depth_texture, 1);
		}
	}

	void stock_world_renderer_v2_ssao_context_t::destroy_textures()
	{
		gfx_backend& backend = gfx_backend::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			backend.destroy_texture(frame.ao_texture);
			backend.destroy_texture(frame.ao_raw_texture);
			backend.destroy_texture(frame.ao_blur_texture);
			backend.destroy_texture(frame.ssao_depth_texture);

			frame.ao_texture				   = {};
			frame.ao_raw_texture			   = {};
			frame.ao_blur_texture			   = {};
			frame.ssao_depth_texture		   = {};
			frame.ao_texture_index			   = NULL_GPU_INDEX;
			frame.ao_texture_uav_index		   = NULL_GPU_INDEX;
			frame.ao_raw_texture_index		   = NULL_GPU_INDEX;
			frame.ao_raw_texture_uav_index	   = NULL_GPU_INDEX;
			frame.ao_blur_texture_index		   = NULL_GPU_INDEX;
			frame.ao_blur_texture_uav_index	   = NULL_GPU_INDEX;
			frame.ssao_depth_texture_index	   = NULL_GPU_INDEX;
			frame.ssao_depth_texture_uav_index = NULL_GPU_INDEX;
		}
	}
}
