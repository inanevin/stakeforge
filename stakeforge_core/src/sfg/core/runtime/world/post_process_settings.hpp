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

#include "core/common/type_id.hpp"
#include "core/common/size_definitions.hpp"

namespace sfg
{
	/// <summary>HDR-to-LDR tonemapping operator applied in the post-process finalize pass.</summary>
	enum class tonemap_mode_e : u8
	{
		none,
		reinhard,
		aces_2,
		amd_lpm,
	};
	SFG_DEFINE_TYPE_ID(tonemap_mode_e);

	/// <summary>Selects manual fixed EV exposure or histogram-driven automatic eye adaptation.</summary>
	enum class exposure_mode_e : u8
	{
		fixed,
		automatic,
	};
	SFG_DEFINE_TYPE_ID(exposure_mode_e);

	/// <summary>Histogram bounds, adaptation speeds, and key value for automatic exposure.</summary>
	struct post_process_auto_exposure_t
	{
		f32 min_ev			= -8.0f;
		f32 max_ev			= 8.0f;
		f32 low_percentile	= 0.1f;
		f32 high_percentile = 0.9f;
		f32 brighten_speed	= 1.0f;
		f32 darken_speed	= 3.0f;
		f32 middle_gray		= 0.18f;
	};
	SFG_DEFINE_TYPE_ID(post_process_auto_exposure_t);

	/// <summary>AMD FidelityFX Luma Preserving Mapper (LPM) tonemapper parameters.</summary>
	struct post_process_lpm_t
	{
		f32 hdr_max	   = 16.0f;
		f32 exposure   = 4.0f;
		f32 contrast   = 0.3f;
		f32 shoulder   = 1.0f;
		f32 saturation = 0.0f;
		f32 crosstalk  = 0.04f;
	};
	SFG_DEFINE_TYPE_ID(post_process_lpm_t);
}
