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

#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"
#include "editor/assets/editor_asset_importer.hpp"
#include "editor/assets/editor_asset_builtin_types.hpp"
#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_project.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/data/string_view.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/memory/frame_allocator.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cstdio>
#include <cstring>

#ifdef TRACY_ENABLE
#include <tracy/Tracy.hpp>
#endif

namespace sfg
{
	namespace
	{
		constexpr size_t IMPORTER_FRAME_ALLOCATOR_SIZE = 4 * 1024 * 1024;

		void copy_status_text(char (&dst)[128], const char* src)
		{
			if (src == nullptr)
			{
				dst[0] = '\0';
				return;
			}

			size_t i = 0;

			for (; i + 1 < sizeof(dst) && src[i] != '\0'; ++i)
				dst[i] = src[i];

			dst[i] = '\0';
		}

		const string_t* find_options_json(span_t<const editor_asset_import_option_entry_t> options, sid_t import_descriptor_id)
		{
			for (size_t i = 0; i < options.size; ++i)
			{
				if (options.data[i].import_descriptor_id == import_descriptor_id)
					return &options.data[i].options_json;
			}

			return nullptr;
		}

		string_t normalize_directory(const char* directory)
		{
			string_t result = directory != nullptr ? directory : "";
			file_system_t::fix_path(result);

			if (!result.empty() && result.back() != '/')
				result += '/';

			return result;
		}

		sid_t compute_parent_folder_guid(const string_t& relative_path)
		{
			const size_t slash = relative_path.rfind('/');

			if (slash == string_t::npos || slash == 0)
				return NULL_SID;

			return TO_SID(string_view_t(relative_path.data(), slash));
		}

		string_t make_relative_inside_assets(const string_t& assets_path, const char* full_path)
		{
			if (full_path == nullptr || full_path[0] == '\0' || assets_path.empty())
				return {};

			string_t norm_assets = file_system_t::get_absolute_path(assets_path.c_str());
			file_system_t::fix_path(norm_assets);

			if (!norm_assets.empty() && norm_assets.back() != '/')
				norm_assets += '/';

			string_t norm_assets_lower = norm_assets;
			string_util::to_lower(norm_assets_lower);

			string_t norm_full = file_system_t::get_absolute_path(full_path);
			file_system_t::fix_path(norm_full);

			string_t norm_full_lower = norm_full;
			string_util::to_lower(norm_full_lower);

			if (norm_full_lower.rfind(norm_assets_lower, 0) != 0)
				return {};

			string_t rel = file_system_t::get_relative(norm_assets.c_str(), norm_full.c_str());
			file_system_t::fix_path(rel);

			while (!rel.empty() && rel.front() == '/')
				rel.erase(rel.begin());

			while (!rel.empty() && rel.back() == '/')
				rel.pop_back();

			return rel;
		}

		void reset_import_result(editor_asset_import_result_t& result)
		{
			result.asset.runtime.relative_path.resize(0);
			result.asset.runtime.fingerprint		 = 0;
			result.asset.runtime.pending_fingerprint = 0;
			result.asset.runtime.parent_folder_guid	 = NULL_SID;
			result.asset.runtime.issue_flags		 = editor_asset_issue_none;
			result.asset.runtime.is_engine_asset	 = false;
			result.asset.embedded_source.resize(0);
			result.asset.cook_options.resize(0);
			result.asset.editor_metadata.resize(0);
			result.asset.guid			= NULL_SID;
			result.asset.thumbnail_guid = NULL_SID;
			result.asset.source_guid	= NULL_SID;
			result.asset.descriptor		= NULL_SID;
			result.source_relative_path.resize(0);
			result.source_guid				 = NULL_SID;
			result.source_parent_folder_guid = NULL_SID;
		}

		struct sub_progress_context_t
		{
			editor_asset_importer_t* importer	   = nullptr;
			f32						 progress_base = 0.0f;
			f32						 progress_span = 1.0f;
		};
	}

	void editor_asset_import_callbacks_t::emit_asset(editor_asset_import_result_t&& result) const
	{
		if (on_asset_imported != nullptr)
			on_asset_imported(std::move(result), user_data);
	}

	void editor_asset_import_callbacks_t::report_progress(f32 progress, const char* status) const
	{
		if (on_progress != nullptr)
			on_progress(progress, status, user_data);
	}

	void editor_asset_importer_t::init(editor_asset_manager_t& manager)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		SFG_ASSERT(_manager == nullptr);

