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

#include "stock_world_renderer_gpu_data.hpp"

#include "core/common/sfg_exports.hpp"
#include "core/common/size_definitions.hpp"
#include "core/gfx/buffer.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2u16.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/post_process_settings.hpp"

namespace sfg
{
	struct stock_world_renderer_post_process_t;
	struct stock_world_renderer_snapshot_t;

	/// <summary>Number of mip levels in the bloom downsample/upsample pyramid.</summary>
	static inline constexpr u8 STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT = 5;

	/// <summary>
	/// Owns GPU resources, textures, and constant buffers for bloom, auto-exposure, tonemapping/LPM, and SMAA post-processing passes.
	/// </summary>
	class SFG_API stock_world_renderer_post_context_t final
	{
	public:
		stock_world_renderer_post_context_t()															 = default;
		~stock_world_renderer_post_context_t()															 = default;
		stock_world_renderer_post_context_t(const stock_world_renderer_post_context_t& other)			 = delete;
		stock_world_renderer_post_context_t& operator=(const stock_world_renderer_post_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Initializes tonemapping constant buffers and records whether GPU timestamps should be enabled.</summary>
		void init(bool record_timings);

		/// <summary>Destroys all bloom, auto-exposure, SMAA, and tonemapping GPU resources.</summary>
		void uninit();

		/// <summary>Allocates bloom mip-chain textures, command buffers, and semaphores for <paramref name="size"/> (pixels).</summary>
		void create_bloom_resources(vec2u16_t size);

		/// <summary>Destroys all bloom textures, command buffers, and semaphores.</summary>
		void destroy_bloom_resources();

		/// <summary>Recreates bloom mip-chain textures for <paramref name="size"/> (pixels).</summary>
		void resize_bloom(vec2u16_t size);

		/// <summary>Allocates luminance histogram, exposure history, and exposure CBV resources.</summary>
		void create_exposure_resources();

		/// <summary>Destroys all auto-exposure textures and constant buffers.</summary>
		void destroy_exposure_resources();

		/// <summary>Marks auto-exposure adaptation history invalid so the next frame snaps to the measured luminance.</summary>
		void reset_exposure_history();

		/// <summary>Allocates SMAA intermediate textures and binds area/search lookup tables for <paramref name="size"/> (pixels).</summary>
		void create_smaa_resources(vec2u16_t size);

		/// <summary>Destroys all SMAA intermediate textures.</summary>
		void destroy_smaa_resources();

		/// <summary>Recreates SMAA intermediate textures for <paramref name="size"/> (pixels).</summary>
		void resize_smaa(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Uploads auto-exposure parameters for <paramref name="frame_index"/> and resets history when the view camera or selected volume changes.</summary>
		void update_exposure_cbv(u8 frame_index, const stock_world_renderer_snapshot_t& snapshot);

		/// <summary>Uploads tonemapping, LPM control constants, and LUT parameters for <paramref name="frame_index"/> from <paramref name="settings"/>.</summary>
		void update_tonemap_cbv(u8 frame_index, const stock_world_renderer_post_process_t& settings);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns <c>true</c> if bloom GPU resources are currently allocated.</summary>
		inline bool is_bloom_created() const
		{
			return _bloom_created;
		}

		/// <summary>Returns <c>true</c> if auto-exposure GPU resources are currently allocated.</summary>
		inline bool is_exposure_created() const
		{
			return _exposure_created;
		}

		/// <summary>Returns <c>true</c> if SMAA GPU resources are currently allocated.</summary>
		inline bool is_smaa_created() const
		{
			return _smaa_created;
		}

		/// <summary>Returns the bloom compute command buffer for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_bloom_command_buffer(u8 frame_index) const
		{
			return _bloom_pfd[frame_index].cmd_bloom;
		}

		/// <summary>Returns the bloom synchronization semaphore for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_bloom_semaphore(u8 frame_index) const
		{
			return _bloom_pfd[frame_index].semaphore;
		}

		/// <summary>Increments and returns the next signal value for the bloom semaphore on <paramref name="frame_index"/>.</summary>
		inline u64 next_bloom_semaphore_value(u8 frame_index)
		{
			return ++_bloom_pfd[frame_index].semaphore_value;
		}

		/// <summary>Returns the bloom downsample mip-chain texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_bloom_downsample_texture(u8 frame_index) const
		{
			return _bloom_pfd[frame_index].downsample;
		}

		/// <summary>Returns the SRV bindless index for downsample mip <paramref name="level"/> on <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_bloom_downsample_index(u8 frame_index, u8 level) const
		{
			return _bloom_pfd[frame_index].downsample_index[level];
		}

		/// <summary>Returns the UAV bindless index for downsample mip <paramref name="level"/> on <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_bloom_downsample_uav_index(u8 frame_index, u8 level) const
		{
			return _bloom_pfd[frame_index].downsample_uav_index[level];
		}

		/// <summary>Returns the bloom upsample mip-chain texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_bloom_upsample_texture(u8 frame_index) const
		{
			return _bloom_pfd[frame_index].upsample;
		}

		/// <summary>Returns the SRV bindless index for upsample mip <paramref name="level"/> on <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_bloom_upsample_index(u8 frame_index, u8 level) const
		{
			return _bloom_pfd[frame_index].upsample_index[level];
		}

		/// <summary>Returns the UAV bindless index for upsample mip <paramref name="level"/> on <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_bloom_upsample_uav_index(u8 frame_index, u8 level) const
		{
			return _bloom_pfd[frame_index].upsample_uav_index[level];
		}

		/// <summary>Returns the auto-exposure luminance histogram texture handle.</summary>
		inline gfx_handle_t get_exposure_histogram_texture() const
		{
			return _exposure_histogram;
		}

		/// <summary>Returns the SRV bindless index of the auto-exposure histogram texture.</summary>
		inline gpu_index_t get_exposure_histogram_index() const
		{
			return _exposure_histogram_index;
		}

		/// <summary>Returns the UAV bindless index of the auto-exposure histogram texture.</summary>
		inline gpu_index_t get_exposure_histogram_uav_index() const
		{
			return _exposure_histogram_uav_index;
		}

		/// <summary>Returns the adapted exposure history texture handle.</summary>
		inline gfx_handle_t get_exposure_history_texture() const
		{
			return _exposure_history;
		}

		/// <summary>Returns the SRV bindless index of the adapted exposure history texture.</summary>
		inline gpu_index_t get_exposure_history_index() const
		{
			return _exposure_history_index;
		}

		/// <summary>Returns the UAV bindless index of the adapted exposure history texture.</summary>
		inline gpu_index_t get_exposure_history_uav_index() const
		{
			return _exposure_history_uav_index;
		}

		/// <summary>Returns the bindless CBV index for auto-exposure settings on <paramref name="frame_index"/>, or <see cref="NULL_GPU_INDEX"/> if uncreated.</summary>
		inline gpu_index_t get_exposure_cbv_index(u8 frame_index) const
		{
			return _exposure_created ? _exposure_cbvs[frame_index].get_index() : NULL_GPU_INDEX;
		}

		/// <summary>Returns the bindless CBV index for tonemapping settings on <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_tonemap_cbv_index(u8 frame_index) const
		{
			return _tonemap_cbvs[frame_index].get_index();
		}

		/// <summary>Returns the SMAA input (tonemapped LDR) texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_smaa_input_texture(u8 frame_index) const
		{
			return _smaa_pfd[frame_index].input_texture;
		}

		/// <summary>Returns the SRV bindless index of the SMAA input texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_smaa_input_texture_index(u8 frame_index) const
		{
			return _smaa_pfd[frame_index].input_texture_index;
		}

		/// <summary>Returns the SMAA edge-detection texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_smaa_edges_texture(u8 frame_index) const
		{
			return _smaa_pfd[frame_index].edges_texture;
		}

		/// <summary>Returns the SRV bindless index of the SMAA edge-detection texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_smaa_edges_texture_index(u8 frame_index) const
		{
			return _smaa_pfd[frame_index].edges_texture_index;
		}

		/// <summary>Returns the SMAA blending-weights texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_smaa_weights_texture(u8 frame_index) const
		{
			return _smaa_pfd[frame_index].weights_texture;
		}

		/// <summary>Returns the SRV bindless index of the SMAA blending-weights texture for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_smaa_weights_texture_index(u8 frame_index) const
		{
			return _smaa_pfd[frame_index].weights_texture_index;
		}

		/// <summary>Returns the SRV bindless index of the precomputed SMAA area LUT texture.</summary>
		inline gpu_index_t get_smaa_area_index() const
		{
			return _smaa_area_index;
		}

		/// <summary>Returns the SRV bindless index of the precomputed SMAA search LUT texture.</summary>
		inline gpu_index_t get_smaa_search_index() const
		{
			return _smaa_search_index;
		}

	private:
		struct bloom_frame_data_t
		{
			gfx_handle_t cmd_bloom													  = {};
			gfx_handle_t semaphore													  = {};
			u64			 semaphore_value											  = 0;
			gfx_handle_t downsample													  = {};
			gfx_handle_t upsample													  = {};
			gpu_index_t	 downsample_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT]	  = {};
			gpu_index_t	 downsample_uav_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT] = {};
			gpu_index_t	 upsample_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT]		  = {};
			gpu_index_t	 upsample_uav_index[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT]	  = {};
		};

