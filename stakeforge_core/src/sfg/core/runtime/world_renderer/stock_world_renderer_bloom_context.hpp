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
#define STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT 5

	struct stock_world_renderer_render_pass_data_bloom_gpu_t
	{
		f32 filter_radius = 0.01f;
		f32 pad[3]		  = {};
	};

	class SFG_API stock_world_renderer_bloom_context_t final
	{
	public:
		stock_world_renderer_bloom_context_t()															   = default;
		~stock_world_renderer_bloom_context_t()															   = default;
		stock_world_renderer_bloom_context_t(const stock_world_renderer_bloom_context_t& other)			   = delete;
		stock_world_renderer_bloom_context_t& operator=(const stock_world_renderer_bloom_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init(bool record_timings);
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

		inline gfx_handle_t get_command_buffer_bloom(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_bloom;
		}

		inline gfx_handle_t get_bloom_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].bloom_semaphore;
		}

		inline u64 next_bloom_semaphore_value(u8 frame_index) const
		{
			return ++_pfd[frame_index].bloom_semaphore_value;
		}

		inline gfx_handle_t get_bloom_downsample_texture(u8 frame_index) const
		{
			return _pfd[frame_index].bloom_downsample;
		}

		inline gfx_handle_t get_bloom_upsample_texture(u8 frame_index) const
		{
			return _pfd[frame_index].bloom_upsample;
		}

		inline gpu_index_t get_bloom_downsample_index(u8 frame_index, u8 level) const
		{
			return _pfd[frame_index].bloom_downsample_index[level];
		}

		inline gpu_index_t get_bloom_downsample_uav_index(u8 frame_index, u8 level) const
		{
			return _pfd[frame_index].bloom_downsample_uav_index[level];
		}

		inline gpu_index_t get_bloom_upsample_index(u8 frame_index, u8 level) const
		{
			return _pfd[frame_index].bloom_upsample_index[level];
		}

		inline gpu_index_t get_bloom_upsample_uav_index(u8 frame_index, u8 level) const
		{
			return _pfd[frame_index].bloom_upsample_uav_index[level];
		}

		inline gfx_handle_t get_bloom_downsample_shader() const
		{
			return _shaders.bloom_downsample;
		}

		inline gfx_handle_t get_bloom_upsample_shader() const
		{
			return _shaders.bloom_upsample;
		}

		inline u8* get_mapped_bloom_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_bloom_render_pass_data;
		}

		inline gpu_index_t get_bloom_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].bloom_render_pass_data_index;
		}

	private:
		void create_texture(vec2u16_t size);
		void destroy_texture();

		struct frame_data_t
		{
			u8*			 mapped_bloom_render_pass_data										= nullptr;
			gfx_handle_t cmd_bloom															= {};
			gfx_handle_t bloom_render_pass_data												= {};
			gfx_handle_t bloom_downsample													= {};
			gfx_handle_t bloom_upsample														= {};
			gfx_handle_t bloom_semaphore													= {};
			mutable u64	 bloom_semaphore_value												= 0;
			gpu_index_t	 bloom_downsample_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT]		= {};
			gpu_index_t	 bloom_downsample_uav_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT] = {};
			gpu_index_t	 bloom_upsample_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT]		= {};
			gpu_index_t	 bloom_upsample_uav_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT]	= {};
			gpu_index_t	 bloom_render_pass_data_index										= NULL_GPU_INDEX;
		};

		struct shaders_t
		{
			gfx_handle_t bloom_downsample = {};
			gfx_handle_t bloom_upsample	  = {};
		};

		frame_data_t _pfd[BACK_BUFFER_COUNT] = {};
		shaders_t	 _shaders				 = {};
		bool		 _resources_created		 = false;
		bool		 _record_timings		 = false;
	};
}
