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
	};

	struct SFG_EDITOR_API editor_asset_create_desc_t
	{
		const char* name					  = nullptr;
		const char* source_template_full_path = nullptr;
		const char* source_extension		  = nullptr;
		string_t	embedded_source			  = {};
		string_t	cook_options			  = {};
		string_t	editor_metadata			  = {};
		sid_t		parent_folder_guid		  = NULL_SID;
		sid_t		descriptor				  = NULL_SID;
		sid_t		source_guid				  = NULL_SID;
		sid_t		guid					  = NULL_SID;
		bool		allow_overwrite			  = false;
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

		void								  rescan_folders(sid_t parent_folder_guid = NULL_SID, bool recursive = true);
		void								  purge_folders();
		void								  rescan_sources(sid_t parent_folder_guid = NULL_SID, bool recursive = true);
		void								  purge_sources();
		void								  rescan_assets(sid_t parent_folder_guid = NULL_SID, bool recursive = true, frame_vector_t<sid_t>* out_added = nullptr);
		void								  purge_assets(frame_vector_t<sid_t>* out_removed = nullptr);
		bool								  create_folder(sid_t parent_folder_guid, const char* name, sid_t* out_guid = nullptr);
		bool								  create_asset(const editor_asset_create_desc_t& desc, sid_t* out_guid = nullptr);
		bool								  delete_folders(span_t<const sid_t> folder_guids);
		bool								  move_folders(span_t<const sid_t> folder_guids, sid_t target_folder_guid);
		bool								  rename_folder(sid_t folder_guid, const char* new_name, sid_t* out_new_folder_guid = nullptr);
		bool								  duplicate_folders(span_t<const sid_t> folder_guids);
		bool								  delete_assets(span_t<const sid_t> asset_guids);
		bool								  move_assets(span_t<const sid_t> asset_guids, sid_t target_folder_guid);
		bool								  rename_asset(sid_t asset_guid, const char* new_name);
		bool								  duplicate_assets(span_t<const sid_t> asset_guids);
		bool								  save_embedded_source(sid_t asset_guid, const string_t& embedded_source);
		bool								  save_embedded_sources(span_t<const sid_t> asset_guids, span_t<const string_t> embedded_sources);
		bool								  save_cook_options(sid_t asset_guid, const string_t& cook_options);
		bool								  save_cook_options(span_t<const sid_t> asset_guids, span_t<const string_t> cook_options);
		bool								  save_editor_metadata(sid_t asset_guid, const string_t& editor_metadata);
		bool								  save_editor_metadata(span_t<const sid_t> asset_guids, span_t<const string_t> editor_metadata);
		editor_asset_action_listener_handle_t add_action_listener(editor_asset_action_listener_fn on_assets_action, void* user_data);
		void								  remove_action_listener(editor_asset_action_listener_handle_t handle);
		void								  notify_assets_action(editor_asset_action_e action, span_t<const sid_t> asset_guids);

	private:
		bool  resolve_scan_root(const string_t& assets_path, sid_t parent_folder_guid, bool recursive, string_t& out_scan_root, bool& out_recursive) const;
		bool  is_source_protected(const editor_asset_source_t& source) const;
		u32	  count_source_references(sid_t source_guid) const;
		sid_t generate_unique_guid(sid_t exclude_guid = NULL_SID) const;
		void  on_assets_action(editor_asset_action_e action, span_t<const sid_t> asset_guids);
		void  enqueue_cook_for_cookable(span_t<const sid_t> asset_guids) const;

	private:
		gen_pool_t<editor_asset_action_listener_t, u32, editor_asset_action_listener_tag_t> _action_listeners;
		editor_asset_manager_t*																_manager = nullptr;
	};
}