		struct smaa_frame_data_t
		{
			gfx_handle_t input_texture		   = {};
			gfx_handle_t edges_texture		   = {};
			gfx_handle_t weights_texture	   = {};
			gpu_index_t	 input_texture_index   = NULL_GPU_INDEX;
			gpu_index_t	 edges_texture_index   = NULL_GPU_INDEX;
			gpu_index_t	 weights_texture_index = NULL_GPU_INDEX;
		};

		void create_bloom_textures(vec2u16_t size);
		void destroy_bloom_textures();
		void create_smaa_textures(vec2u16_t size);
		void destroy_smaa_textures();

		bloom_frame_data_t				   _bloom_pfd[BACK_BUFFER_COUNT]	 = {};
		smaa_frame_data_t				   _smaa_pfd[BACK_BUFFER_COUNT]		 = {};
		buffer_gpu_t					   _exposure_cbvs[BACK_BUFFER_COUNT] = {};
		buffer_gpu_t					   _tonemap_cbvs[BACK_BUFFER_COUNT]	 = {};
		stock_world_renderer_gpu_tonemap_t _tonemap_data					 = {};
		post_process_lpm_t				   _lpm								 = {};
		gfx_handle_t					   _exposure_histogram				 = {};
		gfx_handle_t					   _exposure_history				 = {};
		gpu_index_t						   _exposure_histogram_index		 = NULL_GPU_INDEX;
		gpu_index_t						   _exposure_histogram_uav_index	 = NULL_GPU_INDEX;
		gpu_index_t						   _exposure_history_index			 = NULL_GPU_INDEX;
		gpu_index_t						   _exposure_history_uav_index		 = NULL_GPU_INDEX;
		gpu_index_t						   _smaa_area_index					 = NULL_GPU_INDEX;
		gpu_index_t						   _smaa_search_index				 = NULL_GPU_INDEX;
		entity_id_t						   _exposure_camera_id				 = NULL_ENTITY_ID;
		entity_id_t						   _exposure_volume_id				 = NULL_ENTITY_ID;
		bool							   _record_timings					 = false;
		bool							   _bloom_created					 = false;
		bool							   _exposure_created				 = false;
		bool							   _exposure_history_valid			 = false;
		bool							   _smaa_created					 = false;
		bool							   _lpm_valid						 = false;
	};
}
