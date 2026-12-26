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

#include "editor/commands/editor_commands_texture_sampler.hpp"
#include "editor/commands/editor_command_asset_edit.hpp"

namespace sfg
{
	bool editor_command_texture_sampler_edit_t::edit(span_t<const sid_t> samplers, span_t<const sampler_desc_t> previous, span_t<const sampler_desc_t> post)
	{
		return editor_command_asset_edit_t<sampler_desc_t>::issue(samplers, previous, post, editor_command_type_e::texture_sampler_edit, "Texture Sampler Edit");
	}
}
