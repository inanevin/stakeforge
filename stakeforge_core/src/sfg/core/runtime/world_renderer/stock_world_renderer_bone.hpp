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

#include "stock_world_renderer_gpu_bone.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/resources/resource_handle.hpp"

namespace sfg
{
	struct stock_world_renderer_skin_t
	{
		render_resource_handle_t vertex_buffer = {};
		resource_handle_t		 skeleton	   = NULL_RESOURCE_HANDLE;
		u32						 entity_index  = UINT32_MAX;
		u32						 bone_offset   = 0;
		u32						 bone_count	   = 0;
	};

	struct stock_world_renderer_bone_t
	{
		stock_world_renderer_gpu_bone_t gpu_bone = {};
	};
}
