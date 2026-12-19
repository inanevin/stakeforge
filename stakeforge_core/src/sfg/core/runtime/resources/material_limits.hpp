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

#include "core/common/size_definitions.hpp"
#include "core/common/type_id.hpp"

namespace sfg
{
	/// <summary>Maximum number of typed shader parameters supported per material.</summary>
	static inline constexpr u32 SFG_MATERIAL_MAX_PARAMS = 16;

	/// <summary>Maximum number of texture and sampler bindings supported per material.</summary>
	static inline constexpr u32 SFG_MATERIAL_MAX_TEXTURES = 8;

	/// <summary>Upper bound in bytes on the packed GPU constant-buffer payload for a single material.</summary>
	static inline constexpr u32 SFG_MATERIAL_MAX_PARAMETER_DATA_SIZE = SFG_MATERIAL_MAX_PARAMS * sizeof(f32) * 4;

	/// <summary>
	/// Surface blending mode controlling whether a material renders in the deferred opaque pass or the sorted forward pass.
	/// </summary>
	enum class material_blend_mode_e : u8
	{
		opaque,
		alpha,
		premultiplied_alpha,
		additive,
	};

	SFG_DEFINE_TYPE_ID(material_blend_mode_e);
}
