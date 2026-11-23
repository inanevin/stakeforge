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
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	struct stock_world_renderer_post_process_t;

	class SFG_API stock_world_renderer_exposure_context_t final
	{
	public:
		stock_world_renderer_exposure_context_t()																 = default;
		~stock_world_renderer_exposure_context_t()																 = default;
		stock_world_renderer_exposure_context_t(const stock_world_renderer_exposure_context_t& other)			 = delete;
		stock_world_renderer_exposure_context_t& operator=(const stock_world_renderer_exposure_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init();
		void uninit();
		void create_resources();
		void destroy_resources();
		void reset()
		{
			_history_valid = false;
		}

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------
		void render(gfx_handle_t cmd, const stock_world_renderer_post_process_t& settings, gfx_handle_t lighting_texture, gpu_index_t lighting_index, vec2u16_t size, gpu_index_t global_index, u8 frame_index);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------
		gpu_index_t get_exposure_index() const
		{
			return _exposure_index;
		}
		bool is_created() const
		{
			return _resources_created;
		}

	private:
		struct frame_data_t
		{
			u8*			 mapped = nullptr;
			gfx_handle_t buffer = {};
			gpu_index_t	 index	= NULL_GPU_INDEX;
		};
		frame_data_t _pfd[BACK_BUFFER_COUNT] = {};
		gfx_handle_t _histogram				 = {};
		gfx_handle_t _exposure				 = {};
		gfx_handle_t _histogram_shader		 = {};
		gfx_handle_t _reduce_shader			 = {};
		gpu_index_t	 _histogram_index		 = NULL_GPU_INDEX;
		gpu_index_t	 _histogram_uav_index	 = NULL_GPU_INDEX;
		gpu_index_t	 _exposure_index		 = NULL_GPU_INDEX;
		gpu_index_t	 _exposure_uav_index	 = NULL_GPU_INDEX;
		entity_id_t	 _camera_id				 = NULL_ENTITY_ID;
		bool		 _history_valid			 = false;
		bool		 _resources_created		 = false;
	};
}
