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
#include <sfg/core/runtime/resources/widget_def.hpp>

namespace sfg
{
	namespace
	{
		template <bool undo> bool apply_widget(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_widget_edit_payload_t& payload = system.get_payload_as<editor_command_widget_edit_payload_t>(command);
			const widget_def_t*							def		= payload.definitions.get(system.get_aux_data(), undo);

			if (!editor_asset_manager_t::get().get_operations().save_asset({.guid = payload.widget_id, .source = def}))
				return false;

			if (payload.panel != nullptr)
				payload.panel->apply_external_edit(*def, undo ? payload.previous_selected : payload.post_selected);

			return true;
		}

		bool widget_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_widget_edit_payload_t& payload = system.get_payload_as<editor_command_widget_edit_payload_t>(command);
			payload.definitions.destroy(system.get_aux_data());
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

		if (!editor_asset_manager_t::get().get_operations().save_asset({.guid = widget_id, .source = &post}))
			return false;

		editor_command_system_t& system = editor_command_system_t::get();

		const editor_command_widget_edit_payload_t payload{
			.panel			   = panel,
			.widget_id		   = widget_id,
			.previous_selected = previous_selected,
			.post_selected	   = post_selected,
			.definitions	   = editor_command_snapshot_t<widget_def_t>::capture(system.get_aux_data(), previous, post),
		};

		const editor_command_issue_desc_t desc{
			.undo		= apply_widget<true>,
			.redo		= apply_widget<false>,
			.cleanup	= widget_edit_cleanup,
			.user_data	= panel,
			.debug_name = "Widget Edit",
			.type		= editor_command_type_e::widget_edit,
			.run_redo	= false,
			.notify		= false,
		};

		const editor_command_handle_t handle = system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue widget edit command");
			return false;
		}

		return true;
	}
}
