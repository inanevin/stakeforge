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

#include "editor/assets/editor_asset_dependencies.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/resource_handle.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	class editor_world_edit_context_t;
	class world_t;
	struct mesh_def_t;
	struct physics_collision_mesh_def_t;

	struct blockout_bake_result_t
	{
		string_t	mesh_relative_path		= {};
		string_t	collision_relative_path = {};
		sid_t		mesh_asset_guid			= NULL_SID;
		sid_t		collision_asset_guid	= NULL_SID;
		entity_id_t target_entity			= NULL_ENTITY_ID;
	};

	class SFG_EDITOR_API editor_blockout_controller_t final
	{
	public:
		editor_blockout_controller_t()												 = default;
		~editor_blockout_controller_t()												 = default;
		editor_blockout_controller_t(const editor_blockout_controller_t&)			 = delete;
		editor_blockout_controller_t& operator=(const editor_blockout_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init();
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void		sync(world_t& world, bool interactive_drag = false, const editor_world_edit_context_t* edit_context = nullptr);
		static bool cook_world_to_cache(world_t& world, const char* cache_dir);
		static bool cook_world_json_to_cache(const nlohmann::json& world_json, const char* cache_dir, vector_t<editor_asset_dependency_t>& out_dependencies);
		static bool cook_entity_group_json_to_cache(const nlohmann::json& entity_group_json, const char* cache_dir, vector_t<editor_asset_dependency_t>& out_dependencies);
		static bool bake_entity_to_static_mesh(editor_world_handle_t world_handle, entity_id_t entity, blockout_bake_result_t* out_result = nullptr);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		static bool evaluate_entity_defs(const world_t& world, entity_id_t entity, bool optimize_mesh, mesh_def_t& out_mesh_def, physics_collision_mesh_def_t* out_collision_def, bool& out_has_collision);

	private:
		struct tracked_entity_t
		{
			resource_handle_t mesh_guid		 = NULL_RESOURCE_HANDLE;
			resource_handle_t collision_guid = NULL_RESOURCE_HANDLE;
			u32				  seen_frame	 = 0;
		};

		void acquire_runtime_mesh(resource_handle_t guid, const mesh_def_t& mesh_def);
		void release_runtime_mesh(resource_handle_t guid);
		void acquire_runtime_collision(resource_handle_t guid, const physics_collision_mesh_def_t& collision_def);
		void release_runtime_collision(resource_handle_t guid);

	private:
		hash_map_t<entity_id_t, tracked_entity_t> _tracked_entities		  = {};
		hash_map_t<resource_handle_t, u32>		  _runtime_mesh_refs	  = {};
		hash_map_t<resource_handle_t, u32>		  _runtime_collision_refs = {};
		u32										  _sync_frame			  = 0;
	};
}
