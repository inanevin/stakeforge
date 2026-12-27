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

#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/ui/notification/editor_notification_widget.hpp"
#include <sfg/core/data/atomic.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/vendor/moodycamel/concurrentqueue.h>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <thread>

namespace sfg
{
	class editor_asset_manager_t;
	struct editor_asset_update_t;

	struct SFG_EDITOR_API editor_asset_import_option_entry_t
	{
		nlohmann::json options				= {};
		sid_t		   import_descriptor_id = NULL_SID;
	};

	struct SFG_EDITOR_API editor_asset_import_result_t
	{
		editor_asset_t asset					 = {};
		string_t	   source_relative_path		 = {};
		sid_t		   source_guid				 = NULL_SID;
		sid_t		   source_parent_folder_guid = NULL_SID;
	};

	struct SFG_EDITOR_API editor_asset_import_callbacks_t
	{
		void (*on_asset_imported)(editor_asset_import_result_t&& result, void* user_data) = nullptr;
		void (*on_progress)(f32 progress, const char* status, void* user_data)			  = nullptr;
		void* user_data																	  = nullptr;

		void emit_asset(editor_asset_import_result_t&& result) const;
		void report_progress(f32 progress, const char* status) const;
	};

	class SFG_EDITOR_API editor_asset_importer_t final
	{
	public:
		editor_asset_importer_t()										   = default;
		~editor_asset_importer_t()										   = default;
		editor_asset_importer_t(const editor_asset_importer_t&)			   = delete;
		editor_asset_importer_t& operator=(const editor_asset_importer_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(editor_asset_manager_t& manager);
		void uninit();
		void tick();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		bool enqueue_import(sid_t target_folder_guid, span_t<const string_t> paths, vector_t<editor_asset_import_option_entry_t> options);
		bool enqueue_cook(sid_t asset_guid);
		bool enqueue_cook(span_t<const sid_t> asset_guids);
		void flush();
		bool is_importing() const;
		bool is_busy() const;

		// -----------------------------------------------------------------------------
		// helpers
		// -----------------------------------------------------------------------------

		static sid_t resolve_or_generate_asset_guid(const char* target_directory, const char* asset_name, bool allow_overwrite);
		static bool	 stage_source_file(const string_t& assets_path, const char* target_directory, const char* asset_name, const char* source_full_path, string_t& out_source_relative, sid_t& out_source_guid, sid_t& out_source_parent_folder_guid);
		static bool	 write_asset_and_emit(const string_t&						 assets_path,
										  const char*							 target_directory,
										  const char*							 asset_name,
										  sid_t									 descriptor,
										  sid_t									 source_guid,
										  const string_t&						 source_relative,
										  sid_t									 source_parent_folder_guid,
										  editor_asset_update_t					 update,
										  bool									 allow_overwrite,
										  const editor_asset_import_callbacks_t& callbacks,
										  sid_t*								 out_guid = nullptr);

	private:
		enum class request_type_e : u8
		{
			import_files,
			stop,
		};

		struct import_item_t
		{
			editor_asset_import_descriptor_t descriptor	 = {};
			string_t						 source_path = {};
		};

		struct import_request_t
		{
			vector_t<import_item_t>						 items							= {};
			vector_t<editor_asset_import_option_entry_t> options						= {};
			string_t									 assets_path					= {};
			string_t									 target_directory				= {};
			string_t									 default_lit_shader_source_path = {};
			sid_t										 target_folder_guid				= NULL_SID;
			request_type_e								 type							= request_type_e::import_files;
		};

		enum class worker_event_type_e : u8
		{
			progress,
			request_finished,
		};

		struct worker_event_t
		{
			char				status[128]	   = {};
			f32					progress	   = 0.0f;
			u32					imported_count = 0;
			u32					failed_count   = 0;
			worker_event_type_e type		   = worker_event_type_e::progress;
		};

		struct cook_item_t
		{
			editor_asset_cook_fn		  cook_fn			  = nullptr;
			editor_asset_thumbnail_fn	  thumbnail_fn		  = nullptr;
			void*						  cook_user_data	  = nullptr;
			string_t					  asset_name		  = {};
			string_t					  source_full_path	  = {};
			string_t					  asset_path		  = {};
			sid_t						  source_guid		  = NULL_SID;
			sid_t						  descriptor		  = NULL_SID;
			u64							  file_hash			  = 0;
			u64							  payload_fingerprint = 0;
			u32							  wire_version		  = 0;
			u32							  raw_blob_version	  = 0;
			string_t					  cache_dir			  = {};
			string_t					  cache_path		  = {};
			sid_t						  asset_guid		  = NULL_SID;
			sid_t						  thumbnail_guid	  = NULL_SID;
			u64							  fingerprint		  = 0;
			editor_asset_thumbnail_mode_e thumbnail_mode	  = editor_asset_thumbnail_mode_e::builtin;
		};

		struct cook_result_t
		{
			char  asset_name[128] = {};
			sid_t asset_guid	  = NULL_SID;
			u64	  fingerprint	  = 0;
			bool  success		  = false;
			bool  superseded	  = false;
		};

		bool resolve_target_directory(sid_t target_folder_guid, string_t& out_assets_path, string_t& out_target_directory) const;
		void ensure_work_notification();
		void ensure_cook_notification();
		void worker_loop();
		void process_request(const import_request_t& request, u32& out_imported_count, u32& out_failed_count);
		void process_cook_item(const cook_item_t& item);
		bool import_single_item(const import_request_t& request, const import_item_t& item, f32 progress_base, f32 progress_span);
		void push_completed_asset(editor_asset_import_result_t&& result);
		void push_worker_event(const worker_event_t& ev);
		void push_progress_event(f32 progress, const char* status);
		void push_completed_cook(const cook_result_t& result);

	private:
		moodycamel::ConcurrentQueue<import_request_t>			  _pending_requests;
		moodycamel::ConcurrentQueue<editor_asset_import_result_t> _completed_assets;
		moodycamel::ConcurrentQueue<worker_event_t>				  _worker_events;
		moodycamel::ConcurrentQueue<cook_item_t>				  _pending_cooks;
		moodycamel::ConcurrentQueue<cook_result_t>				  _completed_cooks;
		editor_asset_import_result_t							  _dequeue_result = {};
		std::thread												  _worker;
		editor_asset_manager_t*									  _manager					  = nullptr;
		editor_notification_handle_t							  _notification_handle		  = {};
		editor_notification_handle_t							  _cook_notification_handle	  = {};
		f32														  _displayed_progress		  = -1.0f;
		f32														  _cook_displayed_progress	  = -1.0f;
		u32														  _in_flight_requests		  = 0;
		u32														  _batch_imported			  = 0;
		u32														  _batch_failed				  = 0;
		u32														  _in_flight_cooks			  = 0;
		u32														  _cook_batch_total			  = 0;
		u32														  _cook_batch_completed		  = 0;
		u32														  _cook_batch_failed		  = 0;
		atomic_t<u32>											  _pending_completed_assets	  = 0;
		atomic_t<u32>											  _pending_worker_events	  = 0;
		atomic_t<u32>											  _pending_completed_cooks	  = 0;
		char													  _displayed_status[128]	  = {};
		char													  _cook_displayed_status[128] = {};
		atomic_t<bool>											  _work_available			  = false;
		atomic_t<bool>											  _stop						  = false;
	};
}
