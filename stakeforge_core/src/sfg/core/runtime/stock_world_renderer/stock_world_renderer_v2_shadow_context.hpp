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
#include "core/common/size_definitions.hpp"
#include "core/gfx/buffer.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2u16.hpp"

namespace sfg
{
	static constexpr u32 STOCK_WORLD_RENDERER_V2_SHADOW_VIEW_CAPACITY		= 64;
	static constexpr u32 STOCK_WORLD_RENDERER_V2_SHADOW_ALLOCATION_CAPACITY = 32;

	struct stock_world_renderer_v2_shadow_context_config_t
	{
		u16	 view_max		= 0;
		bool record_timings = false;
	};

	struct stock_world_renderer_v2_shadow_allocation_t
	{
		gfx_handle_t texture	   = {};
		u64			 last_used_id  = 0;
		u64			 retire_id	   = 0;
		gpu_index_t	 texture_index = NULL_GPU_INDEX;
		u32			 stable_id	   = UINT32_MAX;
		vec2u16_t	 resolution	   = vec2u16_t::zero;
		u8			 type		   = 0;
		u8			 layer_count   = 0;
	};

	class SFG_API stock_world_renderer_v2_shadow_context_t final
	{
	public:
		stock_world_renderer_v2_shadow_context_t()																   = default;
		~stock_world_renderer_v2_shadow_context_t()																   = default;
		stock_world_renderer_v2_shadow_context_t(const stock_world_renderer_v2_shadow_context_t& other)			   = delete;
		stock_world_renderer_v2_shadow_context_t& operator=(const stock_world_renderer_v2_shadow_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(const stock_world_renderer_v2_shadow_context_config_t& config);
		void uninit();
		void begin_allocations();
		void end_allocations();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		stock_world_renderer_v2_shadow_allocation_t*	   get_or_create_allocation(u32 stable_id, u8 type, vec2u16_t resolution, u8 layer_count);
		const stock_world_renderer_v2_shadow_allocation_t* find_allocation(u32 stable_id, u8 type) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline u16 get_view_max() const
		{
			return _config.view_max;
		}

		inline gfx_handle_t get_command_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_shadows;
		}

		inline buffer_t& get_shadow_views_buffer(u8 frame_index)
		{
			return _pfd[frame_index].shadow_views;
		}

		inline const buffer_t& get_shadow_views_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].shadow_views;
		}

	private:
		struct frame_data_t
		{
			gfx_handle_t cmd_shadows  = {};
			buffer_t	 shadow_views = {};
		};

		frame_data_t									_pfd[BACK_BUFFER_COUNT]											 = {};
		stock_world_renderer_v2_shadow_allocation_t		_allocations[STOCK_WORLD_RENDERER_V2_SHADOW_ALLOCATION_CAPACITY] = {};
		u64												_id_counter														 = 0;
		stock_world_renderer_v2_shadow_context_config_t _config															 = {};
	};
}
