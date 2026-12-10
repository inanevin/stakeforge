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

#include "editor/editor_exports.hpp"

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/string.hpp>

namespace sfg
{
	class editor_asset_manager_v2_t;
	class editor_work_context_t;
	struct material_def_t;

	class SFG_EDITOR_API editor_asset_validator_v2_t final
	{
	public:
		editor_asset_validator_v2_t()											   = delete;
		~editor_asset_validator_v2_t()											   = delete;
		editor_asset_validator_v2_t(const editor_asset_validator_v2_t&)			   = delete;
		editor_asset_validator_v2_t& operator=(const editor_asset_validator_v2_t&) = delete;

		static bool upgrade_project_assets(editor_asset_manager_v2_t& manager);
		static u32	validate_project_assets(editor_asset_manager_v2_t& manager);
		static u32	prune_orphan_cache_files(const editor_asset_manager_v2_t& manager);
		static u32	cook_stale_project_assets(editor_asset_manager_v2_t& manager, editor_work_context_t& work_context);
		static u64	read_cached_fingerprint(const string_t& cache_path, sid_t guid, u32 expected_wire_version);
		static bool resolve_shader_source_full_path(const editor_asset_manager_v2_t& manager, sid_t shader_guid, string_t& out_full_path);
		static bool validate_material_def_with_shader_path(const char* shader_source_full_path, material_def_t& in_out_material);
		static bool validate_material_def(const editor_asset_manager_v2_t& manager, material_def_t& in_out_material);
		static bool validate_material_embedded_source(const editor_asset_manager_v2_t& manager, string_t& in_out_embedded_source);
	};
}
