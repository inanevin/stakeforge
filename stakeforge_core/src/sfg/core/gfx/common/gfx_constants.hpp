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

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "core/common/size_definitions.hpp"
#include "core/memory/pool_handle.hpp"

namespace sfg
{
	/// <summary>Number of swapchain back buffers allocated per swapchain.</summary>
#define BACK_BUFFER_COUNT 3

	/// <summary>Maximum number of frames that may be in flight simultaneously on the GPU.</summary>
#define FRAME_LATENCY 2

	/// <summary>Maximum number of resource views (SRV/RTV/DSV/UAV) that can be attached to a single texture.</summary>
	inline constexpr u8 TEXTURE_MAX_VIEWS = 16;

	// 0 discrete, 1 integratd
#define GPU_DEVICE 0

	/// <summary>Underlying 16-bit pool slot index used for GPU resource handles.</summary>
	typedef u16 gfx_id_t;

	/// <summary>Mesh triangle/primitive index type used across geometry buffers.</summary>
	typedef u32 primitive_index_t;

	/// <summary>Bindless descriptor heap index passed to shaders to reference a GPU resource.</summary>
	typedef u32 gpu_index_t;

	/// <summary>[Engine Internal] Type tag distinguishing <see cref="gfx_handle_t"/> from other pool handles.</summary>
	struct gfx_handle_tag
	{
	};

	/// <summary>Opaque generational handle referencing a graphics backend resource (buffer, texture, pipeline, etc.).</summary>
	typedef pool_handle_t<gfx_id_t, gfx_handle_tag> gfx_handle_t;

	/// <summary>Sentinel value representing an invalid or unassigned raw <see cref="gfx_id_t"/>.</summary>
#define NULL_GFX_ID static_cast<sfg::gfx_id_t>(0xFFFFu)

	/// <summary>Sentinel value representing an invalid or unassigned bindless <see cref="gpu_index_t"/>.</summary>
#define NULL_GPU_INDEX static_cast<sfg::gpu_index_t>(0xFFFFFFFFu)
}
