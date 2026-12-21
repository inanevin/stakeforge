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

		bool apply_sequence_json(editor_command_system_t& system, sid_t sequence_id, chunk_handle32_t json_handle)
		{
			const char* text   = system.get_aux_data().get<char>(json_handle);
			string_t	source = string_t(text, json_handle.size);
			return editor_asset_manager_t::get().get_operations().save_embedded_sources({.data = &sequence_id, .size = 1}, {.data = &source, .size = 1});
		}

		bool sequence_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_sequence_edit_payload_t& payload = system.get_payload_as<editor_command_sequence_edit_payload_t>(command);
			return apply_sequence_json(system, payload.sequence_id, payload.previous_json);
		}

		bool sequence_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_sequence_edit_payload_t& payload = system.get_payload_as<editor_command_sequence_edit_payload_t>(command);
			return apply_sequence_json(system, payload.sequence_id, payload.post_json);
		}

		bool sequence_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_sequence_edit_payload_t& payload = system.get_payload_as<editor_command_sequence_edit_payload_t>(command);
			system.get_aux_data().free(payload.previous_json);
			system.get_aux_data().free(payload.post_json);
			payload = {};
			return true;
		}
	}

	bool editor_command_sequence_edit_t::edit(sid_t sequence_id, const sequence_def_t& previous, const sequence_def_t& post, const char* debug_name)
	{
		if (sequence_id == NULL_SID)
			return false;

		if (previous == post)
			return true;

		editor_command_system_t& system		   = editor_command_system_t::get();
		const chunk_handle32_t	 previous_json = serialize_sequence_def(system, previous);
		const chunk_handle32_t	 post_json	   = serialize_sequence_def(system, post);

		if (previous_json.size == 0 || post_json.size == 0)
		{
			if (previous_json.size != 0)
				system.get_aux_data().free(previous_json);

			if (post_json.size != 0)
				system.get_aux_data().free(post_json);

			SFG_ERR("failed to serialize sequence edit payload for {0}", sequence_id);
			return false;
		}

		const editor_command_sequence_edit_payload_t payload{
			.sequence_id   = sequence_id,
			.previous_json = previous_json,
			.post_json	   = post_json,
		};

		const editor_command_issue_desc_t desc{
			.undo		= sequence_edit_undo,
			.redo		= sequence_edit_redo,
			.cleanup	= sequence_edit_cleanup,
			.debug_name = debug_name != nullptr ? debug_name : "Sequence Edit",
			.type		= editor_command_type_e::sequence_edit,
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
