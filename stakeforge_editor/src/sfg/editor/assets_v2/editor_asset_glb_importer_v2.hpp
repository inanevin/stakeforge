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

#include "editor/assets/editor_glb_importer.hpp"
#include "editor/assets_v2/editor_asset_importer_v2.hpp"
#include <sfg/core/data/string.hpp>

namespace sfg
{
	class SFG_EDITOR_API editor_asset_glb_importer_v2_t final
	{
	public:
		editor_asset_glb_importer_v2_t()												 = delete;
		~editor_asset_glb_importer_v2_t()												 = delete;
		editor_asset_glb_importer_v2_t(const editor_asset_glb_importer_v2_t&)			 = delete;
		editor_asset_glb_importer_v2_t& operator=(const editor_asset_glb_importer_v2_t&) = delete;

		static bool validate_import_options(const void* options, string_t& out_error_title, string_t& out_error_message, void* user_data);
		static bool custom_import(const editor_asset_import_context_v2_t& context);
		static bool import_glb(const string_t& assets_path, const char* target_directory, const char* source_full_path, const char* default_lit_shader_source_path, const glb_cook_config_t& cook_config, const editor_asset_import_callbacks_v2_t& callbacks);
	};
}
