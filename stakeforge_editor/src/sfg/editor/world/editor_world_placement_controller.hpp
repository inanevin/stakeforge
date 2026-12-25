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

#include "editor/editor_exports.hpp"

#include <sfg/core/math/aabb.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>
#include <sfg/core/math/quat.hpp>

namespace sfg
{
	class editor_world_edit_context_t;
	class world_t;
	class world_debug_draw_t;
	struct editor_world_surface_hit_t;
	struct physics_raycast_t;

	/// <summary>Contact point and orientation shared by the viewport preview and spawn commands.</summary>
	struct SFG_EDITOR_API editor_placement_t
	{
		vec3f_t position = vec3f_t::zero;
		vec3f_t normal	 = vec3f_t::up;
		quat_t	rotation = quat_t::identity;

		/// <summary>Offsets the pivot so the rotated bounds touch the hit plane.</summary>
		vec3f_t resting_position(const aabb_t& bounds) const;

		/// <summary>Applies this placement to a new entity tree, preserving its authored root rotation.</summary>
		void apply(world_t& world, entity_id_t root) const;

		/// <summary>Projects a pointer ray onto this locked drawing plane and snaps in plane coordinates.</summary>
		bool project(const physics_raycast_t& ray, f32 step, vec3f_t& point) const;
	};

	/// <summary>Snapshot of the placement controls at the time of a surface request.</summary>
	struct editor_placement_settings_t
	{
		f32	 angle	 = 0.0f;
		f32	 step	 = 0.0f;
		bool surface = false;
	};

	class SFG_EDITOR_API editor_world_placement_controller_t final
	{
	public:
		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void toggle_alignment();
		void rotate(f32 delta, const editor_world_edit_context_t& context);
		void reset_angle();
		void preview_asset(sid_t guid);
		void draw(world_debug_draw_t& draw, const editor_placement_t& placement) const;

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Captures the angle, alignment and current translation snap including the Ctrl override.</summary>
		editor_placement_settings_t settings(const editor_world_edit_context_t& context) const;
		/// <summary>Builds a stable placement basis and snaps the point without moving it off the hit plane.</summary>
		static editor_placement_t resolve(const editor_world_surface_hit_t& hit, const editor_placement_settings_t& settings);

		inline bool has_asset() const
		{
			return _asset != NULL_SID;
		}

	private:
		aabb_t _bounds	   = {};
		sid_t  _asset	   = NULL_SID;
		f32	   _angle	   = 0.0f;
		f32	   _wheel	   = 0.0f;
		bool   _surface	   = false;
		bool   _has_bounds = false;
	};
}
