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
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/quat.hpp"

namespace sfg
{
#define STOCK_WORLD_RENDERER_REFLECTION_ALLOCATION_CAPACITY	 256
#define STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT			 6
#define STOCK_WORLD_RENDERER_REFLECTION_SH_COEFFICIENT_COUNT 9

	struct stock_world_renderer_reflection_context_config_t
	{
		u16	 allocation_max = 0;
		bool record_timings = false;
	};

	struct stock_world_renderer_reflection_allocation_t
	{
		quat_t		 capture_rotation																  = quat_t::identity;
		u8*			 mapped_view_data[BACK_BUFFER_COUNT][STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT]  = {};
		gfx_handle_t view_data[BACK_BUFFER_COUNT][STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT]		  = {};
		gfx_handle_t radiance_texture																  = {};
		gfx_handle_t specular_texture																  = {};
		gfx_handle_t depth_texture																	  = {};
		u64			 last_used_id																	  = 0;
		u64			 retire_id																		  = 0;
		gpu_index_t	 view_data_indices[BACK_BUFFER_COUNT][STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT] = {};
		gpu_index_t	 radiance_texture_index															  = NULL_GPU_INDEX;
		gpu_index_t	 specular_texture_index															  = NULL_GPU_INDEX;
		gpu_index_t	 specular_texture_uav_indices[TEXTURE_MAX_VIEWS]								  = {};
		gpu_index_t	 depth_texture_index															  = NULL_GPU_INDEX;
		u32			 diffuse_sh_coefficient_offset													  = UINT32_MAX;
		u32			 stable_id																		  = UINT32_MAX;
		u32			 capture_revision																  = 0;
		u32			 generation																		  = UINT32_MAX;
		u16			 resolution																		  = 0;
		u8			 specular_mip_count																  = 0;
		u8			 pending_render																	  = 0;
		u8			 ready																			  = 0;
		u8			 capture_skybox_only															  = 0;
		u8			 pad[2]																			  = {};
	};

	class SFG_API stock_world_renderer_reflection_context_t final
	{
	public:
		stock_world_renderer_reflection_context_t()																	 = default;
		~stock_world_renderer_reflection_context_t()																 = default;
		stock_world_renderer_reflection_context_t(const stock_world_renderer_reflection_context_t& other)			 = delete;
		stock_world_renderer_reflection_context_t& operator=(const stock_world_renderer_reflection_context_t& other) = delete;
		stock_world_renderer_reflection_context_t(stock_world_renderer_reflection_context_t&& other) noexcept;
		stock_world_renderer_reflection_context_t& operator=(stock_world_renderer_reflection_context_t&& other) noexcept;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init(const stock_world_renderer_reflection_context_config_t& config);
		void uninit();
		void begin_allocations();
		void end_allocations();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------
		stock_world_renderer_reflection_allocation_t* get_or_create_allocation(u32 stable_id, u16 resolution, u32 generation);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------
		const stock_world_renderer_reflection_allocation_t* find_allocation(u32 stable_id) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------
		inline gfx_handle_t get_diffuse_sh_buffer() const
		{
			return _diffuse_sh_buffer;
		}

		inline gfx_handle_t get_probe_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].probe_buffer;
		}

		inline gfx_handle_t get_command_buffer_graphics(u8 frame_index) const
		{
			return _pfd[frame_index].command_buffer_graphics;
		}

		inline gfx_handle_t get_command_buffer_compute(u8 frame_index) const
		{
			return _pfd[frame_index].command_buffer_compute;
		}

		inline gfx_handle_t get_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].semaphore;
		}

		inline u64 next_semaphore_value(u8 frame_index) const
		{
			return ++_pfd[frame_index].semaphore_value;
		}

		inline gfx_handle_t get_probe_staging(u8 frame_index) const
		{
			return _pfd[frame_index].probe_staging;
		}

		inline u8* get_mapped_probe_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_probe_buffer;
		}

		inline gpu_index_t get_probe_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].probe_buffer_index;
		}

		inline gpu_index_t get_diffuse_sh_buffer_index() const
		{
			return _diffuse_sh_buffer_index;
		}

		inline gpu_index_t get_diffuse_sh_buffer_uav_index() const
		{
			return _diffuse_sh_buffer_uav_index;
		}

		inline gfx_handle_t get_specular_prefilter_shader() const
		{
			return _specular_prefilter_shader;
		}

		inline gfx_handle_t get_diffuse_sh_shader() const
		{
			return _diffuse_sh_shader;
		}

		inline gpu_index_t get_view_data_index(const stock_world_renderer_reflection_allocation_t& allocation, u8 frame_index, u8 face) const
		{
			return allocation.view_data_indices[frame_index][face];
		}

		inline u8* get_mapped_view_data(const stock_world_renderer_reflection_allocation_t& allocation, u8 frame_index, u8 face) const
		{
			return allocation.mapped_view_data[frame_index][face];
		}

		inline u16 get_probe_max() const
		{
			return _config.allocation_max;
		}

		inline u16 get_next_capture_index() const
		{
			return _next_capture_index;
		}

		inline void set_next_capture_index(u16 index)
		{
			_next_capture_index = index;
		}

		inline stock_world_renderer_reflection_allocation_t& get_allocation(u16 index)
		{
			return _allocations[index];
		}

	private:
		void destroy_allocation(stock_world_renderer_reflection_allocation_t& allocation);

	private:
		struct stock_world_renderer_reflection_context_frame_data_t
		{
			u8*			 mapped_probe_buffer	 = nullptr;
			gfx_handle_t command_buffer_graphics = {};
			gfx_handle_t command_buffer_compute	 = {};
			gfx_handle_t semaphore				 = {};
			gfx_handle_t probe_buffer			 = {};
			gfx_handle_t probe_staging			 = {};
			mutable u64	 semaphore_value		 = 0;
			gpu_index_t	 probe_buffer_index		 = NULL_GPU_INDEX;
		};

	private:
		stock_world_renderer_reflection_context_frame_data_t _pfd[BACK_BUFFER_COUNT]										   = {};
		stock_world_renderer_reflection_allocation_t		 _allocations[STOCK_WORLD_RENDERER_REFLECTION_ALLOCATION_CAPACITY] = {};
		u64													 _id_counter													   = 0;
		gfx_handle_t										 _diffuse_sh_buffer												   = {};
		gfx_handle_t										 _specular_prefilter_shader										   = {};
		gfx_handle_t										 _diffuse_sh_shader												   = {};
		gpu_index_t											 _diffuse_sh_buffer_index										   = NULL_GPU_INDEX;
		gpu_index_t											 _diffuse_sh_buffer_uav_index									   = NULL_GPU_INDEX;
		stock_world_renderer_reflection_context_config_t	 _config														   = {};
		u16													 _next_capture_index											   = 0;
	};
}
