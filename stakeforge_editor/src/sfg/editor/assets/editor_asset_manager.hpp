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
#include "editor/editor_file_watch_controller.hpp"

#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_importer.hpp"
#include "editor/assets/editor_asset_operations.hpp"
#include <sfg/core/data/hash_map.hpp>

namespace sfg
{
	class editor_work_context_t;
	struct animation_def_t;
	struct mesh_def_t;
	struct skeleton_def_t;

	class SFG_EDITOR_API editor_asset_manager_t final
	{
	public:
		editor_asset_manager_t()										 = default;
		~editor_asset_manager_t()										 = default;
		editor_asset_manager_t(const editor_asset_manager_t&)			 = delete;
		editor_asset_manager_t& operator=(const editor_asset_manager_t&) = delete;

		static editor_asset_manager_t& get();

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init();
		void uninit();
		void tick();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void register_descriptor(editor_asset_descriptor_t descriptor);
		void unregister_descriptor(sid_t asset_type);
		void register_import_descriptor(editor_asset_import_descriptor_t descriptor);
		void unregister_import_descriptor(sid_t id);
		void upsert_source(sid_t source_guid, const string_t& relative_path, sid_t parent_folder_guid, bool is_engine_asset);
		bool insert_asset(editor_asset_t asset);
		bool remove_asset(sid_t asset_guid);
		void set_asset_fingerprint(sid_t asset_guid, u64 fingerprint);
		void set_asset_pending_fingerprint(sid_t asset_guid, u64 fingerprint);
		void on_asset_cook_finished(sid_t asset_guid, u64 fingerprint, bool success);
		void ensure_default_assets_exist();
		bool ensure_project_assets(editor_work_context_t& work_context);
		void process_file_changes(span_t<const editor_file_change_t> changes);
		void cook_pending_custom_shaders();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline editor_asset_operations_t& get_operations()
		{
			return _operations;
		}

		inline const editor_asset_operations_t& get_operations() const
		{
			return _operations;
		}

		inline editor_asset_importer_t& get_importer()
		{
			return _importer;
		}

		inline const editor_asset_importer_t& get_importer() const
		{
			return _importer;
		}

		inline const hash_map_t<sid_t, editor_asset_descriptor_t>& get_descriptors() const
		{
			return _table_descriptors;
		}

		inline const hash_map_t<sid_t, editor_asset_import_descriptor_t>& get_import_descriptors() const
		{
			return _table_import_descriptors;
		}

		inline const hash_map_t<sid_t, editor_asset_folder_t>& get_folders() const
		{
			return _table_folders;
		}

		inline const hash_map_t<sid_t, editor_asset_source_t>& get_sources() const
		{
			return _table_sources;
		}

		inline const hash_map_t<sid_t, editor_asset_t>& get_assets() const
		{
			return _table_assets;
		}

		const editor_asset_descriptor_t*		find_descriptor(sid_t asset_type) const;
		const editor_asset_import_descriptor_t* find_import_descriptor(sid_t id) const;
		const editor_asset_import_descriptor_t* find_import_descriptor_by_extension(string_view_t extension) const;
		void									build_import_extensions_filter(string_t& out_filter) const;
		const editor_asset_t*					find_asset(sid_t guid) const;
		const editor_asset_t*					find_asset_by_path(const string_t& relative_path) const;
		const editor_asset_folder_t*			find_folder(sid_t guid) const;
		const editor_asset_source_t*			find_source(sid_t guid) const;
		sid_t									resolve_thumbnail_guid(const editor_asset_t& asset) const;
		bool									is_builtin_thumbnail(sid_t thumbnail_guid) const;
		bool									resolve_source_full_path(sid_t source_guid, string_t& out_full_path) const;

	private:
		friend class editor_asset_operations_t;
		friend class editor_asset_validator_t;
		friend class editor_asset_watcher_t;

		enum class file_type_e : u8
		{
			asset,
			source,
			folder,
		};

		struct file_lookup_t
		{
			sid_t		guid = NULL_SID;
			file_type_e type = file_type_e::asset;
		};

		bool				 is_file_source_asset(const editor_asset_t& asset) const;
		const file_lookup_t* find_file(const string_t& path) const;
		const string_t&		 indexed_path(file_lookup_t file) const;
		void				 remove_missing_asset(sid_t guid);
		void				 index_path(const string_t& path, file_type_e type, sid_t guid);
		void				 unindex_path(const string_t& path);
		void				 index_asset(const editor_asset_t& asset);
		void				 unindex_asset(const editor_asset_t& asset);
		void				 link_source(sid_t source_guid, sid_t asset_guid);
		void				 unlink_source(sid_t source_guid, sid_t asset_guid);

	private:
		editor_asset_operations_t							_operations;
		editor_asset_importer_t								_importer;
		hash_map_t<sid_t, editor_asset_descriptor_t>		_table_descriptors;
		hash_map_t<sid_t, editor_asset_import_descriptor_t> _table_import_descriptors;
		hash_map_t<sid_t, editor_asset_folder_t>			_table_folders;
		hash_map_t<sid_t, editor_asset_source_t>			_table_sources;
		hash_map_t<sid_t, editor_asset_t>					_table_assets;
		hash_map_t<sid_t, file_lookup_t>					_files_by_path_hash;
		hash_map_t<sid_t, vector_t<sid_t>>					_assets_by_source;
		vector_t<sid_t>										_project_shaders;
		vector_t<editor_file_change_t>						_deferred_changes;
		u64													_assets_path_hash_seed = 0;
	};
}
