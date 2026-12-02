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
#include "core/gfx/common/descriptions.hpp"

namespace sfg
{
	enum gpu_constant_e : u8
	{
		constant_global0 = 0,
		constant_rp0,
		constant_rp1,
		constant_rp2,
		constant_rp3,
		constant_rp4,
		constant_rp5,
		constant_rp6,
		constant_max,
	};

	class SFG_API gfx_util_t
	{
	public:
		static gfx_handle_t	  create_bind_layout_global(bool is_compute);
		static sampler_desc_t get_sampler_desc_linear();
		static sampler_desc_t get_sampler_desc_nearest();
		static sampler_desc_t get_sampler_desc_nearest_repeat();
		static sampler_desc_t get_sampler_desc_shadow_2d();
		static sampler_desc_t get_sampler_desc_shadow_cube();
	};
}
