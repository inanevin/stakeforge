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

#include "editor/commands/editor_commands_sequence.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		chunk_handle32_t serialize_sequence_def(editor_command_system_t& system, const sequence_def_t& sequence)
		{
			nlohmann::json json = nlohmann::json::object();

			if (!reflection_registry_t::get().type_to_json(type_id_t<sequence_def_t>::value, const_cast<sequence_def_t*>(&sequence), nullptr, json))
				return {};

			json["schema"] = "sfg.schema.sequence";

			const string_t		   text	  = json.dump();
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(text.size(), alignof(char));
			SFG_MEMCPY(system.get_aux_data().get<char>(handle), text.data(), text.size());
			return handle;
		}

		bool apply_edit(editor_command_system_t& system, editor_command_t& command, bool undo)
		{
			const editor_command_sequence_edit_payload_t& payload	  = system.get_payload_as<editor_command_sequence_edit_payload_t>(command);
			const chunk_handle32_t						  json_handle = undo ? payload.previous_json : payload.post_json;
			const editor_sequence_binding_t*			  bindings	  = nullptr;
			world_t*									  world		  = nullptr;
			frame_vector_t<entity_id_t>					  entities	  = {};

			if (payload.binding_count != 0)
			{
				world	 = &editor_world_controller_t::get().get_editor_world(command.world)->get_world();
				bindings = system.get_aux_data().get<editor_sequence_binding_t>(payload.bindings);
				entities.reserve(payload.binding_count);

				for (u32 i = 0; i < payload.binding_count; ++i)
				{
					const entity_id_t id = world->find_by_guid(bindings[i].player);

					if (id == NULL_ENTITY_ID)
						return false;

					const component_sequence_player_t* player = world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(id);

					if (player == nullptr || player->sequence != payload.sequence_id)
						return false;

					entities.push_back(id);
				}
			}

			if (json_handle)
			{
				const char*	   text = system.get_aux_data().get<char>(json_handle);
				const string_t source(text, json_handle.size);

				if (!editor_asset_manager_t::get().get_operations().save_embedded_sources({.data = &payload.sequence_id, .size = 1}, {.data = &source, .size = 1}))
					return false;
			}

			if (bindings != nullptr)
			{
				for (u32 i = 0; i < payload.binding_count; ++i)
				{
					const u32						 index	 = undo ? payload.binding_count - 1 - i : i;
					const editor_sequence_binding_t& change	 = bindings[index];
					component_sequence_player_t&	 player	 = world->get_component_table<component_sequence_player_t>().get_as<component_sequence_player_t>(entities[index]);
					const bool						 applied = player.bind(change.slot, undo ? change.previous : change.target);
					SFG_ASSERT(applied);
					world->get_sequence_controller().invalidate_bindings(entities[index]);
				}

				editor_world_controller_t::get().mark_world_dirty(command.world);
			}

			return true;
		}

		bool sequence_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			return apply_edit(system, command, true);
		}

		bool sequence_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			return apply_edit(system, command, false);
		}

		bool sequence_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_sequence_edit_payload_t& payload = system.get_payload_as<editor_command_sequence_edit_payload_t>(command);

			if (payload.previous_json)
			{
				system.get_aux_data().free(payload.previous_json);
				system.get_aux_data().free(payload.post_json);
			}

			if (payload.bindings)
				system.get_aux_data().free(payload.bindings);

			payload = {};
			return true;
		}
	}

	bool editor_command_sequence_edit_t::edit(sid_t sequence_id, const sequence_def_t& previous, const sequence_def_t& post, const char* debug_name, editor_world_handle_t world_handle, span_t<const editor_sequence_binding_t> bindings)
	{
		if (sequence_id == NULL_SID)
			return false;

		const bool								  changed = previous != post;
		frame_vector_t<editor_sequence_binding_t> changes = {};
		size_t									  matched = 0;

		if (previous.slots != post.slots || bindings.size != 0)
		{
			if (world_handle.is_null())
				world_handle = editor_world_controller_t::get().get_main_world_handle();

			if (!world_handle.is_null())
			{
				world_t&						world  = editor_world_controller_t::get().get_editor_world(world_handle)->get_world();
				const ecs_component_table_ref_t refs[] = {world.get_component_table<component_sequence_player_t>().ref()};

				for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
				{
					const component_sequence_player_t& player = row.get<component_sequence_player_t>();

					if (player.sequence != sequence_id)
						continue;

					const entity_guid_t guid  = world.get_entity_guid(row.id);
					size_t				count = player.bindings.size();

					for (const sequence_slot_binding_t& binding : player.bindings)
					{
						const auto it = std::find_if(post.slots.begin(), post.slots.end(), [&](const sequence_slot_t& slot) { return !slot.bind_to_self && slot.slot_id == binding.slot_id; });

						if (it == post.slots.end())
						{
							changes.push_back({.player = guid, .slot = binding.slot_id, .previous = binding.target_entity});
							--count;
						}
					}

					for (editor_sequence_binding_t change : bindings)
					{
						if (change.player != guid)
							continue;

						const auto it = std::find_if(post.slots.begin(), post.slots.end(), [&](const sequence_slot_t& slot) { return !slot.bind_to_self && slot.slot_id == change.slot; });

						if (it == post.slots.end())
							return false;

						++matched;
						change.previous = player.get_binding(change.slot);

						if (change.previous == change.target)
							continue;

						if (change.previous == NULL_ENTITY_GUID && ++count > SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
							return false;

						changes.push_back(change);
					}
				}
			}
		}

		if (matched != bindings.size)
			return false;

		if (!changed && changes.empty())
			return true;

		editor_command_system_t& system		   = editor_command_system_t::get();
		const chunk_handle32_t	 previous_json = changed ? serialize_sequence_def(system, previous) : chunk_handle32_t{};
		const chunk_handle32_t	 post_json	   = changed ? serialize_sequence_def(system, post) : chunk_handle32_t{};

		if (changed && (previous_json.size == 0 || post_json.size == 0))
		{
			if (previous_json.size != 0)
				system.get_aux_data().free(previous_json);

			if (post_json.size != 0)
				system.get_aux_data().free(post_json);

			SFG_ERR("failed to serialize sequence edit payload for {0}", sequence_id);
			return false;
		}

		chunk_handle32_t binding_data = {};

		if (!changes.empty())
		{
			binding_data = system.get_aux_data().allocate<editor_sequence_binding_t>(changes.size());
			SFG_MEMCPY(system.get_aux_data().get<editor_sequence_binding_t>(binding_data), changes.data(), sizeof(editor_sequence_binding_t) * changes.size());
		}

		const editor_command_sequence_edit_payload_t payload{
			.sequence_id   = sequence_id,
			.bindings	   = binding_data,
			.binding_count = static_cast<u32>(changes.size()),
			.previous_json = previous_json,
			.post_json	   = post_json,
		};

		const editor_command_issue_desc_t desc{
			.undo		= sequence_edit_undo,
			.redo		= sequence_edit_redo,
			.cleanup	= sequence_edit_cleanup,
			.debug_name = debug_name != nullptr ? debug_name : "Sequence Edit",
			.type		= editor_command_type_e::sequence_edit,
			.world		= changes.empty() ? editor_world_handle_t{} : world_handle,
			.notify		= true,
		};

		const editor_command_handle_t handle = system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue sequence edit command");
			return false;
		}

		return true;
	}
}
