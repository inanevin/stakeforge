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
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	/// <summary>Camera cut or blend. A null endpoint selects the highest priority gameplay camera.</summary>
	struct camera_override_t
	{
		entity_id_t from_camera = NULL_ENTITY_ID;
		entity_id_t to_camera	= NULL_ENTITY_ID;
		f32			alpha		= 1.0f;
		f32			prev_alpha	= 1.0f;
		bool		active		= false;
	};

	/// <summary>Camera layers in increasing order of precedence.</summary>
	struct world_camera_state_t
	{
		camera_override_t gameplay = {};
		entity_id_t		  viewport = NULL_ENTITY_ID;
		camera_override_t preview  = {};
		bool			  pilot	   = false;
	};

	class world_t;
	struct world_renderer_camera_t;

	/// <summary>
	/// Static helper queries and per-tick synchronization routines operating on a <see cref="world_t"/>.
	/// </summary>
	class SFG_API world_util_t final
	{
	public:
		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		world_util_t() = delete;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Advances <see cref="component_destroyer_t"/> countdowns and destroys expired entities.</summary>
		static void sync_destroyers(world_t& world, f32 dt);

		/// <summary>[Engine Internal] Synchronizes runtime sprite renderer data with <see cref="component_sprite_renderer_t"/> state.</summary>
		static void sync_sprite_renderers(world_t& world);

		/// <summary>[Engine Internal] Updates reflection probe capture schedules and dirty flags for the current tick.</summary>
		static void sync_reflection_probes(world_t& world, u64 tick_count);

		/// <summary>Returns the entity ID of the currently active camera in <paramref name="world"/>, or <see cref="NULL_ENTITY_ID"/> if none is active.</summary>
		static entity_id_t get_active_camera(const world_t& world);

		/// <summary>[Engine Internal] Computes the active camera view in <paramref name="world"/> (including any active camera blend) and optionally returns the primary camera, blend state, and post-processing source.</summary>
		static bool get_active_camera_view(const world_t& world, world_renderer_camera_t& out_view, entity_id_t* out_camera_entity = nullptr, bool* out_blending = nullptr, entity_id_t* out_post_process = nullptr);

		/// <summary>[Engine Internal] Recomputes world-space <see cref="component_system_aabb_t"/> bounds for renderable entities.</summary>
		static void sync_aabbs(world_t& world);
	};
}
