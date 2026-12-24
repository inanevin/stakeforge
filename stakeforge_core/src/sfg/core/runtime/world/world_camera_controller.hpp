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
#include "core/memory/dynamic_gen_pool.hpp"
#include "core/runtime/world/world_camera_types.hpp"

namespace sfg
{
	class world_t;
	struct world_renderer_camera_t;

	/// <summary>Resolves world camera requests against live ECS components on demand.</summary>
	class SFG_API world_camera_controller_t final
	{
	public:
		world_camera_controller_t()											   = default;
		~world_camera_controller_t()										   = default;
		world_camera_controller_t(const world_camera_controller_t&)			   = delete;
		world_camera_controller_t& operator=(const world_camera_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Attaches the controller to its world and reserves override storage.</summary>
		void init(world_t& world);

		/// <summary>[Engine Internal] Releases all storage on world shutdown.</summary>
		void uninit();

		/// <summary>[Engine Internal] Invalidates all handles on world reset.</summary>
		void clear();

		/// <summary>[Engine Internal] Deactivates requests referencing an entity before its ID can be reused.</summary>
		void destroy_entity(entity_id_t entity);

		// -----------------------------------------------------------------------------
		// overrides
		// -----------------------------------------------------------------------------

		/// <summary>Reserves an inactive request. The caller owns the handle until destruction or world reset.</summary>
		camera_override_handle_t create_override();

		/// <summary>Releases a live request and invalidates its handle.</summary>
		void destroy_override(camera_override_handle_t handle);

		/// <summary>Replaces a live request. Use mode none to relinquish control while retaining the handle.</summary>
		void set_override(camera_override_handle_t handle, const camera_override_t& value);

		/// <summary>Returns the last request. The reference is valid until the next pool mutation.</summary>
		inline const camera_override_t& get_override(camera_override_handle_t handle) const
		{
			return _overrides.get(handle);
		}

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Queries enabled automatic cameras for the highest priority number, or returns NULL_ENTITY_ID.</summary>
		entity_id_t get_default_camera() const;

		/// <summary>Returns the selected entity without constructing a view. Blends switch at 50 percent.</summary>
		entity_id_t get_active_camera() const;

		/// <summary>Resolves the view from registered requests or the default camera. Returns false if no camera is available.</summary>
		bool resolve_view(world_renderer_camera_t& out_view) const;

		/// <summary>Bypasses registered requests for this view only. Falls back to the default camera.</summary>
		bool resolve_view(const camera_override_t& request, world_renderer_camera_t& out_view) const;

	private:
		bool			  is_valid_camera(entity_id_t entity) const;
		camera_override_t select_camera(const camera_override_t* request) const;
		bool			  build_view(const camera_override_t& selected, world_renderer_camera_t& out_view) const;

	private:
		dynamic_gen_pool_t<camera_override_t, u32, camera_override_tag_t> _overrides = {};
		world_t*														  _world	 = nullptr;
	};
}
