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
#include "core/math/quat.hpp"

namespace sfg
{
	/// <summary>Maximum number of live reflection probe GPU allocations managed by <see cref="stock_world_renderer_reflection_context_t"/>.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_REFLECTION_ALLOCATION_CAPACITY = 256;

	/// <summary>Number of cubemap faces per reflection probe (6).</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT = 6;

	/// <summary>Number of L2 spherical harmonics coefficients stored per reflection probe (9).</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_REFLECTION_SH_COEFFICIENT_COUNT = 9;

	/// <summary>Specular prefilter sample count for manual/baked reflection captures.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_REFLECTION_SPECULAR_SAMPLE_COUNT = 1024;

	/// <summary>Specular prefilter sample count for realtime reflection captures.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_REFLECTION_REALTIME_SPECULAR_SAMPLE_COUNT = 128;

	/// <summary>Sample count used for diffuse spherical harmonics projection.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_REFLECTION_SH_SAMPLE_COUNT = 4096;

	/// <summary>
	/// Initialization settings for <see cref="stock_world_renderer_reflection_context_t"/>.
	/// </summary>
	struct stock_world_renderer_reflection_context_config_t
	{
		u16	 allocation_max = 0;
		bool record_timings = false;
	};

	/// <summary>
	/// GPU cubemap, depth target, and diffuse SH slot allocation bound to a single reflection probe entity.
	/// </summary>
	struct stock_world_renderer_reflection_allocation_t
	{
		quat_t		 capture_rotation								 = quat_t::identity;
		gfx_handle_t radiance_texture								 = {};
		gfx_handle_t specular_texture								 = {};
		gfx_handle_t depth_texture									 = {};
		u64			 last_used_id									 = 0;
		u64			 retire_id										 = 0;
		gpu_index_t	 radiance_texture_index							 = NULL_GPU_INDEX;
		gpu_index_t	 specular_texture_index							 = NULL_GPU_INDEX;
		gpu_index_t	 specular_texture_uav_indices[TEXTURE_MAX_VIEWS] = {};
		gpu_index_t	 depth_texture_index							 = NULL_GPU_INDEX;
		u32			 diffuse_sh_coefficient_offset					 = UINT32_MAX;
		u32			 stable_id										 = UINT32_MAX;
		u32			 capture_revision								 = 0;
		u32			 generation										 = UINT32_MAX;
		u16			 resolution										 = 0;
		u8			 specular_mip_count								 = 0;
		u8			 pending_render									 = 0;
		u8			 ready											 = 0;
		u8			 capture_skybox_only							 = 0;
	};

