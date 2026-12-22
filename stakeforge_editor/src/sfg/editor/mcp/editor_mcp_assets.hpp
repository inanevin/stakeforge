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

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Dispatches synchronous Phase 3 asset, ragdoll, and sequencer MCP methods on the main editor thread.
	/// Returns <c>true</c> if <paramref name="method"/> was recognized and handled.
	/// </summary>
	bool editor_mcp_dispatch_asset_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error);

	/// <summary>
	/// [Engine Internal] Validates and starts an asynchronous <c>asset_import</c> operation through <see cref="editor_asset_importer_t"/>.
	/// Captures the pre-existing asset GUIDs into <paramref name="out_existing_guids"/> so newly imported assets can be reported on completion.
	/// </summary>
	bool editor_mcp_start_asset_import(const nlohmann::json& params, vector_t<sid_t>& out_existing_guids, u32& out_timeout_ms, string_t& out_error);

	/// <summary>
	/// [Engine Internal] Builds the JSON result for a finished (or timed-out) <c>asset_import</c> operation.
	/// </summary>
	nlohmann::json editor_mcp_finish_asset_import(const vector_t<sid_t>& existing_guids, bool timed_out);

	/// <summary>
	/// [Engine Internal] Validates preconditions and starts an asynchronous <c>project_cook</c> operation through <see cref="editor_project_cooker_t"/>.
	/// </summary>
	bool editor_mcp_start_project_cook(const nlohmann::json& params, u32& out_timeout_ms, string_t& out_error);

	/// <summary>
	/// [Engine Internal] Builds the JSON result for a finished (or timed-out) <c>project_cook</c> operation and restores modal settings.
	/// </summary>
	nlohmann::json editor_mcp_finish_project_cook(bool timed_out);
}
