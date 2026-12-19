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

#include "ecs_defs.hpp"
#include "core/math/color.hpp"

namespace sfg
{
	/// <summary>Per-world global illumination ray-marching, intensity, and fallback ambient/probe parameters.</summary>
	struct world_gi_settings_t
	{
		/// <summary>Optional GUID of a reflection probe entity used as the distant environment map fallback for GI rays.</summary>
		entity_guid_t environment_probe = NULL_ENTITY_GUID;

		color_t ambient_color				 = color_t::white;
		f32		diffuse_intensity			 = 1.0f;
		f32		specular_intensity			 = 1.0f;
		f32		environment_map_intensity	 = 1.0f;
		f32		probe_contribution			 = 1.0f;
		f32		max_ray_distance			 = 100.0f;
		f32		diffuse_ray_pushoff			 = 0.5f;
		f32		specular_ray_pushoff		 = 0.5f;
		f32		specular_roughness_threshold = 0.9f;
		bool	use_separate_ambient		 = false;
		bool	enabled						 = false;
	};
}
