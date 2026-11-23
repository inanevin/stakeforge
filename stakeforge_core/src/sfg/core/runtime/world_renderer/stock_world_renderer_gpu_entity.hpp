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

#include "core/math/mat4x3.hpp"
#include "core/math/vec4f.hpp"

namespace sfg
{
	struct stock_world_renderer_gpu_entity_previous_t
	{
		mat4x3_t model = mat4x3_t::identity;
	};

	static_assert(sizeof(stock_world_renderer_gpu_entity_previous_t) == 48);

	struct stock_world_renderer_gpu_entity_t
	{
		mat4x3_t model		   = mat4x3_t::identity;
		mat3x3_t normal_matrix = mat3x3_t::identity;
		vec4f_t	 position	   = vec4f_t::zero;
		vec4f_t	 forward	   = vec4f_t::zero;
	};
	static_assert(sizeof(stock_world_renderer_gpu_entity_t) == 116);
	static_assert(offsetof(stock_world_renderer_gpu_entity_t, model) == 0);
	static_assert(offsetof(stock_world_renderer_gpu_entity_t, normal_matrix) == 48);
	static_assert(offsetof(stock_world_renderer_gpu_entity_t, position) == 84);
	static_assert(offsetof(stock_world_renderer_gpu_entity_t, forward) == 100);
}
