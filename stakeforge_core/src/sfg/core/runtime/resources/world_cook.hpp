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

		/// <summary>Binary wire format version written and expected by packaged worlds and play snapshots.</summary>
		static constexpr u32 WIRE_VERSION = 10;

		/// <summary>Serializes all serializable entity hierarchies of <paramref name="world"/> to binary <paramref name="out_stream"/>.</summary>
		static bool world_to_stream(const world_t& world, ostream_t& out_stream);

		/// <summary>Serializes all serializable entity hierarchies of <paramref name="world"/> into JSON <paramref name="out_json"/>.</summary>
		static bool world_to_json(const world_t& world, nlohmann::json& out_json);

		/// <summary>Populates <paramref name="world"/> from a world JSON document produced by <see cref="world_to_json"/>.</summary>
		static bool world_from_json(world_t& world, const nlohmann::json& in_json);

		/// <summary>Restores a binary world and acquires its resources after all roots have loaded.</summary>
		static bool world_from_stream(world_t& world, istream_t& in_stream);

		/// <summary>Compiles an authored world directly into the game stream without instantiating the scene.</summary>
		static bool world_json_to_stream(const nlohmann::json& source, ostream_t& out_stream);

		/// <summary>Compiles a prefab with local entity references into a resource payload.</summary>
		static bool prefab_json_to_stream(const nlohmann::json& source, ostream_t& out_stream);

		/// <summary>Deserializes an entity subtree from binary <paramref name="in_stream"/> into <paramref name="world"/>.</summary>
		/// <param name="generate_new_guids">If <c>true</c>, assigns fresh entity GUIDs to avoid collisions with existing entities.</param>
		/// <returns>Root entity ID, or <see cref="NULL_ENTITY_ID"/> on failure.</returns>
		static entity_id_t entity_from_stream(world_t& world, istream_t& in_stream, bool generate_new_guids);

		/// <summary>Deserializes an entity subtree from JSON <paramref name="in_json"/> into <paramref name="world"/>.</summary>
		/// <returns>Root entity ID, or <see cref="NULL_ENTITY_ID"/> on failure.</returns>
		static entity_id_t entity_from_json(world_t& world, const nlohmann::json& in_json);

		/// <summary>Captures a component for an editor command, preserving links to the owner's prefab children.</summary>
		static bool component_to_stream(const world_t& world, entity_id_t owner, sid_t type, const void* data, ostream_t& stream);

		/// <summary>Restores a component into initialized storage, resolving local references against the current instance.</summary>
		static bool component_from_stream(const world_t& world, entity_id_t owner, sid_t type, void* data, istream_t& stream);

		/// <summary>Instantiates a loaded prefab asset <paramref name="prefab_handle"/> into <paramref name="world"/>.</summary>
		/// <param name="root_guid">Optional instance root GUID. Children always receive fresh GUIDs.</param>
		/// <returns>Root spawned entity ID, or <see cref="NULL_ENTITY_ID"/> if the prefab could not be spawned.</returns>
		static entity_id_t spawn_prefab(world_t& world, resource_handle_t prefab_handle, entity_guid_t root_guid = NULL_ENTITY_GUID);

		/// <summary>Rebuilds linked instances from the current prefab while keeping each root, its name, placement and parent.</summary>
		/// <param name="changed">True if any instance was rebuilt.</param>
		/// <returns>False if the template is unavailable, invalid or exceeds world capacity.</returns>
		static bool reload_prefab_instances(world_t& world, resource_handle_t prefab_handle, bool& changed);

		/// <summary>Checks that linking this subtree would leave no outside references to private children.</summary>
		/// <param name="out_error">Optional static diagnostic for the editor. Null on success.</param>
		static bool can_make_prefab_chain(const world_t& world, entity_id_t entity, const char** out_error = nullptr);

		/// <summary>Tags <paramref name="entity"/> and its hierarchy as an instance linked to <paramref name="prefab_handle"/>.</summary>
		static void make_prefab_chain(world_t& world, entity_id_t entity, resource_handle_t prefab_handle);

		/// <summary>Unlinks <paramref name="entity"/> and its descendants from their source prefab asset while keeping the entities in <paramref name="world"/>.</summary>
		static void break_prefab_chain(world_t& world, entity_id_t entity);

		/// <summary>Serializes <paramref name="entity"/> and its descendants into binary <paramref name="out_stream"/>.</summary>
		static bool entity_to_stream(const world_t& world, entity_id_t entity, ostream_t& out_stream);

		/// <summary>Serializes <paramref name="entity"/> and its descendants into standalone prefab JSON <paramref name="out_json"/>.</summary>
		static bool entity_to_prefab_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json);

		/// <summary>Writes a subtree with world GUIDs and linked prefab roots.</summary>
		static bool entity_to_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json);

		/// <summary>Writes a standalone prefab payload with hierarchy-local IDs.</summary>
		static bool entity_to_prefab_stream(const world_t& world, entity_id_t entity, ostream_t& out_stream);
	};
}
