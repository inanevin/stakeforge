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

#include <sfg/core/data/string.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Dispatches sequencer authoring and live preview MCP methods (<c>sequencer_get</c>, <c>sequencer_control</c>, <c>sequencer_edit</c>, <c>sequencer_bind_slot</c>, <c>sequencer_track</c>, <c>sequencer_markers</c>) on the main editor
	/// thread. Returns <c>true</c> if <paramref name="method"/> was recognized and handled.
	/// </summary>
	bool editor_mcp_dispatch_sequencer_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error);
}
