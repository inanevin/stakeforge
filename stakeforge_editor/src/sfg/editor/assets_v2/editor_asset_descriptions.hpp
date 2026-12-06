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
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	using editor_asset_create_menu_v2_fn = bool (*)(sid_t descriptor, sid_t item_id, sid_t parent_folder_guid, const char* name, void* user_data);

	struct SFG_EDITOR_API editor_asset_create_menu_item_v2_t
	{
		char  title[64] = {};
		sid_t id		= NULL_SID;
	};

	struct SFG_EDITOR_API editor_asset_descriptor_v2_t
	{
		vector_t<editor_asset_create_menu_item_v2_t> create_menu_items = {};
		editor_asset_create_menu_v2_fn				 on_create_menu	   = nullptr;
		void*										 create_user_data  = nullptr;
		vec4f_t										 color			   = {1.0f, 1.0f, 1.0f, 1.0f};
		sid_t										 asset_type		   = NULL_SID;
		char										 display_name[64]  = {};
		char										 extension[64]	   = {}; // without "."
		u8											 sub_type		   = 0;
		bool										 file_source	   = false;
	};

	struct SFG_EDITOR_API editor_asset_folder_v2_t
	{
		string_t relative_path		= {};
		sid_t	 parent_folder_guid = NULL_SID;
		bool	 is_engine_asset	= false;
	};

	struct SFG_EDITOR_API editor_asset_source_v2_t
	{
		string_t relative_path		= {};
		sid_t	 parent_folder_guid = NULL_SID;
		u32		 ref_count			= 0;
		bool	 is_engine_asset	= false;
	};

	struct SFG_EDITOR_API editor_asset_runtime_t
	{
		string_t relative_path		= {};
		u64		 fingerprint		= 0;
		sid_t	 parent_folder_guid = NULL_SID;
		bool	 is_engine_asset	= false;
	};

	struct SFG_EDITOR_API editor_asset_v2_t
	{
		editor_asset_runtime_t runtime		   = {};
		string_t			   embedded_source = {};
		string_t			   cook_options	   = {};
		sid_t				   guid			   = NULL_SID;
		sid_t				   thumbnail_guid  = NULL_SID;
		sid_t				   source_guid	   = NULL_SID;
		sid_t				   descriptor	   = NULL_SID;
	};

	SFG_EDITOR_API void to_json(nlohmann::json& j, const editor_asset_v2_t& asset);
	SFG_EDITOR_API void from_json(const nlohmann::json& j, editor_asset_v2_t& asset);
}
