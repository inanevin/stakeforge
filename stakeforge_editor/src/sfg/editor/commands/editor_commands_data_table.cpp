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

#include "editor/commands/editor_commands_data_table.hpp"

#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_command_system.hpp"
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		chunk_handle32_t copy_data_table_json(editor_command_system_t& system, const data_table_def_t& def)
		{
			const nlohmann::json   json	  = def;
			const string_t		   text	  = json.dump();
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(text.size(), alignof(char));
			SFG_MEMCPY(system.get_aux_data().get<char>(handle), text.data(), text.size());
			return handle;
		}

		bool apply_data_table_json(editor_command_system_t& system, sid_t data_table_id, chunk_handle32_t json_handle)
		{
			const char*	   text			   = system.get_aux_data().get<char>(json_handle);
			const string_t embedded_source = string_t(text, json_handle.size);
			return editor_asset_manager_t::get().get_operations().save_embedded_source(data_table_id, embedded_source);
		}

		bool data_table_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_data_table_edit_payload_t& payload = system.get_payload_as<editor_command_data_table_edit_payload_t>(command);
			return apply_data_table_json(system, payload.data_table_id, payload.previous_json);
		}

		bool data_table_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_data_table_edit_payload_t& payload = system.get_payload_as<editor_command_data_table_edit_payload_t>(command);
			return apply_data_table_json(system, payload.data_table_id, payload.post_json);
		}

		bool data_table_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_data_table_edit_payload_t& payload = system.get_payload_as<editor_command_data_table_edit_payload_t>(command);
			system.get_aux_data().free(payload.previous_json);
			system.get_aux_data().free(payload.post_json);
			payload = {};
			return true;
		}
	}

	bool editor_command_data_table_edit_t::edit(sid_t data_table_id, const data_table_def_t& previous, const data_table_def_t& post)
	{
		if (data_table_id == NULL_SID)
			return false;

		if (previous == post)
			return true;

		editor_command_system_t& system = editor_command_system_t::get();

		const editor_command_data_table_edit_payload_t payload{
			.data_table_id = data_table_id,
			.previous_json = copy_data_table_json(system, previous),
			.post_json	   = copy_data_table_json(system, post),
		};

		const editor_command_issue_desc_t desc{
			.undo		= data_table_edit_undo,
			.redo		= data_table_edit_redo,
			.cleanup	= data_table_edit_cleanup,
			.debug_name = "Data Table Edit",
			.type		= editor_command_type_e::data_table_edit,
			.notify		= false,
		};

		const editor_command_handle_t handle = system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue data table edit command");
			return false;
		}

		return true;
	}
}
