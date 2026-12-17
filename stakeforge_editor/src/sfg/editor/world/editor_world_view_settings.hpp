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

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/common/type_id.hpp>

namespace sfg
{
	struct editor_world_view_settings_t
	{
		static constexpr f32 CAMERA_SPEED_DEFAULT = 12.0f;
		static constexpr f32 CAMERA_SPEED_MIN	  = 0.1f;
		static constexpr f32 CAMERA_SPEED_MAX	  = 100.0f;

		f32	 grid_scale			   = 1.0f;
		f32	 snap_translate		   = 0.5f;
		f32	 snap_rotate		   = 15.0f;
		f32	 snap_scale			   = 10.0f;
		f32	 camera_speed		   = CAMERA_SPEED_DEFAULT;
		f32	 camera_pan_multiplier = 1.0f;
		f32	 camera_wheel_speed	   = 1.0f;
		bool snapping_enabled	   = false;
		bool grid_enabled		   = false;
		bool aabb_enabled		   = false;
		bool physics_debug_enabled = false;
		bool perf_metrics_enabled  = false;

		bool operator==(const editor_world_view_settings_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(editor_world_view_settings_t);

	struct editor_world_view_settings_reflection_t
	{
		editor_world_view_settings_reflection_t();
	};

}