		_manager				  = &manager;
		_notification_handle	  = {};
		_cook_notification_handle = {};
		_displayed_status[0]	  = '\0';
		_cook_displayed_status[0] = '\0';
		_displayed_progress		  = -1.0f;
		_cook_displayed_progress  = -1.0f;
		_in_flight_requests		  = 0;
		_batch_imported			  = 0;
		_batch_failed			  = 0;
		_in_flight_cooks		  = 0;
		_cook_batch_total		  = 0;
		_cook_batch_completed	  = 0;
		_cook_batch_failed		  = 0;
		_pending_completed_assets.store(0, std::memory_order_relaxed);
		_pending_worker_events.store(0, std::memory_order_relaxed);
		_pending_completed_cooks.store(0, std::memory_order_relaxed);
		_work_available.store(false, std::memory_order_relaxed);
		_stop.store(false, std::memory_order_relaxed);
		reset_import_result(_dequeue_result);
		_worker = std::thread(&editor_asset_importer_t::worker_loop, this);
	}

	void editor_asset_importer_t::uninit()
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_manager == nullptr)
			return;

		_stop.store(true, std::memory_order_release);

		const bool enqueued = _pending_requests.enqueue({.type = request_type_e::stop});
		SFG_ASSERT(enqueued);

		_work_available.store(true, std::memory_order_release);
		_work_available.notify_one();

		if (_worker.joinable())
			_worker.join();

		import_request_t dropped_request	 = {};
		worker_event_t	 dropped_event		 = {};
		cook_item_t		 dropped_cook		 = {};
		cook_result_t	 dropped_cook_result = {};

		while (_pending_requests.try_dequeue(dropped_request))
		{
		}

		while (_completed_assets.try_dequeue(_dequeue_result))
		{
		}

		while (_worker_events.try_dequeue(dropped_event))
		{
		}

		while (_pending_cooks.try_dequeue(dropped_cook))
		{
		}

		while (_completed_cooks.try_dequeue(dropped_cook_result))
		{
		}

		reset_import_result(_dequeue_result);

		if (!_notification_handle.is_null())
		{
			editor_notification_controller_t::get().dismiss_notification(_notification_handle);
			_notification_handle = {};
		}

		if (!_cook_notification_handle.is_null())
		{
			editor_notification_controller_t::get().dismiss_notification(_cook_notification_handle);
			_cook_notification_handle = {};
		}

		_displayed_status[0]	  = '\0';
		_cook_displayed_status[0] = '\0';
		_displayed_progress		  = -1.0f;
		_cook_displayed_progress  = -1.0f;
		_in_flight_requests		  = 0;
		_batch_imported			  = 0;
		_batch_failed			  = 0;
		_in_flight_cooks		  = 0;
		_cook_batch_total		  = 0;
		_cook_batch_completed	  = 0;
		_cook_batch_failed		  = 0;
		_pending_completed_assets.store(0, std::memory_order_relaxed);
		_pending_worker_events.store(0, std::memory_order_relaxed);
		_pending_completed_cooks.store(0, std::memory_order_relaxed);
		_work_available.store(false, std::memory_order_relaxed);
		_stop.store(false, std::memory_order_relaxed);
		_manager = nullptr;
	}

	void editor_asset_importer_t::tick()
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_manager == nullptr)
			return;

		const bool has_completed = _pending_completed_assets.load(std::memory_order_acquire) != 0;
		const bool has_events	 = _pending_worker_events.load(std::memory_order_acquire) != 0;
		const bool has_cooked	 = _pending_completed_cooks.load(std::memory_order_acquire) != 0;

		if (!has_completed && !has_events && !has_cooked && _in_flight_requests == 0 && _notification_handle.is_null() && _batch_imported == 0 && _batch_failed == 0 && _in_flight_cooks == 0 && _cook_notification_handle.is_null() && _cook_batch_total == 0 &&
			_cook_batch_failed == 0)
			return;

		// 1. Dequeue completed assets lock-free from moodycamel queue and insert into runtime tables.
		if (has_completed)
		{
			frame_vector_t<sid_t> inserted_guids = {};

			while (_completed_assets.try_dequeue(_dequeue_result))
			{
				_pending_completed_assets.fetch_sub(1, std::memory_order_acq_rel);

				if (_dequeue_result.source_guid != NULL_SID && !_dequeue_result.source_relative_path.empty())
					_manager->upsert_source(_dequeue_result.source_guid, _dequeue_result.source_relative_path, _dequeue_result.source_parent_folder_guid, false);

				const sid_t guid = _dequeue_result.asset.guid;

				if (_manager->find_asset(guid) != nullptr)
					_manager->remove_asset(guid);

				if (_manager->insert_asset(std::move(_dequeue_result.asset)))
					inserted_guids.push_back(guid);

				reset_import_result(_dequeue_result);
			}

			if (!inserted_guids.empty())
			{
				_manager->get_operations().notify_assets_action(editor_asset_action_e::created, {.data = inserted_guids.data(), .size = inserted_guids.size()});

				frame_vector_t<sid_t> cookable_guids = {};
				cookable_guids.reserve(inserted_guids.size());

				for (const sid_t guid : inserted_guids)
				{
					const editor_asset_t*			 asset		= _manager->find_asset(guid);
					const editor_asset_descriptor_t* descriptor = asset != nullptr ? _manager->find_descriptor(asset->descriptor) : nullptr;

					if (descriptor != nullptr && descriptor->cook_fn != nullptr)
						cookable_guids.push_back(guid);
				}

				if (!cookable_guids.empty())
					enqueue_cook({.data = cookable_guids.data(), .size = cookable_guids.size()});
			}
		}

		// 2. Dequeue progress & completion events lock-free and update notification card.
		bool has_progress		= false;
		f32	 latest_progress	= 0.0f;
		char latest_status[128] = {};

		if (has_events)
		{
			worker_event_t ev = {};

			while (_worker_events.try_dequeue(ev))
			{
				_pending_worker_events.fetch_sub(1, std::memory_order_acq_rel);

				if (ev.type == worker_event_type_e::progress)
				{
					has_progress	= true;
					latest_progress = ev.progress;
					copy_status_text(latest_status, ev.status);
				}
				else if (ev.type == worker_event_type_e::request_finished)
				{
					_batch_imported += ev.imported_count;
					_batch_failed += ev.failed_count;

					if (_in_flight_requests > 0)
						--_in_flight_requests;
				}
			}
		}

		editor_notification_controller_t& notifications = editor_notification_controller_t::get();

		if (_in_flight_requests > 0)
		{
			if (has_progress)
			{
				ensure_work_notification();

				if (!_notification_handle.is_null())
				{
					const bool progress_changed = math::abs(latest_progress - _displayed_progress) > 0.001f;
					const bool status_changed	= std::strcmp(_displayed_status, latest_status) != 0;

					if (progress_changed || status_changed)
					{
						_displayed_progress = latest_progress;
						copy_status_text(_displayed_status, latest_status);
						notifications.update_work_notification_progress(_notification_handle, latest_progress, latest_status);
					}
				}
			}
		}
		else if (!_notification_handle.is_null() || _batch_imported > 0 || _batch_failed > 0)
		{
			if (!_notification_handle.is_null())
			{
				notifications.dismiss_notification(_notification_handle);
				_notification_handle = {};
			}

			_displayed_status[0] = '\0';
			_displayed_progress	 = -1.0f;

			if (_batch_imported > 0 || _batch_failed > 0)
			{
				char						   msg[128] = {};
				editor_notification_severity_e severity = editor_notification_severity_e::success;

				if (_batch_failed == 0)
				{
					std::snprintf(msg, sizeof(msg), _batch_imported == 1 ? "Imported %u asset." : "Imported %u assets.", _batch_imported);
					severity = editor_notification_severity_e::success;
				}
				else if (_batch_imported > 0)
				{
					std::snprintf(msg, sizeof(msg), "Imported %u assets (%u failed).", _batch_imported, _batch_failed);
					severity = editor_notification_severity_e::warning;
				}
				else
				{
					std::snprintf(msg, sizeof(msg), "Asset import failed.");
					severity = editor_notification_severity_e::error;
				}

				notifications.push_log_notification({
					.message  = msg,
					.severity = severity,
				});

				_batch_imported = 0;
				_batch_failed	= 0;
			}
		}

		// 3. Dequeue completed cooks lock-free, update fingerprints, report failures, and notify listeners.
		if (has_cooked)
		{
			frame_vector_t<sid_t> cooked_guids = {};
			cook_result_t		  cook_result  = {};

			while (_completed_cooks.try_dequeue(cook_result))
			{
				_pending_completed_cooks.fetch_sub(1, std::memory_order_acq_rel);

				if (_in_flight_cooks > 0)
					--_in_flight_cooks;

				++_cook_batch_completed;

				if (cook_result.success)
				{
					_manager->on_asset_cook_finished(cook_result.asset_guid, cook_result.fingerprint, true);
					cooked_guids.push_back(cook_result.asset_guid);
				}
				else
				{
					_manager->on_asset_cook_finished(cook_result.asset_guid, cook_result.fingerprint, false);
					++_cook_batch_failed;

					char err_msg[192] = {};
					std::snprintf(err_msg, sizeof(err_msg), "Failed to cook %s.", cook_result.asset_name[0] != '\0' ? cook_result.asset_name : "asset");
					notifications.push_log_notification({
						.message  = err_msg,
						.severity = editor_notification_severity_e::error,
					});
				}
			}

			if (!cooked_guids.empty())
				_manager->get_operations().notify_assets_action(editor_asset_action_e::cooked, {.data = cooked_guids.data(), .size = cooked_guids.size()});
		}

		// 4. Maintain single active cooking notification card while cooks are in flight.
		if (_in_flight_cooks > 0)
		{
			ensure_cook_notification();

			if (!_cook_notification_handle.is_null())
			{
				const f32 progress	  = _cook_batch_total != 0 ? math::clamp(static_cast<f32>(_cook_batch_completed) / static_cast<f32>(_cook_batch_total), 0.0f, 1.0f) : 0.0f;
				char	  status[128] = {};
				std::snprintf(status, sizeof(status), "Cooked %u / %u", _cook_batch_completed, _cook_batch_total);

				const bool progress_changed = math::abs(progress - _cook_displayed_progress) > 0.001f;
				const bool status_changed	= std::strcmp(_cook_displayed_status, status) != 0;

				if (progress_changed || status_changed)
				{
					_cook_displayed_progress = progress;
					copy_status_text(_cook_displayed_status, status);
					notifications.update_work_notification_progress(_cook_notification_handle, progress, status);
				}
			}
		}
		else if (!_cook_notification_handle.is_null() || _cook_batch_total > 0 || _cook_batch_failed > 0)
		{
			if (!_cook_notification_handle.is_null())
			{
				notifications.dismiss_notification(_cook_notification_handle);
				_cook_notification_handle = {};
			}

			_cook_displayed_status[0] = '\0';
			_cook_displayed_progress  = -1.0f;
			_cook_batch_total		  = 0;
			_cook_batch_completed	  = 0;
			_cook_batch_failed		  = 0;
		}
	}

	bool editor_asset_importer_t::resolve_target_directory(sid_t target_folder_guid, string_t& out_assets_path, string_t& out_target_directory) const
	{
		if (_manager == nullptr)
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		string_t target_rel = {};

		if (target_folder_guid != NULL_SID)
		{
			const editor_asset_folder_t* folder = _manager->find_folder(target_folder_guid);

			if (folder == nullptr || folder->is_engine_asset)
				return false;

			target_rel = folder->relative_path;
		}

		out_assets_path		 = normalize_directory(assets_path.c_str());
		out_target_directory = out_assets_path;
		out_target_directory += target_rel;
		out_target_directory = normalize_directory(out_target_directory.c_str());

		return file_system_t::exists(out_target_directory.c_str()) && file_system_t::is_directory(out_target_directory.c_str());
	}

	void editor_asset_importer_t::ensure_work_notification()
	{
		editor_notification_controller_t& notifications = editor_notification_controller_t::get();

		if (!_notification_handle.is_null() && notifications.is_active(_notification_handle))
			return;

		_displayed_progress	 = -1.0f;
		_displayed_status[0] = '\0';
		_notification_handle = notifications.push_work_notification({
			.title			   = "Importing Assets",
			.subtitle		   = "Preparing...",
			.progress		   = 0.0f,
			.show_progress_bar = true,
			.show_close_button = false,
		});
	}

	void editor_asset_importer_t::ensure_cook_notification()
	{
		editor_notification_controller_t& notifications = editor_notification_controller_t::get();

		if (!_cook_notification_handle.is_null() && notifications.is_active(_cook_notification_handle))
			return;

		_cook_displayed_progress  = -1.0f;
		_cook_displayed_status[0] = '\0';
		_cook_notification_handle = notifications.push_work_notification({
			.title			   = "Cooking Assets",
			.subtitle		   = "Preparing...",
			.progress		   = 0.0f,
			.show_progress_bar = true,
			.show_close_button = false,
		});
	}

	bool editor_asset_importer_t::enqueue_import(sid_t target_folder_guid, span_t<const string_t> paths, span_t<const editor_asset_import_option_entry_t> options)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_manager == nullptr || paths.size == 0)
			return false;

		import_request_t request = {};

		if (!resolve_target_directory(target_folder_guid, request.assets_path, request.target_directory))
		{
			SFG_ERR("cannot import assets: invalid target folder");
			return false;
		}

		request.target_folder_guid = target_folder_guid;
		request.type			   = request_type_e::import_files;
		editor_asset_validator_t::resolve_shader_source_full_path(*_manager, DEFAULT_LIT_SHADER_ASSET_GUID, request.default_lit_shader_source_path);
		request.items.reserve(paths.size);

		for (size_t i = 0; i < paths.size; ++i)
		{
			const string_t&							source_path = paths.data[i];
			const string_t							extension	= file_system_t::get_file_extension(source_path);
			const editor_asset_import_descriptor_t* desc		= _manager->find_import_descriptor_by_extension(extension);

			if (desc == nullptr)
			{
				SFG_WARN("skipping unsupported import extension: {0}", extension.c_str());
				continue;
			}

			import_item_t item = {};
			item.descriptor	   = *desc;
			item.source_path   = source_path;

			if (const string_t* options_json = find_options_json(options, desc->id))
				item.options_json = *options_json;

			request.items.push_back(std::move(item));
		}

		if (request.items.empty())
			return false;

		++_in_flight_requests;
		ensure_work_notification();

		const bool enqueued = _pending_requests.enqueue(std::move(request));
		SFG_ASSERT(enqueued);

		_work_available.store(true, std::memory_order_release);
		_work_available.notify_one();
		return true;
	}

	bool editor_asset_importer_t::enqueue_cook(sid_t asset_guid)
	{
		return enqueue_cook({.data = &asset_guid, .size = 1});
	}

	bool editor_asset_importer_t::enqueue_cook(span_t<const sid_t> asset_guids)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_manager == nullptr || asset_guids.size == 0)
			return false;

		editor_notification_controller_t& notifications = editor_notification_controller_t::get();
		const string_t&					  raw_cache_dir = editor_project_t::get()._runtime.cache_path;

		if (raw_cache_dir.empty())
		{
			SFG_ERR("cannot cook assets: project cache path is empty");
			notifications.push_log_notification({
				.message  = "Cannot cook assets: project cache path is unavailable.",
				.severity = editor_notification_severity_e::error,
			});
			return false;
		}

		const string_t cache_dir	= normalize_directory(raw_cache_dir.c_str());
		u32			   queued_count = 0;

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t			  asset_guid = asset_guids.data[i];
			const editor_asset_t* asset		 = _manager->find_asset(asset_guid);

			if (asset == nullptr)
			{
				SFG_ERR("cannot cook missing asset {0}", asset_guid);
				notifications.push_log_notification({
					.message  = "Cannot cook missing asset.",
					.severity = editor_notification_severity_e::error,
				});
				continue;
			}

			const string_t					 asset_name = !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : string_t("asset");
			const editor_asset_descriptor_t* descriptor = _manager->find_descriptor(asset->descriptor);

			if (descriptor == nullptr || descriptor->cook_fn == nullptr)
			{
				SFG_ERR("cannot cook asset {0}: no cooker registered for descriptor {1}", asset_guid, asset->descriptor);
				char err_msg[192] = {};
				std::snprintf(err_msg, sizeof(err_msg), "Cannot cook %s: no cooker registered.", asset_name.c_str());
				notifications.push_log_notification({
					.message  = err_msg,
					.severity = editor_notification_severity_e::error,
				});
				continue;
			}

			string_t source_full_path = {};

			if (descriptor->file_source && !_manager->resolve_source_full_path(asset->source_guid, source_full_path))
			{
				SFG_ERR("cannot cook asset {0}: source file missing", asset_guid);
				char err_msg[192] = {};
				std::snprintf(err_msg, sizeof(err_msg), "Cannot cook %s: source file missing.", asset_name.c_str());
				notifications.push_log_notification({
					.message  = err_msg,
					.severity = editor_notification_severity_e::error,
				});
				continue;
			}

			char  guid_text[32] = {};
			char* guid_cur		= guid_text;

			if (!char_util::append_u64(guid_cur, guid_text + sizeof(guid_text), asset->guid))
				SFG_ASSERT(false);

			string_t cache_path = cache_dir;
			cache_path += guid_text;
			cache_path += ".sfg_bin";

			const u64 expected_fingerprint = editor_asset_cooker_t::compute_cook_fingerprint(*descriptor, source_full_path.c_str(), asset->embedded_source, asset->cook_options);
			_manager->set_asset_pending_fingerprint(asset->guid, expected_fingerprint);

			cook_item_t item	  = {};
			item.cook_fn		  = descriptor->cook_fn;
			item.thumbnail_fn	  = descriptor->thumbnail_fn;
			item.cook_user_data	  = descriptor->cook_user_data;
			item.asset_name		  = asset_name;
			item.source_full_path = std::move(source_full_path);
			item.embedded_source  = asset->embedded_source;
			item.cook_options	  = asset->cook_options;
			item.cache_dir		  = cache_dir;
			item.cache_path		  = std::move(cache_path);
			item.asset_guid		  = asset->guid;
			item.thumbnail_guid	  = asset->thumbnail_guid;
			item.fingerprint	  = expected_fingerprint;
			item.thumbnail_mode	  = descriptor->thumbnail_mode;

			const bool enqueued = _pending_cooks.enqueue(std::move(item));
			SFG_ASSERT(enqueued);

			++queued_count;
			++_in_flight_cooks;
			++_cook_batch_total;
		}

		if (queued_count == 0)
			return false;

		ensure_cook_notification();

		if (!_cook_notification_handle.is_null())
		{
			const f32 progress	  = _cook_batch_total != 0 ? math::clamp(static_cast<f32>(_cook_batch_completed) / static_cast<f32>(_cook_batch_total), 0.0f, 1.0f) : 0.0f;
			char	  status[128] = {};
			std::snprintf(status, sizeof(status), "Cooked %u / %u", _cook_batch_completed, _cook_batch_total);

			_cook_displayed_progress = progress;
			copy_status_text(_cook_displayed_status, status);
			notifications.update_work_notification_progress(_cook_notification_handle, progress, status);
		}

		_work_available.store(true, std::memory_order_release);
		_work_available.notify_one();
		return true;
	}

	bool editor_asset_importer_t::is_importing() const
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		return _in_flight_requests > 0;
	}

	bool editor_asset_importer_t::is_busy() const
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		return _in_flight_requests > 0 || _in_flight_cooks > 0;
	}

	void editor_asset_importer_t::flush()
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		while (is_busy())
		{
			tick();
			std::this_thread::yield();
		}

		tick();
	}

	bool editor_asset_importer_t::stage_source_file(const string_t& assets_path, const char* target_directory, const char* asset_name, const char* source_full_path, string_t& out_source_relative, sid_t& out_source_guid, sid_t& out_source_parent_folder_guid)
	{
		const string_t abs_source = file_system_t::get_absolute_path(source_full_path);

		if (!file_system_t::exists(abs_source.c_str()))
		{
			SFG_ERR("import source does not exist: {0}", abs_source.c_str());
			return false;
		}

		string_t rel = make_relative_inside_assets(assets_path, abs_source.c_str());

		if (rel.empty())
		{
			const string_t ext		   = file_system_t::get_file_extension(abs_source);
			string_t	   target_path = normalize_directory(target_directory);
			target_path += asset_name;

			if (!ext.empty())
			{
				target_path += '.';
				target_path += ext;
			}

			if (!file_system_t::copy_file(abs_source.c_str(), target_path.c_str()))
			{
				SFG_ERR("failed to copy import source {0} to {1}", abs_source.c_str(), target_path.c_str());
				return false;
			}

			rel = make_relative_inside_assets(assets_path, target_path.c_str());

			if (rel.empty())
			{
				SFG_ERR("copied import source is outside assets directory: {0}", target_path.c_str());
				return false;
			}
		}

		out_source_relative			  = std::move(rel);
		out_source_guid				  = TO_SID(out_source_relative);
		out_source_parent_folder_guid = compute_parent_folder_guid(out_source_relative);
		return true;
	}

	sid_t editor_asset_importer_t::resolve_or_generate_asset_guid(const char* target_directory, const char* asset_name, bool allow_overwrite)
	{
		if (allow_overwrite && target_directory != nullptr && asset_name != nullptr && editor_directories_t::is_valid_asset_name(asset_name))
		{
			string_t asset_full = normalize_directory(target_directory);
			asset_full += asset_name;
			asset_full += ".sfg_asset";

			if (file_system_t::exists(asset_full.c_str()))
			{
				const string_t		 existing_text = file_system_t::read_file_as_string(asset_full.c_str());
				const nlohmann::json existing_doc  = nlohmann::json::parse(existing_text, nullptr, false);

				if (!existing_doc.is_discarded())
				{
					editor_asset_t existing = {};

					try
					{
						existing_doc.get_to(existing);

						if (existing.guid != NULL_SID)
							return existing.guid;
					}
					catch (const nlohmann::json::exception&)
					{
					}
				}
			}
		}

		return hashing_t::generate_guid64();
	}

	bool editor_asset_importer_t::write_asset_and_emit(const string_t&						  assets_path,
													   const char*							  target_directory,
													   const char*							  asset_name,
													   sid_t								  descriptor,
													   sid_t								  source_guid,
													   const string_t&						  source_relative,
													   sid_t								  source_parent_folder_guid,
													   const string_t&						  embedded_source,
													   const string_t&						  cook_options,
													   const string_t&						  editor_metadata,
													   bool									  allow_overwrite,
													   const editor_asset_import_callbacks_t& callbacks,
													   sid_t*								  out_guid,
													   sid_t								  preset_guid)
	{
		if (!editor_directories_t::is_valid_asset_name(asset_name))
		{
			SFG_ERR("invalid imported asset name: {0}", asset_name != nullptr ? asset_name : "");
			return false;
		}

		string_t asset_full = normalize_directory(target_directory);
		asset_full += asset_name;
		asset_full += ".sfg_asset";

		const bool file_exists = file_system_t::exists(asset_full.c_str());

		if (!allow_overwrite && file_exists)
		{
			SFG_ERR("cannot import asset, file already exists: {0}", asset_full.c_str());
			return false;
		}

		sid_t guid			 = preset_guid;
		sid_t thumbnail_guid = NULL_SID;

		if (allow_overwrite && file_exists)
		{
			const string_t		 existing_text = file_system_t::read_file_as_string(asset_full.c_str());
			const nlohmann::json existing_doc  = nlohmann::json::parse(existing_text, nullptr, false);

			if (!existing_doc.is_discarded())
			{
				editor_asset_t existing = {};

				try
				{
					existing_doc.get_to(existing);

					if (guid == NULL_SID)
						guid = existing.guid;

					thumbnail_guid = existing.thumbnail_guid;
				}
				catch (const nlohmann::json::exception&)
				{
				}
			}
		}

		if (guid == NULL_SID)
			guid = hashing_t::generate_guid64();

		while (thumbnail_guid == NULL_SID || thumbnail_guid == guid)
			thumbnail_guid = hashing_t::generate_guid64();

		const string_t asset_rel = make_relative_inside_assets(assets_path, asset_full.c_str());

		if (asset_rel.empty())
		{
			SFG_ERR("imported asset path is outside assets directory: {0}", asset_full.c_str());
			return false;
		}

		editor_asset_t asset			 = {};
		asset.guid						 = guid;
		asset.thumbnail_guid			 = thumbnail_guid;
		asset.source_guid				 = source_guid;
		asset.descriptor				 = descriptor;
		asset.embedded_source			 = embedded_source;
		asset.cook_options				 = cook_options;
		asset.editor_metadata			 = editor_metadata;
		asset.runtime.relative_path		 = asset_rel;
		asset.runtime.parent_folder_guid = compute_parent_folder_guid(asset_rel);
		asset.runtime.fingerprint		 = 0;
		asset.runtime.is_engine_asset	 = false;

		try
		{
			const nlohmann::json json_data = asset;
			const string_t		 data	   = json_data.dump(4);

			if (!serializer_t::write_to_file(string_view_t(data.data(), data.size()), asset_full.c_str()))
			{
				SFG_ERR("failed to write imported asset {0}", asset_full.c_str());
				return false;
			}
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize imported asset {0}: {1}", asset_full.c_str(), error.what());
			return false;
		}

		if (out_guid != nullptr)
			*out_guid = guid;

		editor_asset_import_result_t result = {};
		result.asset						= std::move(asset);
		result.source_relative_path			= source_relative;
		result.source_guid					= source_guid;
		result.source_parent_folder_guid	= source_parent_folder_guid;

		callbacks.emit_asset(std::move(result));
		return true;
	}

	void editor_asset_importer_t::worker_loop()
	{
#ifdef TRACY_ENABLE
		tracy::SetThreadName("asset_importer");
#endif

		frame_allocator_tls_t::init(IMPORTER_FRAME_ALLOCATOR_SIZE);

		while (true)
		{
			_work_available.wait(false, std::memory_order_acquire);
			_work_available.store(false, std::memory_order_release);

			if (_stop.load(std::memory_order_acquire))
			{
				frame_allocator_tls_t::uninit();
				return;
			}

			bool processed_any = false;

			do
			{
				processed_any = false;

				import_request_t request = {};

				while (_pending_requests.try_dequeue(request))
				{
					processed_any = true;

					if (request.type == request_type_e::stop || _stop.load(std::memory_order_acquire))
					{
						frame_allocator_tls_t::uninit();
						return;
					}

					u32 imported_count = 0;
					u32 failed_count   = 0;

					process_request(request, imported_count, failed_count);
					frame_allocator_tls_t::reset();

					worker_event_t done_ev = {};
					done_ev.type		   = worker_event_type_e::request_finished;
					done_ev.progress	   = 1.0f;
					done_ev.imported_count = imported_count;
					done_ev.failed_count   = failed_count;

					push_worker_event(done_ev);

					request = {};
				}

				cook_item_t cook_item = {};

				while (_pending_cooks.try_dequeue(cook_item))
				{
					processed_any = true;

					if (_stop.load(std::memory_order_acquire))
					{
						frame_allocator_tls_t::uninit();
						return;
					}

					process_cook_item(cook_item);
					frame_allocator_tls_t::reset();

					cook_item = {};
				}
			} while (processed_any);
		}
	}

	void editor_asset_importer_t::process_cook_item(const cook_item_t& item)
	{
		cook_result_t result = {};
		result.asset_guid	 = item.asset_guid;
		result.fingerprint	 = item.fingerprint;
		copy_status_text(result.asset_name, item.asset_name.c_str());

		const editor_asset_cook_context_t ctx = {
			.asset_name		  = item.asset_name.c_str(),
			.source_full_path = item.source_full_path.c_str(),
			.embedded_source  = &item.embedded_source,
			.cook_options	  = &item.cook_options,
			.user_data		  = item.cook_user_data,
			.asset_guid		  = item.asset_guid,
		};

		result.success = editor_asset_cooker_t::cook_to_cache(item.cook_fn, ctx, item.fingerprint, item.cache_dir.c_str(), item.cache_path.c_str());

		if (result.success && item.thumbnail_mode == editor_asset_thumbnail_mode_e::cpu_generated && item.thumbnail_fn != nullptr && item.thumbnail_guid != NULL_SID)
			editor_asset_thumbnailer_t::generate_and_save_cpu_thumbnail(item.thumbnail_fn, ctx, item.thumbnail_guid, item.fingerprint, item.cache_dir.c_str());

		push_completed_cook(result);
	}

	void editor_asset_importer_t::process_request(const import_request_t& request, u32& out_imported_count, u32& out_failed_count)
	{
		out_imported_count = 0;
		out_failed_count   = 0;

		const size_t total = request.items.size();

		for (size_t i = 0; i < total; ++i)
		{
			if (_stop.load(std::memory_order_acquire))
				break;

			const f32 base = total != 0 ? static_cast<f32>(i) / static_cast<f32>(total) : 0.0f;
			const f32 span = total != 0 ? 1.0f / static_cast<f32>(total) : 1.0f;

			if (import_single_item(request, request.items[i], base, span))
				++out_imported_count;
			else
				++out_failed_count;

			frame_allocator_tls_t::reset();
		}
	}

	bool editor_asset_importer_t::import_single_item(const import_request_t& request, const import_item_t& item, f32 progress_base, f32 progress_span)
	{
		const string_t abs_source = file_system_t::get_absolute_path(item.source_path.c_str());

		if (!file_system_t::exists(abs_source.c_str()))
		{
			SFG_ERR("import source does not exist: {0}", abs_source.c_str());
			return false;
		}

		sub_progress_context_t sub_ctx = {
			.importer	   = this,
			.progress_base = progress_base,
			.progress_span = progress_span,
		};

		const editor_asset_import_callbacks_t callbacks = {
			.on_asset_imported =
				[](editor_asset_import_result_t&& result, void* user_data) {
					sub_progress_context_t& ctx = *static_cast<sub_progress_context_t*>(user_data);
					ctx.importer->push_completed_asset(std::move(result));
				},
			.on_progress =
				[](f32 local_progress, const char* status, void* user_data) {
					sub_progress_context_t& ctx = *static_cast<sub_progress_context_t*>(user_data);
					ctx.importer->push_progress_event(ctx.progress_base + math::clamp(local_progress, 0.0f, 1.0f) * ctx.progress_span, status);
				},
			.user_data = &sub_ctx,
		};

		if (item.descriptor.custom_import != nullptr)
		{
			const editor_asset_import_context_t ctx = {
				.assets_path					= &request.assets_path,
				.target_directory				= request.target_directory.c_str(),
				.source_full_path				= abs_source.c_str(),
				.default_lit_shader_source_path = request.default_lit_shader_source_path.c_str(),
				.options_json					= &item.options_json,
				.callbacks						= &callbacks,
				.user_data						= item.descriptor.user_data,
			};

			return item.descriptor.custom_import(ctx);
		}

		if (item.descriptor.target_asset_type == NULL_SID)
		{
			SFG_ERR("import descriptor {0} has neither custom_import nor target_asset_type", item.descriptor.id);
			return false;
		}

		const string_t asset_name = file_system_t::get_filename_from_path(abs_source);

		if (!editor_directories_t::is_valid_asset_name(asset_name.c_str()))
		{
			SFG_ERR("invalid imported asset name: {0}", asset_name.c_str());
			return false;
		}

		string_t status = "Importing ";
		status += item.descriptor.display_name[0] != '\0' ? item.descriptor.display_name : "asset";
		status += ": ";
		status += asset_name;
		callbacks.report_progress(0.1f, status.c_str());

		string_t source_rel			= {};
		sid_t	 source_guid		= NULL_SID;
		sid_t	 source_parent_guid = NULL_SID;

		if (!stage_source_file(request.assets_path, request.target_directory.c_str(), asset_name.c_str(), abs_source.c_str(), source_rel, source_guid, source_parent_guid))
			return false;

		string_t embedded_source = {};

		if (item.descriptor.build_embedded_source != nullptr)
		{
			string_t staged_full = normalize_directory(request.assets_path.c_str());
			staged_full += source_rel;
			file_system_t::fix_path(staged_full);

			if (!item.descriptor.build_embedded_source(staged_full.c_str(), item.options_json, embedded_source, item.descriptor.user_data))
			{
				SFG_ERR("failed to build embedded source for {0}", staged_full.c_str());
				return false;
			}
		}

		if (!write_asset_and_emit(request.assets_path, request.target_directory.c_str(), asset_name.c_str(), item.descriptor.target_asset_type, source_guid, source_rel, source_parent_guid, embedded_source, item.options_json, {}, false, callbacks))
			return false;

		callbacks.report_progress(1.0f, status.c_str());
		return true;
	}

	void editor_asset_importer_t::push_completed_asset(editor_asset_import_result_t&& result)
	{
		const bool enqueued = _completed_assets.enqueue(std::move(result));
		SFG_ASSERT(enqueued);
		_pending_completed_assets.fetch_add(1, std::memory_order_release);
	}

	void editor_asset_importer_t::push_worker_event(const worker_event_t& ev)
	{
		const bool enqueued = _worker_events.enqueue(ev);
		SFG_ASSERT(enqueued);
		_pending_worker_events.fetch_add(1, std::memory_order_release);
	}

	void editor_asset_importer_t::push_progress_event(f32 progress, const char* status)
	{
		worker_event_t ev = {};
		ev.type			  = worker_event_type_e::progress;
		ev.progress		  = math::clamp(progress, 0.0f, 1.0f);
		copy_status_text(ev.status, status);

		push_worker_event(ev);
	}

	void editor_asset_importer_t::push_completed_cook(const cook_result_t& result)
	{
		const bool enqueued = _completed_cooks.enqueue(result);
		SFG_ASSERT(enqueued);
		_pending_completed_cooks.fetch_add(1, std::memory_order_release);
	}
}
