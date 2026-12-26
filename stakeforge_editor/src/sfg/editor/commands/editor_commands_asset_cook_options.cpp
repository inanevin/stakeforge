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

#include "editor/commands/editor_commands_asset_cook_options.hpp"
#include "editor/commands/editor_command_asset_edit.hpp"

#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/resources/cubemap_cook.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>

namespace sfg
{
	bool editor_command_asset_cook_options_edit_t::edit(span_t<const sid_t> assets, span_t<const texture_cook_config_t> previous, span_t<const texture_cook_config_t> post)
	{
		return editor_command_asset_edit_t<texture_cook_config_t, true>::issue(assets, previous, post, editor_command_type_e::asset_cook_options_edit, "Asset Cook Options Edit");
	}

	bool editor_command_asset_cook_options_edit_t::edit(span_t<const sid_t> assets, span_t<const cubemap_cook_config_t> previous, span_t<const cubemap_cook_config_t> post)
	{
		return editor_command_asset_edit_t<cubemap_cook_config_t, true>::issue(assets, previous, post, editor_command_type_e::asset_cook_options_edit, "Asset Cook Options Edit");
	}

	bool editor_command_asset_cook_options_edit_t::edit(span_t<const sid_t> assets, span_t<const mesh_cook_config_t> previous, span_t<const mesh_cook_config_t> post)
	{
		return editor_command_asset_edit_t<mesh_cook_config_t, true>::issue(assets, previous, post, editor_command_type_e::asset_cook_options_edit, "Asset Cook Options Edit");
	}

	bool editor_command_asset_cook_options_edit_t::edit(span_t<const sid_t> assets, span_t<const physics_collision_mesh_cook_config_t> previous, span_t<const physics_collision_mesh_cook_config_t> post)
	{
		return editor_command_asset_edit_t<physics_collision_mesh_cook_config_t, true>::issue(assets, previous, post, editor_command_type_e::asset_cook_options_edit, "Asset Cook Options Edit");
	}
}
