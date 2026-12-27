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
#include "editor/assets/editor_asset_dependencies.hpp"

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	struct editor_asset_import_callbacks_t;
	struct resource_header_t;
	class ostream_t;
	enum class resource_type_e : u8;

#define SFG_EDITOR_REFLECTION_ASSET_SUB_TYPE_ID_ANY_RESOURCE "editor_reflection_asset_subtype_any_resource"_hs
#define SFG_EDITOR_REFLECTION_ASSET_SUB_TYPE_ID_WORLD		 "editor_reflection_asset_subtype_world"_hs

	using editor_asset_create_menu_fn = bool (*)(sid_t descriptor, sid_t item_id, sid_t parent_folder_guid, const char* name, void* user_data);

	struct SFG_EDITOR_API editor_asset_cook_context_t
	{
		const char*			  asset_name	   = nullptr;
		const char*			  source_full_path = nullptr;
		const nlohmann::json* embedded_source  = nullptr;
		const nlohmann::json* cook_options	   = nullptr;
		void*				  user_data		   = nullptr;
		sid_t				  asset_guid	   = NULL_SID;
		const char*			  cache_dir		   = nullptr;
	};

	using editor_asset_cook_fn		  = bool (*)(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
	using editor_asset_fingerprint_fn = u64 (*)(const char* source_full_path, const nlohmann::json& cook_options, void* user_data);
	using editor_asset_thumbnail_fn	  = bool (*)(const editor_asset_cook_context_t& context, vector_t<u8>& out_rgba256);

	enum class editor_asset_thumbnail_mode_e : u8
	{
		builtin,
		cpu_generated,
		gpu_rendered,
	};

	struct SFG_EDITOR_API editor_asset_import_context_t
	{
		const string_t*						   assets_path					  = nullptr;
		const char*							   target_directory				  = nullptr;
		const char*							   source_full_path				  = nullptr;
		const char*							   default_lit_shader_source_path = nullptr;
		const nlohmann::json*				   options						  = nullptr;
		const editor_asset_import_callbacks_t* callbacks					  = nullptr;
		void*								   user_data					  = nullptr;
	};

	using editor_asset_import_validate_fn		= bool (*)(const void* options, string_t& out_error_title, string_t& out_error_message, void* user_data);
	using editor_asset_import_build_embedded_fn = bool (*)(const char* staged_source_full_path, const nlohmann::json& options, nlohmann::json& out_embedded_source, void* user_data);
	using editor_asset_import_custom_fn			= bool (*)(const editor_asset_import_context_t& context);

	struct SFG_EDITOR_API editor_asset_import_descriptor_t
	{
		editor_asset_import_validate_fn		  validate_options		= nullptr;
		editor_asset_import_build_embedded_fn build_embedded_source = nullptr;
		editor_asset_import_custom_fn		  custom_import			= nullptr;
		void*								  user_data				= nullptr;
		sid_t								  id					= NULL_SID;
		sid_t								  target_asset_type		= NULL_SID;
		sid_t								  options_type_id		= 0;
		char								  display_name[64]		= {};
		char								  extensions[64]		= {}; // semicolon-separated without "."
	};

	struct SFG_EDITOR_API editor_asset_create_menu_item_t
	{
		char  title[64] = {};
		sid_t id		= NULL_SID;
	};

	struct editor_asset_value_t;

	struct SFG_EDITOR_API editor_asset_codec_t
	{
		sid_t type_id									  = NULL_SID;
		bool (*serialize)(const void*, nlohmann::json&)	  = nullptr;
		bool (*deserialize)(const nlohmann::json&, void*) = nullptr;
		const char* schema								  = nullptr;
	};

	struct SFG_EDITOR_API editor_asset_descriptor_t
	{
		vector_t<editor_asset_create_menu_item_t> create_menu_items					= {};
		editor_asset_create_menu_fn				  on_create_menu					= nullptr;
		void*									  create_user_data					= nullptr;
		editor_asset_cook_fn					  cook_fn							= nullptr;
		editor_asset_fingerprint_fn				  fingerprint_extra_fn				= nullptr;
		editor_asset_thumbnail_fn				  thumbnail_fn						= nullptr;
		void*									  cook_user_data					= nullptr;
		vec4f_t									  color								= {1.0f, 1.0f, 1.0f, 1.0f};
		sid_t									  asset_type						= NULL_SID;
		sid_t									  builtin_thumbnail_guid			= NULL_SID;
		u32										  wire_version						= 0;
		u32										  raw_blob_version					= 0;
		char									  display_name[64]					= {};
		char									  extension[64]						= {}; // without "."
		editor_asset_thumbnail_mode_e			  thumbnail_mode					= editor_asset_thumbnail_mode_e::builtin;
		u8										  sub_type							= 0;
		bool									  file_source						= false;
		editor_asset_codec_t					  source_codec						= {};
		editor_asset_codec_t					  options_codec						= {};
		editor_asset_codec_t					  metadata_codec					= {};
		bool (*patch_metadata)(const editor_asset_value_t&, nlohmann::json&, bool&) = nullptr;
	};

	struct SFG_EDITOR_API editor_asset_folder_t
	{
		string_t relative_path		= {};
		sid_t	 parent_folder_guid = NULL_SID;
		bool	 is_engine_asset	= false;
	};

	struct SFG_EDITOR_API editor_asset_source_t
	{
		string_t relative_path		= {};
		sid_t	 parent_folder_guid = NULL_SID;
		u32		 ref_count			= 0;
		bool	 is_engine_asset	= false;
	};

	enum editor_asset_issue_flags_e : u8
	{
		editor_asset_issue_none				  = 0,
		editor_asset_issue_missing_source	  = 1 << 0,
		editor_asset_issue_missing_dependency = 1 << 1,
		editor_asset_issue_invalid_data		  = 1 << 2,
		editor_asset_issue_cook_failed		  = 1 << 3,
	};

	struct SFG_EDITOR_API editor_asset_runtime_t
	{
		string_t relative_path		 = {};
		u64		 fingerprint		 = 0;
		u64		 pending_fingerprint = 0;
		u64		 payload_fingerprint = 0;
		u64		 file_hash			 = 0;
		sid_t	 parent_folder_guid	 = NULL_SID;
		bool	 has_source			 = false;
		bool	 has_options		 = false;
		bool	 has_metadata		 = false;
		bool	 dependencies_valid	 = true;
		u8		 issue_flags		 = editor_asset_issue_none;
		bool	 is_engine_asset	 = false;

		inline bool is_broken() const
		{
			return issue_flags != editor_asset_issue_none;
		}
	};

	struct SFG_EDITOR_API editor_asset_t
	{
		static constexpr u32 WIRE_VERSION = 1;

		editor_asset_runtime_t				runtime		   = {};
		vector_t<editor_asset_dependency_t> dependencies   = {};
		sid_t								guid		   = NULL_SID;
		sid_t								thumbnail_guid = NULL_SID;
		sid_t								source_guid	   = NULL_SID;
		sid_t								descriptor	   = NULL_SID;
	};

	SFG_EDITOR_API sid_t		   editor_asset_descriptor_from_reflection_sub_type_id(sid_t sub_type_id);
	SFG_EDITOR_API sid_t		   editor_asset_descriptor_from_resource_type(resource_type_e type);
	SFG_EDITOR_API resource_type_e resource_type_from_editor_asset_descriptor(sid_t descriptor);
}
