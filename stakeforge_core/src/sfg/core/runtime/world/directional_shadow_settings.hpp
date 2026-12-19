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

namespace sfg
{
	/// <summary>PCF filtering kernel applied when sampling directional shadow maps.</summary>
	enum class shadow_filter_e : u8
	{
		single_sample = 0,
		pcf_3x3		  = 1,
		pcf_5x5		  = 2,
		pcf_7x7		  = 3,
	};

	/// <summary>Cascaded shadow map (CSM) split distribution, blend, and filtering settings for a directional light.</summary>
	struct directional_shadow_settings_t
	{
		static inline constexpr u8 MAX_CASCADES = 8;

		f32 shadow_distance = 200.0f;

		/// <summary>Normalized split fractions in (0, 1) used when <see cref="use_logarithmic_distribution"/> is false.</summary>
		f32 manual_cascade_splits[MAX_CASCADES - 1] = {0.05f, 0.1f, 0.2f, 0.35f, 0.5f, 0.7f, 0.85f};

		/// <summary>Practical split blend factor in [0, 1] interpolating between linear (0) and logarithmic (1) cascade spacing.</summary>
		f32 cascade_split_lambda = 0.65f;

		f32				cascade_blend_fraction		 = 0.1f;
		shadow_filter_e filter						 = shadow_filter_e::pcf_3x3;
		u8				cascade_count				 = 4;
		bool			use_logarithmic_distribution = true;
	};
}
