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
#include "editor/assets/editor_asset_io.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/memory/gen_pool.hpp>

namespace sfg
{
	class editor_asset_manager_t;
	struct editor_asset_source_t;
	struct editor_asset_t;
	struct editor_asset_action_listener_tag_t;

	enum class editor_asset_action_e : u8
	{
		created,
		deleted,
		moved,
		duplicated,
		cooked,
		metadata_changed,
	};

	struct SFG_EDITOR_API editor_asset_create_desc_t
	{
		const char*			 name					   = nullptr;
		const char*			 source_template_full_path = nullptr;
		const char*			 source_extension		   = nullptr;
		editor_asset_value_t source					   = {};
		editor_asset_value_t options				   = {};
		editor_asset_value_t metadata				   = {};
		sid_t				 parent_folder_guid		   = NULL_SID;
		sid_t				 descriptor				   = NULL_SID;
		sid_t				 source_guid			   = NULL_SID;
		sid_t				 guid					   = NULL_SID;
		bool				 allow_overwrite		   = false;
	};

	using editor_asset_action_listener_handle_t = pool_handle_t<u32, editor_asset_action_listener_tag_t>;
	using editor_asset_action_listener_fn		= void (*)(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_guids, void* user_data);

	struct editor_asset_action_listener_t
	{
		editor_asset_action_listener_fn on_assets_action = nullptr;
		void*							user_data		 = nullptr;
	};

	class SFG_EDITOR_API editor_asset_operations_t final
	{
	public:
		editor_asset_operations_t()											   = default;
		~editor_asset_operations_t()										   = default;
		editor_asset_operations_t(const editor_asset_operations_t&)			   = delete;
		editor_asset_operations_t& operator=(const editor_asset_operations_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(editor_asset_manager_t& manager);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void rescan_folders(sid_t parent_folder_guid = NULL_SID, bool recursive = true);
		void purge_folders();
		void rescan_sources(sid_t parent_folder_guid = NULL_SID, bool recursive = true);
		void purge_sources();
		void rescan_assets(sid_t parent_folder_guid = NULL_SID, bool recursive = true, frame_vector_t<sid_t>* out_added = nullptr);
		void purge_assets(frame_vector_t<sid_t>* out_removed = nullptr);
		bool create_folder(sid_t parent_folder_guid, const char* name, sid_t* out_guid = nullptr);
		bool create_asset(const editor_asset_create_desc_t& desc, sid_t* out_guid = nullptr);
		bool delete_folders(span_t<const sid_t> folder_guids);
		bool move_folders(span_t<const sid_t> folder_guids, sid_t target_folder_guid);
		bool rename_folder(sid_t folder_guid, const char* new_name, sid_t* out_new_folder_guid = nullptr);
		bool duplicate_folders(span_t<const sid_t> folder_guids);
		bool delete_assets(span_t<const sid_t> asset_guids);
		bool move_assets(span_t<const sid_t> asset_guids, sid_t target_folder_guid);
		bool rename_asset(sid_t asset_guid, const char* new_name);
		bool duplicate_assets(span_t<const sid_t> asset_guids);
		bool save_assets(span_t<const editor_asset_update_t> updates);

		inline bool save_asset(const editor_asset_update_t& update)
		{
			return save_assets({.data = &update, .size = 1});
		}

		editor_asset_action_listener_handle_t add_action_listener(editor_asset_action_listener_fn on_assets_action, void* user_data);
		void								  remove_action_listener(editor_asset_action_listener_handle_t handle);
		void								  notify_assets_action(editor_asset_action_e action, span_t<const sid_t> asset_guids);

	private:
		friend class editor_asset_watcher_t;

		void  collect_source_extensions(frame_vector_t<sid_t>& allowed_extensions) const;
		void  scan_asset(string_t relative_path, bool initial_scan, frame_vector_t<sid_t>* out_added);
		void  insert_discovered_asset(editor_asset_t asset, bool initial_scan, frame_vector_t<sid_t>* out_added);
		sid_t register_folder(string_t relative_path);
		void  remove_folder_paths(const string_t& root_rel);
		void  remove_source(sid_t guid);
		void  relocate_asset(editor_asset_t& asset, string_t path);
		bool  relocate_source(sid_t guid, const string_t& path);
		bool  relocate_folder(const string_t& old_prefix, const string_t& new_prefix, frame_vector_t<sid_t>& moved, frame_vector_t<sid_t>* changed_sources = nullptr);

		bool  resolve_scan_root(const string_t& assets_path, sid_t parent_folder_guid, bool recursive, string_t& out_scan_root, bool& out_recursive) const;
		bool  is_source_protected(const editor_asset_source_t& source) const;
		sid_t generate_unique_guid(sid_t exclude_guid = NULL_SID) const;
		void  on_assets_action(editor_asset_action_e action, span_t<const sid_t> asset_guids);
		void  enqueue_cook_for_cookable(span_t<const sid_t> asset_guids) const;

	private:
		gen_pool_t<editor_asset_action_listener_t, u32, editor_asset_action_listener_tag_t> _action_listeners;
		editor_asset_manager_t*																_manager = nullptr;
	};
}
