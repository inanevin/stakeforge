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
#include "core/runtime/world/post_process_settings.hpp"

namespace sfg
{
	struct stock_world_renderer_post_process_t;

	struct stock_world_renderer_tonemap_data_t
	{
		u32			lpm_control[24][4] = {};
		gpu_index_t exposure_index	   = NULL_GPU_INDEX;
		gpu_index_t lut_index		   = NULL_GPU_INDEX;
		gpu_index_t aces_index		   = NULL_GPU_INDEX;
		u32			lpm_shoulder	   = 0;
		f32			lut_strength	   = 0.0f;
		f32			padding[3]		   = {};
	};
	static_assert(sizeof(stock_world_renderer_tonemap_data_t) == 416);

	class SFG_API stock_world_renderer_tonemap_context_t final
	{
	public:
		stock_world_renderer_tonemap_context_t()															   = default;
		~stock_world_renderer_tonemap_context_t()															   = default;
		stock_world_renderer_tonemap_context_t(const stock_world_renderer_tonemap_context_t& other)			   = delete;
		stock_world_renderer_tonemap_context_t& operator=(const stock_world_renderer_tonemap_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init();
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------
		void update(const stock_world_renderer_post_process_t& settings, gpu_index_t exposure_index, u8 frame_index);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------
		gpu_index_t get_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].index;
		}

	private:
		struct frame_data_t
		{
			u8*			 mapped = nullptr;
			gfx_handle_t buffer = {};
			gpu_index_t	 index	= NULL_GPU_INDEX;
		};
		stock_world_renderer_tonemap_data_t _data					= {};
		frame_data_t						_pfd[BACK_BUFFER_COUNT] = {};
		post_process_lpm_t					_lpm					= {};
		bool								_lpm_valid				= false;
	};
}
