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
#include "core/common/type_id.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/runtime/physics/physics_project_settings.hpp"
#include "core/runtime/project/rendering_project_settings.hpp"

namespace sfg
{
	/// <summary>Hard upper limit on simultaneous realtime shadow views allocated by the engine.</summary>
#define ENGINE_SHADOW_VIEW_MAX 64

	/// <summary>Project-wide budgets, resolution bounds, and culling distances for realtime local-light shadows.</summary>
	struct engine_shadow_settings_t
	{
		/// <summary>Camera distance (world units) beyond which point, spot, and area light shadows are culled.</summary>
		f32 shadow_distance = 200.0f;

		/// <summary>Distance (world units) over which realtime shadows smoothly fade out.</summary>
		f32 shadow_fade_distance = 30.0f;

		/// <summary>VRAM budget in megabytes (1 MB = 1024 x 1024 bytes; each depth texel uses 4 bytes) for visible realtime shadow views.</summary>
		u32 memory_budget_mb = 64;

		u16 min_resolution = 256;
		u16 max_resolution = 2048;
		u16 max_views	   = 48;

		bool operator==(const engine_shadow_settings_t&) const = default;
	};

	/// <summary>Reflected project-wide configuration covering simulation tick rates, physics, tags, shadows, and rendering.</summary>
	struct SFG_API project_settings_t
	{
		physics_project_settings_t	 physics   = {};
		vector_t<string_t>			 tags	   = {};
		engine_shadow_settings_t	 shadows   = {};
		rendering_project_settings_t rendering = {};

		/// <summary>Fixed gameplay logic tick rate in Hz (clamped to [15, 240] by <see cref="normalize"/>).</summary>
		u32 world_tick_rate = 60;

		/// <summary>Fixed physics simulation rate in Hz (clamped to [30, 240] by <see cref="normalize"/>).</summary>
		u32 world_physics_rate = 60;

		/// <summary>Maximum fixed simulation substeps executed per rendered frame (clamped to [1, 8] by <see cref="normalize"/>).</summary>
		u32 max_sim_steps = 4;

		/// <summary>Clamps all fields to valid runtime ranges and normalizes nested physics settings (using <paramref name="previous"/> to preserve layer-matrix edits when provided).</summary>
		void normalize(const project_settings_t* previous = nullptr);

		bool operator==(const project_settings_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(engine_shadow_settings_t);
	SFG_DEFINE_TYPE_ID(gi_resolution_e);
	SFG_DEFINE_TYPE_ID(brixelizer_gi_settings_t);
	SFG_DEFINE_TYPE_ID(rendering_project_settings_t);
	SFG_DEFINE_TYPE_ID(project_settings_t);

	/// <summary>[Engine Internal] Static reflection registrar for project settings types.</summary>
	struct project_settings_reflection_t
	{
		project_settings_reflection_t();
	};

}
