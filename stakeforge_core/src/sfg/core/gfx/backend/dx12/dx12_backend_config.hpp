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

#include "core/gfx/common/gfx_constants.hpp"

namespace sfg
{
	/// <summary>[Engine Internal] Initial pool capacities and descriptor heap limits passed to <see cref="dx12_backend_t::init"/>.</summary>
	struct dx12_backend_config_t
	{
		gfx_id_t resource_initial_capacity			 = 1024;
		gfx_id_t texture_initial_capacity			 = 1024;
		gfx_id_t sampler_initial_capacity			 = 128;
		gfx_id_t semaphore_initial_capacity			 = 64;
		gfx_id_t shader_initial_capacity			 = 2048;
		gfx_id_t indirect_signature_initial_capacity = 256;
		gfx_id_t swapchain_initial_capacity			 = 8;
		gfx_id_t bind_group_initial_capacity		 = 512;
		gfx_id_t bind_layout_initial_capacity		 = 128;
		gfx_id_t command_buffer_initial_capacity	 = 256;
		gfx_id_t queue_initial_capacity				 = 8;
		gfx_id_t descriptor_initial_capacity		 = 1024;

		/// <summary>Maximum number of depth-stencil view descriptors in the DSV heap.</summary>
		u32 dsv_descriptor_max_count = 1024;

		/// <summary>Maximum number of render-target view descriptors in the RTV heap.</summary>
		u32 rtv_descriptor_max_count = 1024;

		/// <summary>Maximum number of CBV/SRV/UAV descriptors in the shader-visible bindless resource heap.</summary>
		u32 resource_descriptor_max_count = 4096;

		/// <summary>Maximum number of sampler descriptors in the shader-visible bindless sampler heap.</summary>
		u32 sampler_descriptor_max_count = 1024;

		u32 descriptor_free_block_initial_capacity = 1024;
		u32 scratch_initial_capacity			   = 100;
	};
}