	/// <summary>
	/// Manages reflection probe cubemap allocations, diffuse SH storage, probe buffers, and capture/prefilter command buffers.
	/// </summary>
	class SFG_API stock_world_renderer_reflection_context_t final
	{
	public:
		stock_world_renderer_reflection_context_t()																	 = default;
		~stock_world_renderer_reflection_context_t()																 = default;
		stock_world_renderer_reflection_context_t(const stock_world_renderer_reflection_context_t& other)			 = delete;
		stock_world_renderer_reflection_context_t& operator=(const stock_world_renderer_reflection_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Allocates the shared diffuse SH buffer, per-frame probe buffers, and reflection command buffers.</summary>
		void init(const stock_world_renderer_reflection_context_config_t& config);

		/// <summary>Destroys all probe allocations, buffers, command buffers, and semaphores.</summary>
		void uninit();

		/// <summary>Advances the allocation frame counter before resolving probes for the current frame.</summary>
		void begin_allocations();

		/// <summary>Retires and frees probe allocations that have gone unused past the frame latency window.</summary>
		void end_allocations();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Returns an existing allocation for <paramref name="stable_id"/> (recreating if resolution changed) or allocates a new slot.</summary>
		stock_world_renderer_reflection_allocation_t* get_or_create_allocation(u32 stable_id, u16 resolution, u32 generation);

		/// <summary>Finds an active reflection probe allocation by <paramref name="stable_id"/>, or returns <c>nullptr</c> if none exists.</summary>
		const stock_world_renderer_reflection_allocation_t* find_allocation(u32 stable_id) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the GPU buffer handle storing L2 diffuse SH coefficients for all probes.</summary>
		inline gfx_handle_t get_diffuse_sh_buffer() const
		{
			return _diffuse_sh_buffer;
		}

		/// <summary>Returns the SRV bindless index of the diffuse SH buffer.</summary>
		inline gpu_index_t get_diffuse_sh_buffer_index() const
		{
			return _diffuse_sh_buffer_index;
		}

		/// <summary>Returns the UAV bindless index of the diffuse SH buffer.</summary>
		inline gpu_index_t get_diffuse_sh_buffer_uav_index() const
		{
			return _diffuse_sh_buffer_uav_index;
		}

		/// <summary>Returns the mutable per-frame GPU buffer storing <see cref="stock_world_renderer_gpu_reflection_probe_t"/> entries.</summary>
		inline buffer_t& get_probes_buffer(u8 frame_index)
		{
			return _pfd[frame_index].probes;
		}

		/// <summary>Returns the const per-frame GPU buffer storing <see cref="stock_world_renderer_gpu_reflection_probe_t"/> entries.</summary>
		inline const buffer_t& get_probes_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].probes;
		}

		/// <summary>Returns the graphics command buffer used for reflection cubemap face rendering on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_graphics(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_graphics;
		}

		/// <summary>Returns the compute command buffer used for SH projection and specular prefiltering on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_compute(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_compute;
		}

		/// <summary>Returns the synchronization semaphore coordinating reflection capture and prefilter passes on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].semaphore;
		}

		/// <summary>Increments and returns the next signal value for the reflection semaphore on <paramref name="frame_index"/>.</summary>
		inline u64 next_semaphore_value(u8 frame_index)
		{
			return ++_pfd[frame_index].semaphore_value;
		}

		/// <summary>Returns the configured maximum number of active reflection probes.</summary>
		inline u16 get_probe_max() const
		{
			return _config.allocation_max;
		}

		/// <summary>Returns the round-robin index of the next reflection probe eligible for capture.</summary>
		inline u16 get_next_capture_index() const
		{
			return _next_capture_index;
		}

		/// <summary>Sets the round-robin index of the next reflection probe eligible for capture.</summary>
		inline void set_next_capture_index(u16 index)
		{
			_next_capture_index = index;
		}

		/// <summary>Returns the reflection allocation slot at <paramref name="index"/>.</summary>
		inline stock_world_renderer_reflection_allocation_t& get_allocation(u16 index)
		{
			return _allocations[index];
		}

	private:
		struct frame_data_t
		{
			gfx_handle_t cmd_graphics	 = {};
			gfx_handle_t cmd_compute	 = {};
			gfx_handle_t semaphore		 = {};
			u64			 semaphore_value = 0;
			buffer_t	 probes			 = {};
		};

		void destroy_allocation(stock_world_renderer_reflection_allocation_t& allocation);

		frame_data_t									 _pfd[BACK_BUFFER_COUNT]										   = {};
		stock_world_renderer_reflection_allocation_t	 _allocations[STOCK_WORLD_RENDERER_REFLECTION_ALLOCATION_CAPACITY] = {};
		u64												 _id_counter													   = 0;
		gfx_handle_t									 _diffuse_sh_buffer												   = {};
		gpu_index_t										 _diffuse_sh_buffer_index										   = NULL_GPU_INDEX;
		gpu_index_t										 _diffuse_sh_buffer_uav_index									   = NULL_GPU_INDEX;
		stock_world_renderer_reflection_context_config_t _config														   = {};
		u16												 _next_capture_index											   = 0;
	};
}
