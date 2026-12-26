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

#include "core/data/string.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec3f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	class istream_t;
	class ostream_t;

	/// <summary>
	/// [Engine Internal] Serialized entity metadata header written at the start of each cooked world or prefab entity record.
	/// </summary>
	struct SFG_API world_cook_entity_header_t
	{
		/// <summary>Serialized header size excluding the variable-length name bytes.</summary>
		static constexpr size_t MIN_WIRE_SIZE = 2 * sizeof(entity_guid_t) + sizeof(u32) + 10 * sizeof(f32) + sizeof(resource_handle_t);

		/// <summary>World GUID or one-based hierarchy-local ID for a standalone prefab.</summary>
		entity_guid_t	  guid		  = NULL_ENTITY_GUID;
		entity_guid_t	  parent_guid = NULL_ENTITY_GUID;
		string_t		  name		  = {};
		vec3f_t			  local_pos	  = vec3f_t::zero;
		quat_t			  local_rot	  = {};
		vec3f_t			  local_scale = vec3f_t::one;
		resource_handle_t prefab	  = NULL_RESOURCE_HANDLE;

		/// <summary>[Engine Internal] Writes this entity header to binary <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this entity header from binary <paramref name="stream"/>.</summary>
		bool deserialize(istream_t& stream);
	};

	/// <summary>[Engine Internal] Serializes <paramref name="header"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const world_cook_entity_header_t& header);

	/// <summary>[Engine Internal] Deserializes <paramref name="header"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, world_cook_entity_header_t& header);
}
