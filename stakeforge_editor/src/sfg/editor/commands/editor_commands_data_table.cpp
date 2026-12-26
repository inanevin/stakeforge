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
#include "editor/commands/editor_command_asset_edit.hpp"

#include <sfg/core/runtime/resources/data_table_def.hpp>

namespace sfg
{
	bool editor_command_data_table_edit_t::edit(sid_t data_table_id, const data_table_def_t& previous, const data_table_def_t& post)
	{
		if (data_table_id == NULL_SID)
			return false;

		return editor_command_asset_edit_t<data_table_def_t>::issue({.data = &data_table_id, .size = 1}, {.data = &previous, .size = 1}, {.data = &post, .size = 1}, editor_command_type_e::data_table_edit, "Data Table Edit");
	}
}
