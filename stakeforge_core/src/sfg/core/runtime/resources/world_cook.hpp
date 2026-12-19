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

#include "core/data/frame_vector.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	class istream_t;
	class ostream_t;
	class world_t;

	/// <summary>
	/// Binary and JSON serialization, deserialization, and prefab instantiation helpers for <see cref="world_t"/> and entity hierarchies.
	/// </summary>
	class SFG_API world_cooker_t final
	{
	public:
		world_cooker_t() = delete;

		/// <summary>Binary wire format version written and expected by world and entity streams.</summary>
		static constexpr u32 WIRE_VERSION = 8;

		/// <summary>Serializes all serializable entities and settings of <paramref name="world"/> to binary <paramref name="out_stream"/>.</summary>
		static void world_to_stream(const world_t& world, ostream_t& out_stream);

		/// <summary>Serializes all serializable entities and settings of <paramref name="world"/> into JSON <paramref name="out_json"/>.</summary>
		static bool world_to_json(const world_t& world, nlohmann::json& out_json);

		/// <summary>Populates <paramref name="world"/> from a world JSON document produced by <see cref="world_to_json"/>.</summary>
		static bool world_from_json(world_t& world, const nlohmann::json& in_json);

		/// <summary>Deserializes an entity subtree from binary <paramref name="in_stream"/> into <paramref name="world"/>.</summary>
		/// <param name="generate_new_guids">If <c>true</c>, assigns fresh entity GUIDs to avoid collisions with existing entities.</param>
		/// <returns>Root entity ID, or <see cref="NULL_ENTITY_ID"/> on failure.</returns>
		static entity_id_t entity_from_stream(world_t& world, istream_t& in_stream, bool generate_new_guids);

		/// <summary>Deserializes an entity subtree from JSON <paramref name="in_json"/> into <paramref name="world"/>.</summary>
		/// <returns>Root entity ID, or <see cref="NULL_ENTITY_ID"/> on failure.</returns>
		static entity_id_t entity_from_json(world_t& world, const nlohmann::json& in_json);

		/// <summary>Instantiates a loaded prefab asset <paramref name="prefab_handle"/> into <paramref name="world"/>.</summary>
		/// <param name="reserved_guids">Optional pre-allocated GUIDs to assign deterministically to spawned entities (empty to generate fresh GUIDs).</param>
		/// <returns>Root spawned entity ID, or <see cref="NULL_ENTITY_ID"/> if the prefab could not be spawned.</returns>
		static entity_id_t spawn_prefab(world_t& world, resource_handle_t prefab_handle, const vector_t<entity_guid_t>& reserved_guids);

		/// <summary>Tags <paramref name="entity"/> and its hierarchy as an instance linked to <paramref name="prefab_handle"/>.</summary>
		static void make_prefab_chain(world_t& world, entity_id_t entity, resource_handle_t prefab_handle);

		/// <summary>Unlinks <paramref name="entity"/> and its descendants from their source prefab asset while keeping the entities in <paramref name="world"/>.</summary>
		static void break_prefab_chain(world_t& world, entity_id_t entity);

		/// <summary>Serializes <paramref name="entity"/> and its descendants into binary <paramref name="out_stream"/>.</summary>
		static void entity_to_stream(const world_t& world, entity_id_t entity, ostream_t& out_stream);

		/// <summary>Serializes <paramref name="entity"/> and its descendants into standalone prefab JSON <paramref name="out_json"/>.</summary>
		static bool entity_to_prefab_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json);

	private:
		static bool entity_into_world_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json);
	};
}
