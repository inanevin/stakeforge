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

#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/string_view.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	class editor_asset_manager_t;
	struct editor_asset_t;
	struct animation_def_t;
	struct mesh_def_t;
	struct skeleton_def_t;

	struct editor_mesh_preview_t
	{
		vector_t<sid_t> materials = {};
		sid_t			skeleton  = NULL_SID;
	};

	SFG_DEFINE_TYPE_ID(editor_mesh_preview_t);

	struct editor_mesh_preview_skeleton_t
	{
		sid_t skeleton = NULL_SID;
	};

	SFG_DEFINE_TYPE_ID(editor_mesh_preview_skeleton_t);

	struct editor_asset_value_t
	{
		const void*		data	 = nullptr;
		sid_t			type	 = NULL_SID;
		size_t			size	 = 0;
		nlohmann::json* document = nullptr;

		editor_asset_value_t() = default;

		template <typename T> editor_asset_value_t(const T* value) : data(value), type(type_id_t<T>::value)
		{
		}

		editor_asset_value_t(string_view_t serialized) : data(serialized.empty() ? "" : serialized.data()), size(serialized.size())
		{
		}

		static editor_asset_value_t take_json(nlohmann::json& doc)
		{
			editor_asset_value_t value = {};
			value.document			   = &doc;
			return value;
		}
	};

	struct editor_asset_update_t
	{
		sid_t				 guid	  = NULL_SID;
		editor_asset_value_t source	  = {};
		editor_asset_value_t options  = {};
		editor_asset_value_t metadata = {};

		// Runs synchronously on the temporary save document, before indexing and commit.
		bool (*patch_payload)(nlohmann::json& source, nlohmann::json& options, bool& changed, void* user_data) = nullptr;
		void* user_data																						   = nullptr;
	};

	class SFG_EDITOR_API editor_asset_io_t final
	{
	public:
		editor_asset_io_t() = delete;

		static void			  register_descriptors(editor_asset_manager_t& manager);
		static string_t		  file_path(const editor_asset_t& asset);
		static bool			  read_ids(const string_t& path, sid_t& guid, sid_t& thumbnail_guid);
		static bool			  read_index(const string_t& path, editor_asset_t& out, u64 skip_hash = 0);
		static bool			  read_file(const string_t& path, nlohmann::json& out, u64* hash = nullptr, u64 skip_hash = 0);
		static bool			  read(const editor_asset_t& asset, nlohmann::json& out);
		static u64			  payload_fingerprint(u32 wire_version, u32 raw_blob_version, const nlohmann::json& doc);
		static nlohmann::json read_source(const editor_asset_t& asset);
		static nlohmann::json read_options(const editor_asset_t& asset);
		static nlohmann::json read_metadata(const editor_asset_t& asset);
		static bool			  create(editor_asset_t& asset, const editor_asset_update_t& update);
		static bool			  save(editor_asset_t& asset, const editor_asset_update_t& update, bool& needs_cook, bool& metadata_changed);
		static bool			  rewrite_ids(editor_asset_t& asset, const string_t& path);
		static bool			  write_import(const string_t& path, const editor_asset_t& asset, const editor_asset_update_t& update);
		static bool			  load_mesh_def(sid_t mesh_guid, mesh_def_t& out_def);
		static sid_t		  resolve_mesh_preview_skeleton(sid_t mesh_guid, const editor_mesh_preview_t* preview = nullptr);
		static bool			  load_animation_def(sid_t animation_guid, animation_def_t& out_def);
		static bool			  load_skeleton_def(sid_t skeleton_guid, skeleton_def_t& out_def);

		template <typename T> static bool load_source(sid_t guid, T& out)
		{
			return load_value(guid, part_e::source, type_id_t<T>::value, &out);
		}

		template <typename T> static bool load_cook_options(sid_t guid, T& out)
		{
			return load_value(guid, part_e::cook_options, type_id_t<T>::value, &out);
		}

		template <typename T> static bool load_editor_metadata(sid_t guid, T& out)
		{
			return load_value(guid, part_e::editor_metadata, type_id_t<T>::value, &out);
		}

	private:
		enum class part_e : u8
		{
			source,
			cook_options,
			editor_metadata,
		};

		static bool load_value(sid_t guid, part_e part, sid_t type, void* out);
	};
}
