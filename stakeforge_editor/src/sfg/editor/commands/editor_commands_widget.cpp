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

#include "editor/commands/editor_commands_widget.hpp"

#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		chunk_handle32_t copy_widget_json(editor_command_system_t& system, const widget_def_t& def)
		{
			const nlohmann::json   json	  = def;
			const string_t		   text	  = json.dump();
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(text.size(), alignof(char));
			SFG_MEMCPY(system.get_aux_data().get<char>(handle), text.data(), text.size());
			return handle;
		}

		bool apply_widget_json(editor_command_system_t& system, const editor_command_widget_edit_payload_t& payload, chunk_handle32_t json_handle, sid_t selected_node_guid, bool notify_panel)
		{
			const char*	   text			   = system.get_aux_data().get<char>(json_handle);
			const string_t embedded_source = string_t(text, json_handle.size);

			if (!editor_asset_manager_t::get().get_operations().save_embedded_source(payload.widget_id, embedded_source))
				return false;

			if (notify_panel && payload.panel != nullptr)
			{
				const nlohmann::json parsed = nlohmann::json::parse(embedded_source, nullptr, false);

				if (!parsed.is_discarded() && parsed.is_object())
				{
					widget_def_t def = {};

					try
					{
						parsed.get_to(def);
						payload.panel->apply_external_edit(def, selected_node_guid);
					}
					catch (const nlohmann::json::exception& error)
					{
						SFG_ERR("failed to deserialize widget undo/redo state: {0}", error.what());
					}
				}
			}

			return true;
		}

		bool widget_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_widget_edit_payload_t& payload = system.get_payload_as<editor_command_widget_edit_payload_t>(command);
			return apply_widget_json(system, payload, payload.previous_json, payload.previous_selected, true);
		}

		bool widget_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_widget_edit_payload_t& payload = system.get_payload_as<editor_command_widget_edit_payload_t>(command);
			return apply_widget_json(system, payload, payload.post_json, payload.post_selected, true);
		}

		bool widget_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_widget_edit_payload_t& payload = system.get_payload_as<editor_command_widget_edit_payload_t>(command);
			system.get_aux_data().free(payload.previous_json);
			system.get_aux_data().free(payload.post_json);
			payload = {};
			return true;
		}
	}

	bool editor_command_widget_edit_t::edit(editor_panel_widget_editor_t* panel, sid_t widget_id, const widget_def_t& previous, const widget_def_t& post, sid_t previous_selected, sid_t post_selected)
	{
		if (widget_id == NULL_SID)
			return false;

		if (previous == post)
			return true;

		editor_command_system_t& system = editor_command_system_t::get();

		const editor_command_widget_edit_payload_t payload{
			.panel			   = panel,
			.widget_id		   = widget_id,
			.previous_selected = previous_selected,
			.post_selected	   = post_selected,
			.previous_json	   = copy_widget_json(system, previous),
			.post_json		   = copy_widget_json(system, post),
		};

		const editor_command_issue_desc_t desc{
			.undo		= widget_edit_undo,
			.redo		= widget_edit_redo,
			.cleanup	= widget_edit_cleanup,
			.user_data	= panel,
			.debug_name = "Widget Edit",
			.type		= editor_command_type_e::widget_edit,
			.run_redo	= false,
			.notify		= false,
		};

		if (!apply_widget_json(system, payload, payload.post_json, post_selected, false))
		{
			system.get_aux_data().free(payload.previous_json);
			system.get_aux_data().free(payload.post_json);
			return false;
		}

		const editor_command_handle_t handle = system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue widget edit command");
			return false;
		}

		return true;
	}
}
