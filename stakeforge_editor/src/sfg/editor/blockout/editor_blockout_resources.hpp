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

#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	struct editor_blockout_recipe_t
	{
		component_blockout_brush_t brush	 = {};
		mat4x3_t				   matrix	 = mat4x3_t::identity;
		resource_handle_t		   mesh		 = NULL_RESOURCE_HANDLE;
		resource_handle_t		   collision = NULL_RESOURCE_HANDLE;

		bool read(const nlohmann::json& component, const nlohmann::json& entities, hash_map_t<entity_guid_t, mat4x3_t>& matrices);
	};

	class SFG_EDITOR_API editor_blockout_resources_t final
	{
	public:
		editor_blockout_resources_t() = delete;

		/// <summary>Builds missing blockout mesh and collision binaries from a parsed world or prefab. Existing binaries are left untouched.</summary>
		static bool ensure_cached(sid_t descriptor, const nlohmann::json& source, const char* cache_dir);
	};
}
