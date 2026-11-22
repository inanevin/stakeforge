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

#pragma once

#include "core/common/sfg_exports.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2u16.hpp"

namespace sfg
{

	class SFG_API stock_world_renderer_smaa_context_t final
	{
	public:
		stock_world_renderer_smaa_context_t()															 = default;
		~stock_world_renderer_smaa_context_t()															 = default;
		stock_world_renderer_smaa_context_t(const stock_world_renderer_smaa_context_t& other)			 = delete;
		stock_world_renderer_smaa_context_t& operator=(const stock_world_renderer_smaa_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init();
		void uninit();
		void create_resources(vec2u16_t size);
		void destroy_resources();
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------
		bool is_created() const
		{
			return _resources_created;
		}

		inline gfx_handle_t get_smaa_texture(u8 frame_index, u8 pass) const
		{
			return _pfd[frame_index].smaa_textures[pass];
		}

		inline gpu_index_t get_smaa_texture_index(u8 frame_index, u8 pass) const
		{
			return _pfd[frame_index].smaa_texture_indices[pass];
		}

		inline gpu_index_t get_smaa_area_index() const
		{
			return _smaa_area_index;
		}

		inline gpu_index_t get_smaa_search_index() const
		{
			return _smaa_search_index;
		}

		inline gfx_handle_t get_smaa_shader(u8 pass) const
		{
			return _shaders.smaa[pass];
		}

		inline gfx_handle_t get_smaa_input_texture(u8 frame_index) const
		{
			return _pfd[frame_index].smaa_input_texture;
		}

		inline gpu_index_t get_smaa_input_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].smaa_input_texture_index;
		}

	private:
		void create_texture(vec2u16_t size);
		void destroy_texture();
		void create_smaa_input_texture(vec2u16_t size);
		void create_smaa_textures(vec2u16_t size);

		struct frame_data_t
		{
			gfx_handle_t smaa_textures[2]		  = {};
			gfx_handle_t smaa_input_texture		  = {};
			gpu_index_t	 smaa_texture_indices[2]  = {NULL_GPU_INDEX, NULL_GPU_INDEX};
			gpu_index_t	 smaa_input_texture_index = NULL_GPU_INDEX;
		};

		struct shaders_t
		{
			gfx_handle_t smaa[3] = {};
		};

		frame_data_t _pfd[BACK_BUFFER_COUNT] = {};
		shaders_t	 _shaders				 = {};
		gpu_index_t	 _smaa_area_index		 = NULL_GPU_INDEX;
		gpu_index_t	 _smaa_search_index		 = NULL_GPU_INDEX;
		bool		 _resources_created		 = false;
	};
}
