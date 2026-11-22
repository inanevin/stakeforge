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

#include "stock_world_renderer_smaa_context.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/runtime/resources/texture.hpp"
#include "core/io/log.hpp"

namespace sfg
{
	void stock_world_renderer_smaa_context_t::init()
	{
		const render_resources_t& render_resources = render_resources_t::get();
		const shader_internals_t* sh			   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/smaa.hlsl"_hs);
		for (u8 pass = 0; pass < 3; ++pass)
			_shaders.smaa[pass] = render_resources.get_shader_hw(sh->psos[pass]);

		const texture_internals_t* smaa_area   = resource_manager_t::get().find_internals<texture_internals_t>("textures/smaa/area.png"_hs);
		const texture_internals_t* smaa_search = resource_manager_t::get().find_internals<texture_internals_t>("textures/smaa/search.png"_hs);
		_smaa_area_index					   = render_resources.get_texture_gpu_index(smaa_area->texture, 0);
		_smaa_search_index					   = render_resources.get_texture_gpu_index(smaa_search->texture, 0);
	}

	void stock_world_renderer_smaa_context_t::uninit()
	{
		if (_resources_created)
			destroy_resources();

		_shaders		   = {};
		_smaa_area_index   = NULL_GPU_INDEX;
		_smaa_search_index = NULL_GPU_INDEX;
	}

	void stock_world_renderer_smaa_context_t::create_resources(vec2u16_t size)
	{
		SFG_ASSERT(!_resources_created);

		create_texture(size);
		_resources_created = true;
	}

	void stock_world_renderer_smaa_context_t::destroy_resources()
	{
		SFG_ASSERT(_resources_created);
		destroy_texture();

		_resources_created = false;
	}

	void stock_world_renderer_smaa_context_t::resize(vec2u16_t size)
	{
		if (!_resources_created)
			return;

		destroy_texture();
		create_texture(size);
	}

	void stock_world_renderer_smaa_context_t::create_texture(vec2u16_t size)
	{
		create_smaa_input_texture(size);
		create_smaa_textures(size);
	}

	void stock_world_renderer_smaa_context_t::destroy_texture()
	{
		gfx_backend& backend = gfx_backend::get();
		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			for (u8 pass = 0; pass < 2; ++pass)
			{
				backend.destroy_texture(_pfd[i].smaa_textures[pass]);
				_pfd[i].smaa_textures[pass]		   = {};
				_pfd[i].smaa_texture_indices[pass] = NULL_GPU_INDEX;
			}
			backend.destroy_texture(_pfd[i].smaa_input_texture);
			_pfd[i].smaa_input_texture		 = {};
			_pfd[i].smaa_input_texture_index = NULL_GPU_INDEX;
		}
	}

	void stock_world_renderer_smaa_context_t::create_smaa_textures(vec2u16_t size)
	{
		gfx_backend&   backend	  = gfx_backend::get();
		const format_e formats[2] = {format_e::r8g8_unorm, format_e::r8g8b8a8_unorm};
		const char*	   names[2]	  = {"world_smaa_edges", "world_smaa_weights"};
		for (u8 pass = 0; pass < 2; ++pass)
		{
			texture_desc_t desc{
				.texture_format = formats[pass],
				.initial_states = resource_state_ps_resource,
				.size			= size,
				.flags			= texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d,
				.views			= {{.type = view_type::sampled}, {.type = view_type::render_target}},
				.view_count		= 2,
				.clear_values	= {0.0f, 0.0f, 0.0f, 0.0f},
			};
			desc.set_name(names[pass]);
			for (u8 frame = 0; frame < BACK_BUFFER_COUNT; ++frame)
			{
				SFG_ASSERT(_pfd[frame].smaa_textures[pass].is_null());
				const gfx_handle_t texture = backend.create_texture(desc);
				if (texture.is_null())
				{
					for (u8 previous_pass = 0; previous_pass <= pass; ++previous_pass)
					{
						const u8 frame_count = previous_pass == pass ? frame : BACK_BUFFER_COUNT;
						for (u8 previous_frame = 0; previous_frame < frame_count; ++previous_frame)
						{
							backend.destroy_texture(_pfd[previous_frame].smaa_textures[previous_pass]);
							_pfd[previous_frame].smaa_textures[previous_pass]		 = {};
							_pfd[previous_frame].smaa_texture_indices[previous_pass] = NULL_GPU_INDEX;
						}
					}
					SFG_ERR("failed to create SMAA texture: {0}", names[pass]);
					throw std::runtime_error("failed to create SMAA texture");
				}
				_pfd[frame].smaa_textures[pass]		   = texture;
				_pfd[frame].smaa_texture_indices[pass] = backend.get_texture_gpu_index(texture, 0);
			}
		}
	}

	void stock_world_renderer_smaa_context_t::create_smaa_input_texture(vec2u16_t size)
	{
		texture_desc_t desc{
			.texture_format = format_e::r8g8b8a8_srgb,
			.initial_states = resource_state_ps_resource,
			.size			= size,
			.flags			= texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d,
			.views			= {{.type = view_type::sampled}, {.type = view_type::render_target}},
			.view_count		= 2,
		};
		desc.set_name("world_smaa_input");

		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			SFG_ASSERT(_pfd[i].smaa_input_texture.is_null());
			_pfd[i].smaa_input_texture = backend.create_texture(desc);
			if (_pfd[i].smaa_input_texture.is_null())
			{
				for (u32 previous = 0; previous < i; ++previous)
				{
					backend.destroy_texture(_pfd[previous].smaa_input_texture);
					_pfd[previous].smaa_input_texture		= {};
					_pfd[previous].smaa_input_texture_index = NULL_GPU_INDEX;
				}

				SFG_ERR("failed to create SMAA input texture");
				throw std::runtime_error("failed to create SMAA input texture");
			}

			_pfd[i].smaa_input_texture_index = backend.get_texture_gpu_index(_pfd[i].smaa_input_texture, 0);
		}
	}
}
