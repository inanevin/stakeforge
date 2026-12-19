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
	/// <summary>Hard upper bound on per-frame shadow views supported by <see cref="stock_world_renderer_shadow_context_t"/>.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_SHADOW_VIEW_CAPACITY = 64;

	/// <summary>Maximum number of concurrent shadow-map texture allocations managed by <see cref="stock_world_renderer_shadow_context_t"/>.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_SHADOW_ALLOCATION_CAPACITY = 32;

	/// <summary>
	/// Initialization settings for <see cref="stock_world_renderer_shadow_context_t"/>.
	/// </summary>
	struct stock_world_renderer_shadow_context_config_t
	{
		u16	 view_max		= 0;
		bool record_timings = false;
	};

	/// <summary>
	/// GPU depth-texture allocation (2D, 2D array, or cubemap) bound to a shadow-casting light.
	/// </summary>
	struct stock_world_renderer_shadow_allocation_t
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

	/// <summary>
	/// Manages dynamic shadow-map texture allocations, per-frame shadow view buffers, and shadow pass command buffers.
	/// </summary>
	class SFG_API stock_world_renderer_shadow_context_t final
	{
	public:
		stock_world_renderer_shadow_context_t()																 = default;
		~stock_world_renderer_shadow_context_t()															 = default;
		stock_world_renderer_shadow_context_t(const stock_world_renderer_shadow_context_t& other)			 = delete;
		stock_world_renderer_shadow_context_t& operator=(const stock_world_renderer_shadow_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Allocates per-frame shadow command buffers and shadow-view GPU buffers according to <paramref name="config"/>.</summary>
		void init(const stock_world_renderer_shadow_context_config_t& config);

		/// <summary>Destroys all shadow-map texture allocations, view buffers, and command buffers.</summary>
		void uninit();

		/// <summary>Advances the allocation frame counter before resolving shadow maps for the current frame.</summary>
		void begin_allocations();

		/// <summary>Retires and destroys shadow-map allocations that have gone unused past the frame latency window.</summary>
		void end_allocations();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Returns an existing shadow-map allocation matching <paramref name="stable_id"/> and <paramref name="type"/> (recreating on size/layer mismatch), or allocates a new slot.</summary>
		stock_world_renderer_shadow_allocation_t* get_or_create_allocation(u32 stable_id, u8 type, vec2u16_t resolution, u8 layer_count);

		/// <summary>Finds an active shadow-map allocation by <paramref name="stable_id"/> and light <paramref name="type"/>, or returns <c>nullptr</c>.</summary>
		const stock_world_renderer_shadow_allocation_t* find_allocation(u32 stable_id, u8 type) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the configured maximum number of shadow views per frame.</summary>
		inline u16 get_view_max() const
		{
			return _config.view_max;
		}

		/// <summary>Returns the graphics command buffer used to record shadow depth passes on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_shadows;
		}

		/// <summary>Returns the mutable per-frame GPU buffer storing <see cref="stock_world_renderer_gpu_shadow_view_t"/> entries.</summary>
		inline buffer_t& get_shadow_views_buffer(u8 frame_index)
		{
			return _pfd[frame_index].shadow_views;
		}

		/// <summary>Returns the const per-frame GPU buffer storing <see cref="stock_world_renderer_gpu_shadow_view_t"/> entries.</summary>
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

		frame_data_t								 _pfd[BACK_BUFFER_COUNT]									   = {};
		stock_world_renderer_shadow_allocation_t	 _allocations[STOCK_WORLD_RENDERER_SHADOW_ALLOCATION_CAPACITY] = {};
		u64											 _id_counter												   = 0;
		stock_world_renderer_shadow_context_config_t _config													   = {};
	};
}
