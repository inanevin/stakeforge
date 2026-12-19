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
	struct stock_world_renderer_ssao_t;
	struct world_renderer_view_t;

	/// <summary>
	/// Owns GPU textures, constant buffers, command buffers, and semaphores for the deinterleaved SSAO and blur compute passes.
	/// </summary>
	class SFG_API stock_world_renderer_ssao_context_t final
	{
	public:
		stock_world_renderer_ssao_context_t()															 = default;
		~stock_world_renderer_ssao_context_t()															 = default;
		stock_world_renderer_ssao_context_t(const stock_world_renderer_ssao_context_t& other)			 = delete;
		stock_world_renderer_ssao_context_t& operator=(const stock_world_renderer_ssao_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Stores timing configuration without allocating SSAO textures.</summary>
		void init(bool record_timings);

		/// <summary>Destroys all SSAO textures, constant buffers, command buffers, and semaphores.</summary>
		void uninit();

		/// <summary>Allocates SSAO command buffers, semaphores, CBVs, and full/quarter-resolution textures for <paramref name="size"/> (pixels).</summary>
		void create_resources(vec2u16_t size);

		/// <summary>Releases all SSAO GPU resources.</summary>
		void destroy_resources();

		/// <summary>Recreates resolution-dependent SSAO textures for <paramref name="size"/> (pixels).</summary>
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Uploads SSAO projection and kernel parameters into the CBV for <paramref name="frame_index"/>.</summary>
		void update_cbv(u8 frame_index, const stock_world_renderer_ssao_t& ssao, const world_renderer_view_t& main_view, vec2u16_t size);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns <c>true</c> if SSAO GPU resources are currently allocated.</summary>
		inline bool is_created() const
		{
			return _resources_created;
		}

		/// <summary>Returns the compute command buffer used for SSAO passes on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_ssao;
		}

		/// <summary>Returns the synchronization semaphore for SSAO compute completion on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].semaphore;
		}

		/// <summary>Increments and returns the next signal value for the SSAO semaphore on <paramref name="frame_index"/>.</summary>
		inline u64 next_semaphore_value(u8 frame_index) const
		{
			return ++_pfd[frame_index].semaphore_value;
		}

		/// <summary>Returns the bindless CBV index of the SSAO parameter buffer for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_cbv_index(u8 frame_index) const
		{
			return _pfd[frame_index].cbv.get_index();
		}

		/// <summary>Returns the final blurred ambient occlusion texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_ao_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ao_texture;
		}

		/// <summary>Returns the SRV bindless index of the final ambient occlusion texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ao_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_texture_index;
		}

		/// <summary>Returns the UAV bindless index of the final ambient occlusion texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ao_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_texture_uav_index;
		}

		/// <summary>Returns the raw (pre-blur) SSAO texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_ao_raw_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ao_raw_texture;
		}

		/// <summary>Returns the SRV bindless index of the raw SSAO texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ao_raw_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_raw_texture_index;
		}

		/// <summary>Returns the UAV bindless index of the raw SSAO texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ao_raw_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_raw_texture_uav_index;
		}

		/// <summary>Returns the intermediate bilateral-blur texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_ao_blur_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ao_blur_texture;
		}

		/// <summary>Returns the SRV bindless index of the intermediate blur texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ao_blur_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_blur_texture_index;
		}

		/// <summary>Returns the UAV bindless index of the intermediate blur texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ao_blur_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_blur_texture_uav_index;
		}

		/// <summary>Returns the deinterleaved quarter-resolution depth texture array handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_ssao_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_depth_texture;
		}

		/// <summary>Returns the SRV bindless index of the deinterleaved depth texture array for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ssao_depth_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_depth_texture_index;
		}

		/// <summary>Returns the UAV bindless index of the deinterleaved depth texture array for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_ssao_depth_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_depth_texture_uav_index;
		}

	private:
		struct frame_data_t
		{
			gfx_handle_t cmd_ssao					  = {};
			gfx_handle_t semaphore					  = {};
			mutable u64	 semaphore_value			  = 0;
			buffer_gpu_t cbv						  = {};
			gfx_handle_t ao_texture					  = {};
			gfx_handle_t ao_raw_texture				  = {};
			gfx_handle_t ao_blur_texture			  = {};
			gfx_handle_t ssao_depth_texture			  = {};
			gpu_index_t	 ao_texture_index			  = NULL_GPU_INDEX;
			gpu_index_t	 ao_texture_uav_index		  = NULL_GPU_INDEX;
			gpu_index_t	 ao_raw_texture_index		  = NULL_GPU_INDEX;
			gpu_index_t	 ao_raw_texture_uav_index	  = NULL_GPU_INDEX;
			gpu_index_t	 ao_blur_texture_index		  = NULL_GPU_INDEX;
			gpu_index_t	 ao_blur_texture_uav_index	  = NULL_GPU_INDEX;
			gpu_index_t	 ssao_depth_texture_index	  = NULL_GPU_INDEX;
			gpu_index_t	 ssao_depth_texture_uav_index = NULL_GPU_INDEX;
		};

		void create_textures(vec2u16_t size);
		void destroy_textures();

		frame_data_t _pfd[BACK_BUFFER_COUNT] = {};
		bool		 _resources_created		 = false;
		bool		 _record_timings		 = false;
	};
}
