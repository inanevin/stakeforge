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

#include "editor/assets/editor_asset_operations.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_project.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/string_view.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cctype>
#include <filesystem>

namespace sfg
{
	namespace
	{
		constexpr u32 ASSET_ACTION_LISTENER_MAX = 64;

		struct batch_issue_t
		{
			string_t first_name = {};
			u32		 count		= 0;

			void record(const string_t& name)
			{
				if (count == 0)
					first_name = name;

				++count;
			}
		};

		void push_operation_notification(editor_notification_severity_e severity, const char* fmt, const char* name)
		{
			char msg[256] = {};
			std::snprintf(msg, sizeof(msg), fmt, name != nullptr && name[0] != '\0' ? name : "asset");

			editor_notification_controller_t::get().push_log_notification({
				.message  = msg,
				.severity = severity,
			});
		}

		void push_batch_notification(const batch_issue_t& issue, editor_notification_severity_e severity, const char* single_fmt, const char* plural_fmt)
		{
			if (issue.count == 0)
				return;

			char msg[256] = {};

			if (issue.count == 1)
				std::snprintf(msg, sizeof(msg), single_fmt, !issue.first_name.empty() ? issue.first_name.c_str() : "asset");
			else
				std::snprintf(msg, sizeof(msg), plural_fmt, issue.count);

			editor_notification_controller_t::get().push_log_notification({
				.message  = msg,
				.severity = severity,
			});
		}

		string_t make_relative_entry_path(const string_t& assets_path, const std::filesystem::path& entry_path)
		{
			string_t full_path = entry_path.lexically_normal().string();
			file_system_t::fix_path(full_path);

			string_t relative_path = file_system_t::get_relative(assets_path.c_str(), full_path.c_str());
			file_system_t::fix_path(relative_path);

			while (!relative_path.empty() && relative_path.back() == '/')
				relative_path.pop_back();

			if (relative_path == ".")
				relative_path.resize(0);

			return relative_path;
		}

		sid_t compute_parent_folder_guid(const string_t& relative_path)
		{
			const size_t slash = relative_path.rfind('/');

			if (slash == string_t::npos || slash == 0)
				return NULL_SID;

			return TO_SID(string_view_t(relative_path.data(), slash));
		}

		sid_t hash_lower_extension(const char* begin, size_t len)
		{
			char   buffer[64] = {};
			size_t copy_len	  = len < sizeof(buffer) - 1 ? len : sizeof(buffer) - 1;

			for (size_t i = 0; i < copy_len; ++i)
				buffer[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(begin[i])));

			return hashing_t::to_sid(static_cast<const char*>(buffer));
		}

		bool contains_sid(const frame_vector_t<sid_t>& values, sid_t target)
		{
			for (sid_t value : values)
			{
				if (value == target)
					return true;
			}

			return false;
		}

		bool is_same_or_descendant_path(const string_t& path, const string_t& folder_prefix)
		{
			if (path == folder_prefix)
				return true;

			return path.size() > folder_prefix.size() && path.compare(0, folder_prefix.size(), folder_prefix) == 0 && path[folder_prefix.size()] == '/';
		}

		bool is_strict_descendant_path(const string_t& path, const string_t& folder_prefix)
		{
			return path.size() > folder_prefix.size() && path.compare(0, folder_prefix.size(), folder_prefix) == 0 && path[folder_prefix.size()] == '/';
		}

		string_t get_leaf_name(const string_t& relative_path)
		{
			const size_t slash = relative_path.rfind('/');

			if (slash == string_t::npos)
				return relative_path;

			return relative_path.substr(slash + 1);
		}

		void make_cache_path(const string_t& cache_path, sid_t guid, string_t& out_path)
		{
			char  guid_text[32] = {};
			char* guid_text_cur = guid_text;

			if (!char_util::append_u64(guid_text_cur, guid_text + sizeof(guid_text), guid))
				SFG_ASSERT(false);

			out_path = cache_path;
			out_path += guid_text;
			out_path += ".sfg_bin";
		}

		bool read_scanned_asset(const string_t& path, nlohmann::json& doc, editor_asset_t& asset)
		{
			const string_t text = file_system_t::read_file_as_string(path.c_str());
			doc					= nlohmann::json::parse(text, nullptr, false);

			if (doc.is_discarded())
			{
				SFG_ERR("failed to parse asset {0}", path);
				return false;
			}

			try
			{
				doc.get_to(asset);
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to deserialize asset {0}: {1}", path, error.what());
				return false;
			}

			if (asset.guid == NULL_SID)
			{
				SFG_ERR("asset {0} has an invalid guid", path);
				return false;
			}

			return true;
		}

		bool write_asset_file(const char* full_path, const editor_asset_t& asset)
		{
			try
			{
				const nlohmann::json json_data = asset;
				const string_t		 data	   = json_data.dump(4);

				return serializer_t::write_to_file(full_path, string_view_t(data.data(), data.size()));
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to serialize asset {0}: {1}", full_path, error.what());
				return false;
			}
		}

		void collect_unique_root_folder_paths(const hash_map_t<sid_t, editor_asset_folder_t>& table_folders, span_t<const sid_t> folder_guids, sid_t skip_parent_guid, bool use_skip_parent, frame_vector_t<string_t>& out_root_paths, bool& out_had_engine_folder)
		{
			out_had_engine_folder = false;

			frame_vector_t<sid_t> unique_roots = {};
			unique_roots.reserve(folder_guids.size);

			for (size_t i = 0; i < folder_guids.size; ++i)
			{
				const sid_t guid = folder_guids.data[i];

				if (guid == NULL_SID || contains_sid(unique_roots, guid))
					continue;

				const auto folder_it = table_folders.find(guid);

				if (folder_it == table_folders.end() || folder_it->second.relative_path.empty())
					continue;

				if (folder_it->second.is_engine_asset)
				{
					out_had_engine_folder = true;
					continue;
				}

				if (use_skip_parent && folder_it->second.parent_folder_guid == skip_parent_guid)
					continue;

				unique_roots.push_back(guid);
			}

			out_root_paths.reserve(unique_roots.size());

			for (sid_t candidate : unique_roots)
			{
				const string_t& candidate_path = table_folders.at(candidate).relative_path;
				bool			is_nested	   = false;

				for (sid_t other : unique_roots)
				{
					if (other == candidate)
						continue;

					if (is_strict_descendant_path(candidate_path, table_folders.at(other).relative_path))
					{
						is_nested = true;
						break;
					}
				}

				if (!is_nested)
					out_root_paths.push_back(candidate_path);
			}
		}

		template <typename fn_t> void for_each_directory_entry(const char* scan_root, bool recursive, fn_t&& fn)
		{
			std::error_code ec = {};

			if (recursive)
			{
				std::filesystem::recursive_directory_iterator it(scan_root, std::filesystem::directory_options::skip_permission_denied, ec);

				if (ec)
				{
					SFG_ERR("failed to scan directory recursively {0}: {1}", scan_root, ec.message());
					return;
				}

				const std::filesystem::recursive_directory_iterator end = {};

				for (; !ec && it != end; it.increment(ec))
					fn(*it);
			}
			else
			{
				std::filesystem::directory_iterator it(scan_root, std::filesystem::directory_options::skip_permission_denied, ec);

				if (ec)
				{
					SFG_ERR("failed to scan directory {0}: {1}", scan_root, ec.message());
					return;
				}

				const std::filesystem::directory_iterator end = {};

				for (; !ec && it != end; it.increment(ec))
					fn(*it);
			}
		}
	}

	void editor_asset_operations_t::init(editor_asset_manager_t& manager)
	{
		_manager = &manager;
		_action_listeners.init(ASSET_ACTION_LISTENER_MAX);
	}

	void editor_asset_operations_t::uninit()
	{
		_action_listeners.uninit();
		_manager = nullptr;
	}

	bool editor_asset_operations_t::resolve_scan_root(const string_t& assets_path, sid_t parent_folder_guid, bool recursive, string_t& out_scan_root, bool& out_recursive) const
	{
		SFG_ASSERT(_manager != nullptr);

		if (assets_path.empty() || !file_system_t::exists(assets_path.c_str()))
			return false;

		if (parent_folder_guid == NULL_SID)
		{
			out_scan_root = assets_path;
			out_recursive = true;
			return true;
		}

		const auto folder_it = _manager->_table_folders.find(parent_folder_guid);

		if (folder_it == _manager->_table_folders.end() || folder_it->second.is_engine_asset)
			return false;

		out_scan_root = assets_path;
		out_scan_root += folder_it->second.relative_path;

		if (!file_system_t::exists(out_scan_root.c_str()) || !file_system_t::is_directory(out_scan_root.c_str()))
			return false;

		out_recursive = recursive;
		return true;
	}

	void editor_asset_operations_t::rescan_folders(sid_t parent_folder_guid, bool recursive)
	{
		SFG_ASSERT(_manager != nullptr);

		const string_t& assets_path	 = editor_project_t::get()._runtime.assets_path;
		string_t		scan_root	 = {};
		bool			do_recursive = true;

		if (!resolve_scan_root(assets_path, parent_folder_guid, recursive, scan_root, do_recursive))
			return;

		for_each_directory_entry(scan_root.c_str(), do_recursive, [&](const std::filesystem::directory_entry& entry) {
			std::error_code ec = {};

			if (!entry.is_directory(ec) || ec)
				return;

			string_t relative_path = make_relative_entry_path(assets_path, entry.path());

			if (relative_path.empty())
				return;

			const sid_t folder_guid = TO_SID(relative_path);
			const sid_t parent_guid = compute_parent_folder_guid(relative_path);
			auto [it, inserted]		= _manager->_table_folders.try_emplace(folder_guid);

			if (inserted)
			{
				it->second.relative_path	  = std::move(relative_path);
				it->second.parent_folder_guid = parent_guid;
				it->second.is_engine_asset	  = false;
			}
			else if (!it->second.is_engine_asset)
			{
				if (it->second.relative_path != relative_path)
					it->second.relative_path = std::move(relative_path);

				if (it->second.parent_folder_guid != parent_guid)
					it->second.parent_folder_guid = parent_guid;
			}
		});
	}

	void editor_asset_operations_t::purge_folders()
	{
		SFG_ASSERT(_manager != nullptr);

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return;

		string_t full_path = {};

		for (auto it = _manager->_table_folders.begin(); it != _manager->_table_folders.end();)
		{
			if (it->second.is_engine_asset)
			{
				++it;
				continue;
			}

			full_path = assets_path;
			full_path += it->second.relative_path;

			if (it->second.relative_path.empty() || !file_system_t::exists(full_path.c_str()) || !file_system_t::is_directory(full_path.c_str()))
				it = _manager->_table_folders.erase(it);
			else
				++it;
		}
	}

	void editor_asset_operations_t::rescan_sources(sid_t parent_folder_guid, bool recursive)
	{
		SFG_ASSERT(_manager != nullptr);

		const string_t& assets_path	 = editor_project_t::get()._runtime.assets_path;
		string_t		scan_root	 = {};
		bool			do_recursive = true;

		if (!resolve_scan_root(assets_path, parent_folder_guid, recursive, scan_root, do_recursive))
			return;

		frame_vector_t<sid_t> allowed_extensions = {};
		allowed_extensions.reserve(_manager->_table_descriptors.size());

		for (const auto& pair : _manager->_table_descriptors)
		{
			const editor_asset_descriptor_t& descriptor = pair.second;

			if (!descriptor.file_source || descriptor.extension[0] == '\0')
				continue;

			const char* cursor = descriptor.extension;

			while (*cursor != '\0')
			{
				const char* start = cursor;

				while (*cursor != '\0' && *cursor != ';')
					++cursor;

				const size_t len = static_cast<size_t>(cursor - start);

				if (len != 0)
				{
					const sid_t ext_sid = hash_lower_extension(start, len);

					if (!contains_sid(allowed_extensions, ext_sid))
						allowed_extensions.push_back(ext_sid);
				}

				if (*cursor == ';')
					++cursor;
			}
		}

		if (allowed_extensions.empty())
			return;

		for_each_directory_entry(scan_root.c_str(), do_recursive, [&](const std::filesystem::directory_entry& entry) {
			std::error_code ec = {};

			if (!entry.is_regular_file(ec) || ec)
				return;

			string_t relative_path = make_relative_entry_path(assets_path, entry.path());

			if (relative_path.empty())
				return;

			const string_t ext = file_system_t::get_file_extension(relative_path);

			if (ext.empty())
				return;

			const sid_t ext_sid = hash_lower_extension(ext.data(), ext.size());

			if (!contains_sid(allowed_extensions, ext_sid))
				return;

			const sid_t source_guid = TO_SID(relative_path);
			const sid_t parent_guid = compute_parent_folder_guid(relative_path);
			auto [it, inserted]		= _manager->_table_sources.try_emplace(source_guid);

			if (inserted)
			{
				it->second.relative_path	  = std::move(relative_path);
				it->second.parent_folder_guid = parent_guid;
				it->second.ref_count		  = count_source_references(source_guid);
				it->second.is_engine_asset	  = false;
			}
			else if (!it->second.is_engine_asset)
			{
				if (it->second.relative_path != relative_path)
					it->second.relative_path = std::move(relative_path);

				if (it->second.parent_folder_guid != parent_guid)
					it->second.parent_folder_guid = parent_guid;
			}
		});
	}

	void editor_asset_operations_t::purge_sources()
	{
		SFG_ASSERT(_manager != nullptr);

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return;

		string_t full_path = {};

		for (auto it = _manager->_table_sources.begin(); it != _manager->_table_sources.end();)
		{
			if (it->second.is_engine_asset)
			{
				++it;
				continue;
			}

			full_path = assets_path;
			full_path += it->second.relative_path;

			if (it->second.relative_path.empty() || !file_system_t::exists(full_path.c_str()) || file_system_t::is_directory(full_path.c_str()))
				it = _manager->_table_sources.erase(it);
			else
				++it;
		}
	}

	void editor_asset_operations_t::rescan_assets(sid_t parent_folder_guid, bool recursive, frame_vector_t<sid_t>* out_added)
	{
		SFG_ASSERT(_manager != nullptr);

		const string_t& assets_path	 = editor_project_t::get()._runtime.assets_path;
		string_t		scan_root	 = {};
		bool			do_recursive = true;

		if (!resolve_scan_root(assets_path, parent_folder_guid, recursive, scan_root, do_recursive))
			return;

		constexpr sid_t ASSET_EXT_SID = "sfg_asset"_hs;
		string_t		full_path	  = {};
		const auto&		assets		  = _manager->get_assets();
		const bool		initial_scan  = std::none_of(assets.begin(), assets.end(), [](const auto& pair) { return !pair.second.runtime.is_engine_asset; });

		for_each_directory_entry(scan_root.c_str(), do_recursive, [&](const std::filesystem::directory_entry& entry) {
			std::error_code ec = {};

			if (!entry.is_regular_file(ec) || ec)
				return;

			string_t relative_path = make_relative_entry_path(assets_path, entry.path());

			if (relative_path.empty())
				return;

			const string_t ext = file_system_t::get_file_extension(relative_path);

			if (ext.empty() || hash_lower_extension(ext.data(), ext.size()) != ASSET_EXT_SID)
				return;

			full_path = assets_path;
			full_path += relative_path;

			nlohmann::json doc	 = {};
			editor_asset_t asset = {};

			if (!read_scanned_asset(full_path, doc, asset))
				return;

			asset.runtime.parent_folder_guid = compute_parent_folder_guid(relative_path);
			asset.runtime.relative_path		 = std::move(relative_path);
			const auto existing_it			 = _manager->_table_assets.find(asset.guid);

			if (existing_it != _manager->_table_assets.end())
			{
				editor_asset_runtime_t& existing = existing_it->second.runtime;

				if (existing.is_engine_asset || existing.relative_path == asset.runtime.relative_path)
					return;

				const string_t existing_path = assets_path + existing.relative_path;
				const bool	   exists		 = std::filesystem::exists(existing_path, ec);
				const bool	   same_file	 = exists && std::filesystem::equivalent(existing_path, entry.path(), ec);

				if (ec)
				{
					SFG_ERR("failed to compare asset paths {0} and {1}: {2}", existing_path, full_path, ec.message());
					return;
				}

				if (!exists || same_file)
				{
					existing.relative_path		= std::move(asset.runtime.relative_path);
					existing.parent_folder_guid = asset.runtime.parent_folder_guid;
					return;
				}

				// a copy can appear before the original during the first scan
				const bool discovered_together = initial_scan || (out_added != nullptr && contains_sid(*out_added, asset.guid));

				if (discovered_together)
				{
					const u64  existing_time   = file_system_t::get_creation_ticks(existing_path);
					const u64  incoming_time   = file_system_t::get_creation_ticks(entry.path());
					const bool same_time	   = incoming_time == existing_time || incoming_time == 0 || existing_time == 0;
					const bool shorter_path	   = full_path.size() < existing_path.size();
					const bool prefer_incoming = same_time ? shorter_path : incoming_time < existing_time;

					if (prefer_incoming)
					{
						const sid_t guid	  = asset.guid;
						string_t	copy_path = std::move(existing.relative_path);
						_manager->remove_asset(guid);
						_manager->insert_asset(std::move(asset));

						full_path = existing_path;
						asset	  = {};

						if (!read_scanned_asset(full_path, doc, asset))
							return;

						if (asset.guid != guid)
							return;

						asset.runtime.parent_folder_guid = compute_parent_folder_guid(copy_path);
						asset.runtime.relative_path		 = std::move(copy_path);
					}
				}

				asset.guid			  = generate_unique_guid();
				asset.thumbnail_guid  = generate_unique_guid(asset.guid);
				doc["guid"]			  = asset.guid;
				doc["thumbnail_guid"] = asset.thumbnail_guid;

				const string_t			contents = doc.dump(4);
				const serialized_file_t file	 = {.contents = contents, .path = full_path.c_str()};

				if (!serializer_t::write_files_transactional({.data = &file, .size = 1}))
					return;
			}

			const sid_t inserted_guid = asset.guid;

			if (_manager->insert_asset(std::move(asset)) && out_added != nullptr)
				out_added->push_back(inserted_guid);
		});
	}

	void editor_asset_operations_t::purge_assets(frame_vector_t<sid_t>* out_removed)
	{
		SFG_ASSERT(_manager != nullptr);

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return;

		string_t full_path = {};

		for (auto it = _manager->_table_assets.begin(); it != _manager->_table_assets.end();)
		{
			if (it->second.runtime.is_engine_asset)
			{
				++it;
				continue;
			}

			full_path = assets_path;
			full_path += it->second.runtime.relative_path;

			if (it->second.runtime.relative_path.empty() || !file_system_t::exists(full_path.c_str()) || file_system_t::is_directory(full_path.c_str()))
			{
				const sid_t removed_guid = it->first;

				if (_manager->is_file_source_asset(it->second))
					_manager->decrement_source_ref(it->second.source_guid);

				it = _manager->_table_assets.erase(it);

				if (out_removed != nullptr)
					out_removed->push_back(removed_guid);
			}
			else
				++it;
		}
	}

	bool editor_asset_operations_t::is_source_protected(const editor_asset_source_t& source) const
	{
		SFG_ASSERT(_manager != nullptr);

		if (source.is_engine_asset)
			return true;

		if (source.parent_folder_guid != NULL_SID)
		{
			const auto folder_it = _manager->_table_folders.find(source.parent_folder_guid);

			if (folder_it != _manager->_table_folders.end())
			{
				const string_t& folder_rel = folder_it->second.relative_path;

				if (folder_rel == "_game_assets" || folder_rel.find("_game_assets/") != string_t::npos)
					return true;
			}
		}

		return source.relative_path.find("_game_assets/") != string_t::npos;
	}

	u32 editor_asset_operations_t::count_source_references(sid_t source_guid) const
	{
		SFG_ASSERT(_manager != nullptr);

		if (source_guid == NULL_SID)
			return 0;

		u32 count = 0;

		for (const auto& pair : _manager->_table_assets)
		{
			if (pair.second.source_guid == source_guid && _manager->is_file_source_asset(pair.second))
				++count;
		}

		return count;
	}

	sid_t editor_asset_operations_t::generate_unique_guid(sid_t exclude_guid) const
	{
		SFG_ASSERT(_manager != nullptr);

		sid_t guid		= NULL_SID;
		bool  collision = false;

		do
		{
			guid	  = hashing_t::generate_guid64();
			collision = guid == NULL_SID || guid == exclude_guid || _manager->_table_assets.find(guid) != _manager->_table_assets.end();

			if (!collision)
			{
				for (const auto& pair : _manager->_table_assets)
				{
					if (pair.second.thumbnail_guid == guid)
					{
						collision = true;
						break;
					}
				}
			}
		} while (collision);

		return guid;
	}

	void editor_asset_operations_t::on_assets_action(editor_asset_action_e action, span_t<const sid_t> asset_guids)
	{
		SFG_ASSERT(_manager != nullptr);

		for (auto it = _action_listeners.begin_handle(); it != _action_listeners.end_handle(); ++it)
		{
			const editor_asset_action_listener_handle_t handle	 = *it;
			const editor_asset_action_listener_t&		listener = _action_listeners.get(handle);

			if (listener.on_assets_action != nullptr)
				listener.on_assets_action(*_manager, action, asset_guids, listener.user_data);
		}
	}

	editor_asset_action_listener_handle_t editor_asset_operations_t::add_action_listener(editor_asset_action_listener_fn on_assets_action, void* user_data)
	{
		SFG_ASSERT(on_assets_action != nullptr);

		const editor_asset_action_listener_handle_t handle	 = _action_listeners.emplace();
		editor_asset_action_listener_t&				listener = _action_listeners.get(handle);
		listener.on_assets_action							 = on_assets_action;
		listener.user_data									 = user_data;

		return handle;
	}

	void editor_asset_operations_t::remove_action_listener(editor_asset_action_listener_handle_t handle)
	{
		if (_action_listeners.is_valid(handle))
			_action_listeners.remove(handle);
	}

	void editor_asset_operations_t::notify_assets_action(editor_asset_action_e action, span_t<const sid_t> asset_guids)
	{
		on_assets_action(action, asset_guids);
	}

	bool editor_asset_operations_t::create_folder(sid_t parent_folder_guid, const char* name, sid_t* out_guid)
	{
		SFG_ASSERT(_manager != nullptr);

		if (!editor_directories_t::is_valid_asset_name(name))
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		string_t parent_rel = {};

		if (parent_folder_guid != NULL_SID)
		{
			const auto folder_it = _manager->_table_folders.find(parent_folder_guid);

			if (folder_it == _manager->_table_folders.end() || folder_it->second.is_engine_asset)
				return false;

			parent_rel = folder_it->second.relative_path;
		}

		string_t folder_rel = parent_rel;

		if (!folder_rel.empty())
			folder_rel += '/';

		folder_rel += name;

		string_t folder_full = assets_path;
		folder_full += folder_rel;

		if (file_system_t::exists(folder_full.c_str()))
		{
			SFG_ERR("cannot create folder, path already exists: {0}", folder_full);
			push_operation_notification(editor_notification_severity_e::error, "Cannot create folder '%s': already exists.", name);
			return false;
		}

		if (!file_system_t::ensure_directory(folder_full.c_str()))
		{
			SFG_ERR("failed to create folder: {0}", folder_full);
			push_operation_notification(editor_notification_severity_e::error, "Failed to create folder '%s'.", name);
			return false;
		}

		const sid_t folder_guid = TO_SID(folder_rel);
		_manager->_table_folders.emplace(folder_guid, editor_asset_folder_t{.relative_path = std::move(folder_rel), .parent_folder_guid = parent_folder_guid, .is_engine_asset = false});

		if (out_guid != nullptr)
			*out_guid = folder_guid;

		return true;
	}

	bool editor_asset_operations_t::create_asset(const editor_asset_create_desc_t& desc, sid_t* out_guid)
	{
		SFG_ASSERT(_manager != nullptr);

		if (desc.descriptor == NULL_SID || !editor_directories_t::is_valid_asset_name(desc.name))
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		string_t target_folder_rel = {};

		if (desc.parent_folder_guid != NULL_SID)
		{
			const auto folder_it = _manager->_table_folders.find(desc.parent_folder_guid);

			if (folder_it == _manager->_table_folders.end() || folder_it->second.is_engine_asset)
				return false;

			target_folder_rel = folder_it->second.relative_path;
		}

		string_t target_folder_full = assets_path;
		target_folder_full += target_folder_rel;

		if (!file_system_t::exists(target_folder_full.c_str()) || !file_system_t::is_directory(target_folder_full.c_str()))
			return false;

		string_t asset_rel = target_folder_rel;

		if (!asset_rel.empty())
			asset_rel += '/';

		asset_rel += desc.name;
		asset_rel += ".sfg_asset";

		string_t asset_full = assets_path;
		asset_full += asset_rel;

		const bool file_exists = file_system_t::exists(asset_full.c_str());

		if (!desc.allow_overwrite && file_exists)
		{
			SFG_ERR("cannot create asset, file already exists: {0}", asset_full);
			push_operation_notification(editor_notification_severity_e::error, "Cannot create asset '%s': file already exists.", desc.name);
			return false;
		}

		sid_t existing_guid			  = NULL_SID;
		sid_t existing_thumbnail_guid = NULL_SID;

		if (desc.allow_overwrite)
		{
			for (const auto& pair : _manager->_table_assets)
			{
				if (!pair.second.runtime.is_engine_asset && pair.second.runtime.relative_path == asset_rel)
				{
					existing_guid			= pair.second.guid;
					existing_thumbnail_guid = pair.second.thumbnail_guid;
					break;
				}
			}

			if (existing_guid == NULL_SID && file_exists)
			{
				const string_t		 existing_text = file_system_t::read_file_as_string(asset_full.c_str());
				const nlohmann::json existing_doc  = nlohmann::json::parse(existing_text, nullptr, false);

				if (!existing_doc.is_discarded())
				{
					editor_asset_t existing_asset = {};

					try
					{
						existing_doc.get_to(existing_asset);
						existing_guid			= existing_asset.guid;
						existing_thumbnail_guid = existing_asset.thumbnail_guid;
					}
					catch (const nlohmann::json::exception&)
					{
					}
				}
			}

			if (desc.guid != NULL_SID)
			{
				const auto forced_it = _manager->_table_assets.find(desc.guid);

				if (forced_it != _manager->_table_assets.end())
				{
					if (forced_it->second.runtime.is_engine_asset)
					{
						SFG_WARN("cannot overwrite read-only engine asset {0}", desc.guid);
						push_operation_notification(editor_notification_severity_e::warning, "Cannot overwrite read-only engine asset '%s'.", desc.name);
						return false;
					}

					if (existing_thumbnail_guid == NULL_SID)
						existing_thumbnail_guid = forced_it->second.thumbnail_guid;
				}
			}
		}

		sid_t	 source_guid		= desc.source_guid;
		bool	 copied_source		= false;
		string_t copied_source_full = {};

		if (desc.source_template_full_path != nullptr && desc.source_template_full_path[0] != '\0')
		{
			if (desc.source_extension == nullptr || desc.source_extension[0] == '\0' || !file_system_t::exists(desc.source_template_full_path))
			{
				SFG_ERR("cannot create asset, source template missing: {0}", desc.source_template_full_path);
				push_operation_notification(editor_notification_severity_e::error, "Cannot create asset '%s': source template is missing.", desc.name);
				return false;
			}

			string_t source_rel = {};
			u64		 suffix		= 0;

			while (true)
			{
				source_rel = target_folder_rel;

				if (!source_rel.empty())
					source_rel += '/';

				source_rel += desc.name;

				if (suffix > 0)
				{
					char  suffix_text[32] = {};
					char* suffix_cur	  = suffix_text;

					if (!char_util::append_u64(suffix_cur, suffix_text + sizeof(suffix_text), suffix))
						SFG_ASSERT(false);

					source_rel += '_';
					source_rel += suffix_text;
				}

				source_rel += '.';
				source_rel += desc.source_extension;

				copied_source_full = assets_path;
				copied_source_full += source_rel;

				if (!file_system_t::exists(copied_source_full.c_str()))
					break;

				++suffix;
			}

			if (!file_system_t::copy_file(desc.source_template_full_path, copied_source_full.c_str()))
			{
				SFG_ERR("failed to copy asset source template {0} to {1}", desc.source_template_full_path, copied_source_full);
				push_operation_notification(editor_notification_severity_e::error, "Failed to copy source template for asset '%s'.", desc.name);
				return false;
			}

			source_guid = TO_SID(source_rel);

			auto [source_it, source_inserted]	 = _manager->_table_sources.try_emplace(source_guid);
			source_it->second.relative_path		 = std::move(source_rel);
			source_it->second.parent_folder_guid = desc.parent_folder_guid;
			source_it->second.is_engine_asset	 = false;

			if (source_inserted)
				source_it->second.ref_count = 0;

			copied_source = true;
		}

		const sid_t resolved_guid			= desc.guid != NULL_SID ? desc.guid : (existing_guid != NULL_SID ? existing_guid : generate_unique_guid());
		const sid_t resolved_thumbnail_guid = (existing_thumbnail_guid != NULL_SID && existing_thumbnail_guid != resolved_guid) ? existing_thumbnail_guid : generate_unique_guid(resolved_guid);

		editor_asset_t asset			 = {};
		asset.guid						 = resolved_guid;
		asset.thumbnail_guid			 = resolved_thumbnail_guid;
		asset.source_guid				 = source_guid;
		asset.descriptor				 = desc.descriptor;
		asset.embedded_source			 = desc.embedded_source;
		asset.cook_options				 = desc.cook_options;
		asset.editor_metadata			 = desc.editor_metadata;
		asset.runtime.relative_path		 = std::move(asset_rel);
		asset.runtime.parent_folder_guid = desc.parent_folder_guid;
		asset.runtime.fingerprint		 = 0;
		asset.runtime.is_engine_asset	 = false;

		if (!write_asset_file(asset_full.c_str(), asset))
		{
			if (copied_source)
			{
				if (file_system_t::exists(copied_source_full.c_str()))
					file_system_t::delete_file(copied_source_full.c_str());

				_manager->_table_sources.erase(source_guid);
			}

			push_operation_notification(editor_notification_severity_e::error, "Failed to write asset '%s'.", desc.name);
			return false;
		}

		const sid_t created_guid = asset.guid;

		if (desc.allow_overwrite)
		{
			if (existing_guid != NULL_SID && existing_guid != created_guid)
				_manager->remove_asset(existing_guid);

			if (_manager->_table_assets.find(created_guid) != _manager->_table_assets.end())
				_manager->remove_asset(created_guid);
		}

		_manager->insert_asset(std::move(asset));

		if (out_guid != nullptr)
			*out_guid = created_guid;

		on_assets_action(editor_asset_action_e::created, {.data = &created_guid, .size = 1});
		enqueue_cook_for_cookable({.data = &created_guid, .size = 1});

		return true;
	}

	bool editor_asset_operations_t::delete_assets(span_t<const sid_t> asset_guids)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0)
			return true;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;
		const string_t& cache_path	= editor_project_t::get()._runtime.cache_path;

		if (assets_path.empty())
			return false;

		frame_vector_t<sid_t> processed_guids = {};
		processed_guids.reserve(asset_guids.size);

		frame_vector_t<sid_t> deleted_guids = {};
		deleted_guids.reserve(asset_guids.size);

		string_t	  full_path				= {};
		bool		  all_deleted			= true;
		batch_issue_t read_only_issues		= {};
		batch_issue_t delete_failed_issues	= {};
		batch_issue_t cleanup_failed_issues = {};

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t guid = asset_guids.data[i];

			if (guid == NULL_SID || contains_sid(processed_guids, guid))
				continue;

			processed_guids.push_back(guid);

			const auto asset_it = _manager->_table_assets.find(guid);

			if (asset_it == _manager->_table_assets.end())
				continue;

			const editor_asset_t& asset = asset_it->second;

			if (asset.runtime.is_engine_asset)
			{
				SFG_WARN("cannot delete read-only engine asset {0}", guid);
				read_only_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_deleted = false;
				continue;
			}

			if (!asset.runtime.relative_path.empty())
			{
				full_path = assets_path;
				full_path += asset.runtime.relative_path;

				if (file_system_t::exists(full_path.c_str()) && !file_system_t::delete_file(full_path.c_str()))
				{
					SFG_ERR("failed to delete asset file {0}", full_path);
					delete_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
					all_deleted = false;
					continue;
				}
			}

			deleted_guids.push_back(guid);
		}

		push_batch_notification(read_only_issues, editor_notification_severity_e::warning, "Cannot delete read-only engine asset '%s'.", "Cannot delete %u read-only engine assets.");
		push_batch_notification(delete_failed_issues, editor_notification_severity_e::error, "Failed to delete asset '%s'.", "Failed to delete %u assets.");

		if (deleted_guids.empty())
			return all_deleted;

		on_assets_action(editor_asset_action_e::deleted, {.data = deleted_guids.data(), .size = deleted_guids.size()});

		frame_vector_t<sid_t> candidate_sources = {};
		candidate_sources.reserve(deleted_guids.size());

		for (sid_t guid : deleted_guids)
		{
			const auto asset_it = _manager->_table_assets.find(guid);

			if (asset_it == _manager->_table_assets.end())
				continue;

			const editor_asset_t& asset = asset_it->second;

			if (!cache_path.empty())
			{
				make_cache_path(cache_path, asset.guid, full_path);

				if (file_system_t::exists(full_path.c_str()) && !file_system_t::delete_file(full_path.c_str()))
				{
					SFG_ERR("failed to delete asset cache {0}", full_path);
					cleanup_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
					all_deleted = false;
				}

				if (asset.thumbnail_guid != NULL_SID && asset.thumbnail_guid != asset.guid)
				{
					make_cache_path(cache_path, asset.thumbnail_guid, full_path);

					if (file_system_t::exists(full_path.c_str()) && !file_system_t::delete_file(full_path.c_str()))
					{
						SFG_ERR("failed to delete asset thumbnail cache {0}", full_path);
						cleanup_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
						all_deleted = false;
					}
				}
			}

			if (_manager->is_file_source_asset(asset) && !contains_sid(candidate_sources, asset.source_guid))
				candidate_sources.push_back(asset.source_guid);

			_manager->remove_asset(guid);
		}

		for (sid_t source_guid : candidate_sources)
		{
			const auto source_it = _manager->_table_sources.find(source_guid);

			if (source_it == _manager->_table_sources.end())
				continue;

			if (source_it->second.ref_count != 0)
				continue;

			if (is_source_protected(source_it->second))
				continue;

			full_path = assets_path;
			full_path += source_it->second.relative_path;

			if (file_system_t::exists(full_path.c_str()) && !file_system_t::delete_file(full_path.c_str()))
			{
				SFG_ERR("failed to delete source file {0}", full_path);
				cleanup_failed_issues.record(get_leaf_name(source_it->second.relative_path));
				all_deleted = false;
				continue;
			}

			_manager->_table_sources.erase(source_it);
		}

		push_batch_notification(cleanup_failed_issues, editor_notification_severity_e::error, "Failed to clean up cached or source files for '%s'.", "Failed to clean up %u cached or source files.");

		return all_deleted;
	}

	bool editor_asset_operations_t::move_assets(span_t<const sid_t> asset_guids, sid_t target_folder_guid)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0)
			return true;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		string_t target_folder_rel = {};

		if (target_folder_guid != NULL_SID)
		{
			const auto folder_it = _manager->_table_folders.find(target_folder_guid);

			if (folder_it == _manager->_table_folders.end() || folder_it->second.is_engine_asset)
				return false;

			target_folder_rel = folder_it->second.relative_path;
		}

		string_t target_folder_full = assets_path;
		target_folder_full += target_folder_rel;

		if (!file_system_t::exists(target_folder_full.c_str()) || !file_system_t::is_directory(target_folder_full.c_str()))
			return false;

		frame_vector_t<sid_t> processed_guids = {};
		processed_guids.reserve(asset_guids.size);

		frame_vector_t<sid_t> moved_guids = {};
		moved_guids.reserve(asset_guids.size);

		string_t	  old_full_path		 = {};
		string_t	  new_full_path		 = {};
		bool		  all_moved			 = true;
		batch_issue_t read_only_issues	 = {};
		batch_issue_t exists_issues		 = {};
		batch_issue_t move_failed_issues = {};

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t guid = asset_guids.data[i];

			if (guid == NULL_SID || contains_sid(processed_guids, guid))
				continue;

			processed_guids.push_back(guid);

			const auto asset_it = _manager->_table_assets.find(guid);

			if (asset_it == _manager->_table_assets.end())
				continue;

			editor_asset_t& asset = asset_it->second;

			if (asset.runtime.is_engine_asset)
			{
				SFG_WARN("cannot move read-only engine asset {0}", guid);
				read_only_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_moved = false;
				continue;
			}

			if (asset.runtime.parent_folder_guid == target_folder_guid || asset.runtime.relative_path.empty())
				continue;

			const string_t filename = get_leaf_name(asset.runtime.relative_path);
			string_t	   new_rel	= target_folder_rel;

			if (!new_rel.empty())
				new_rel += '/';

			new_rel += filename;

			old_full_path = assets_path;
			old_full_path += asset.runtime.relative_path;

			new_full_path = assets_path;
			new_full_path += new_rel;

			if (file_system_t::exists(new_full_path.c_str()))
			{
				SFG_ERR("cannot move asset {0}, destination already exists: {1}", old_full_path, new_full_path);
				exists_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_moved = false;
				continue;
			}

			std::error_code ec = {};
			std::filesystem::rename(old_full_path.c_str(), new_full_path.c_str(), ec);

			if (ec)
			{
				SFG_ERR("failed to move asset {0} to {1}: {2}", old_full_path, new_full_path, ec.message());
				move_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_moved = false;
				continue;
			}

			asset.runtime.relative_path		 = std::move(new_rel);
			asset.runtime.parent_folder_guid = target_folder_guid;
			moved_guids.push_back(guid);
		}

		if (!moved_guids.empty())
			on_assets_action(editor_asset_action_e::moved, {.data = moved_guids.data(), .size = moved_guids.size()});

		push_batch_notification(read_only_issues, editor_notification_severity_e::warning, "Cannot move read-only engine asset '%s'.", "Cannot move %u read-only engine assets.");
		push_batch_notification(exists_issues, editor_notification_severity_e::error, "Cannot move asset '%s': destination already exists.", "Cannot move %u assets: destination already exists.");
		push_batch_notification(move_failed_issues, editor_notification_severity_e::error, "Failed to move asset '%s'.", "Failed to move %u assets.");

		return all_moved;
	}

	bool editor_asset_operations_t::rename_asset(sid_t asset_guid, const char* new_name)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guid == NULL_SID || !editor_directories_t::is_valid_asset_name(new_name))
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		const auto asset_it = _manager->_table_assets.find(asset_guid);

		if (asset_it == _manager->_table_assets.end())
			return false;

		editor_asset_t& asset = asset_it->second;

		if (asset.runtime.is_engine_asset || asset.runtime.relative_path.empty())
		{
			const string_t asset_name = file_system_t::get_filename_from_path(asset.runtime.relative_path);
			SFG_WARN("cannot rename read-only engine asset {0}", asset_guid);
			push_operation_notification(editor_notification_severity_e::warning, "Cannot rename read-only engine asset '%s'.", asset_name.c_str());
			return false;
		}

		string_t	 new_rel = {};
		const size_t slash	 = asset.runtime.relative_path.rfind('/');

		if (slash != string_t::npos)
			new_rel.assign(asset.runtime.relative_path.data(), slash + 1);

		new_rel += new_name;
		new_rel += ".sfg_asset";

		if (new_rel == asset.runtime.relative_path)
			return true;

		string_t old_full_path = assets_path;
		old_full_path += asset.runtime.relative_path;

		string_t new_full_path = assets_path;
		new_full_path += new_rel;

		if (file_system_t::exists(new_full_path.c_str()))
		{
			SFG_ERR("cannot rename asset {0}, destination already exists: {1}", old_full_path, new_full_path);
			push_operation_notification(editor_notification_severity_e::error, "Cannot rename asset to '%s': destination already exists.", new_name);
			return false;
		}

		std::error_code ec = {};
		std::filesystem::rename(old_full_path.c_str(), new_full_path.c_str(), ec);

		if (ec)
		{
			SFG_ERR("failed to rename asset {0} to {1}: {2}", old_full_path, new_full_path, ec.message());
			push_operation_notification(editor_notification_severity_e::error, "Failed to rename asset to '%s'.", new_name);
			return false;
		}

		asset.runtime.relative_path = std::move(new_rel);
		on_assets_action(editor_asset_action_e::moved, {.data = &asset_guid, .size = 1});

		return true;
	}

	bool editor_asset_operations_t::duplicate_assets(span_t<const sid_t> asset_guids)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0)
			return true;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		frame_vector_t<sid_t> processed_guids = {};
		processed_guids.reserve(asset_guids.size);

		frame_vector_t<sid_t> duplicated_guids = {};
		duplicated_guids.reserve(asset_guids.size);

		string_t	  old_full_path			  = {};
		bool		  all_duplicated		  = true;
		batch_issue_t read_only_issues		  = {};
		batch_issue_t duplicate_failed_issues = {};

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t guid = asset_guids.data[i];

			if (guid == NULL_SID || contains_sid(processed_guids, guid))
				continue;

			processed_guids.push_back(guid);

			const auto asset_it = _manager->_table_assets.find(guid);

			if (asset_it == _manager->_table_assets.end() || asset_it->second.runtime.relative_path.empty())
				continue;

			if (asset_it->second.runtime.is_engine_asset)
			{
				SFG_WARN("cannot duplicate read-only engine asset {0}", guid);
				read_only_issues.record(file_system_t::get_filename_from_path(asset_it->second.runtime.relative_path));
				all_duplicated = false;
				continue;
			}

			old_full_path = assets_path;
			old_full_path += asset_it->second.runtime.relative_path;

			string_t duplicated_full_path = file_system_t::duplicate(old_full_path.c_str());

			if (duplicated_full_path.empty())
			{
				SFG_ERR("failed to duplicate asset file {0}", old_full_path);
				duplicate_failed_issues.record(file_system_t::get_filename_from_path(asset_it->second.runtime.relative_path));
				all_duplicated = false;
				continue;
			}

			file_system_t::fix_path(duplicated_full_path);
			string_t duplicated_rel = make_relative_entry_path(assets_path, duplicated_full_path);

			editor_asset_t duplicated_asset				= asset_it->second;
			duplicated_asset.guid						= generate_unique_guid();
			duplicated_asset.thumbnail_guid				= generate_unique_guid(duplicated_asset.guid);
			duplicated_asset.runtime.relative_path		= std::move(duplicated_rel);
			duplicated_asset.runtime.parent_folder_guid = compute_parent_folder_guid(duplicated_asset.runtime.relative_path);
			duplicated_asset.runtime.fingerprint		= 0;
			duplicated_asset.runtime.is_engine_asset	= false;

			if (!write_asset_file(duplicated_full_path.c_str(), duplicated_asset))
			{
				if (file_system_t::exists(duplicated_full_path.c_str()))
					file_system_t::delete_file(duplicated_full_path.c_str());

				duplicate_failed_issues.record(file_system_t::get_filename_from_path(asset_it->second.runtime.relative_path));
				all_duplicated = false;
				continue;
			}

			const sid_t duplicated_guid = duplicated_asset.guid;
			_manager->insert_asset(std::move(duplicated_asset));
			duplicated_guids.push_back(duplicated_guid);
		}

		if (!duplicated_guids.empty())
		{
			on_assets_action(editor_asset_action_e::duplicated, {.data = duplicated_guids.data(), .size = duplicated_guids.size()});
			enqueue_cook_for_cookable({.data = duplicated_guids.data(), .size = duplicated_guids.size()});
		}

		push_batch_notification(read_only_issues, editor_notification_severity_e::warning, "Cannot duplicate read-only engine asset '%s'.", "Cannot duplicate %u read-only engine assets.");
		push_batch_notification(duplicate_failed_issues, editor_notification_severity_e::error, "Failed to duplicate asset '%s'.", "Failed to duplicate %u assets.");

		return all_duplicated;
	}

	bool editor_asset_operations_t::delete_folders(span_t<const sid_t> folder_guids)
	{
		SFG_ASSERT(_manager != nullptr);

		if (folder_guids.size == 0)
			return true;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		frame_vector_t<string_t> root_paths		   = {};
		bool					 had_engine_folder = false;
		collect_unique_root_folder_paths(_manager->_table_folders, folder_guids, NULL_SID, false, root_paths, had_engine_folder);

		bool all_deleted = !had_engine_folder;

		if (root_paths.empty())
			return all_deleted;

		frame_vector_t<sid_t> assets_to_delete = {};

		for (const auto& pair : _manager->_table_assets)
		{
			if (pair.second.runtime.is_engine_asset)
				continue;

			const string_t& asset_rel = pair.second.runtime.relative_path;

			for (const string_t& root_rel : root_paths)
			{
				if (is_strict_descendant_path(asset_rel, root_rel))
				{
					assets_to_delete.push_back(pair.first);
					break;
				}
			}
		}

		if (!assets_to_delete.empty())
			all_deleted &= delete_assets({.data = assets_to_delete.data(), .size = assets_to_delete.size()});

		string_t	  full_path			   = {};
		batch_issue_t delete_failed_issues = {};

		for (const string_t& root_rel : root_paths)
		{
			full_path = assets_path;
			full_path += root_rel;

			if (file_system_t::exists(full_path.c_str()) && !file_system_t::delete_directory(full_path.c_str()))
			{
				SFG_ERR("failed to delete folder {0}", full_path);
				delete_failed_issues.record(get_leaf_name(root_rel));
				all_deleted = false;
				continue;
			}

			for (auto it = _manager->_table_folders.begin(); it != _manager->_table_folders.end();)
			{
				if (!it->second.is_engine_asset && is_same_or_descendant_path(it->second.relative_path, root_rel))
					it = _manager->_table_folders.erase(it);
				else
					++it;
			}

			for (auto it = _manager->_table_sources.begin(); it != _manager->_table_sources.end();)
			{
				if (!it->second.is_engine_asset && is_strict_descendant_path(it->second.relative_path, root_rel))
					it = _manager->_table_sources.erase(it);
				else
					++it;
			}
		}

		push_batch_notification(delete_failed_issues, editor_notification_severity_e::error, "Failed to delete folder '%s'.", "Failed to delete %u folders.");

		return all_deleted;
	}

	bool editor_asset_operations_t::move_folders(span_t<const sid_t> folder_guids, sid_t target_folder_guid)
	{
		SFG_ASSERT(_manager != nullptr);

		if (folder_guids.size == 0)
			return true;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		string_t target_folder_rel = {};

		if (target_folder_guid != NULL_SID)
		{
			const auto folder_it = _manager->_table_folders.find(target_folder_guid);

			if (folder_it == _manager->_table_folders.end() || folder_it->second.is_engine_asset)
				return false;

			target_folder_rel = folder_it->second.relative_path;
		}

		string_t target_folder_full = assets_path;
		target_folder_full += target_folder_rel;

		if (!file_system_t::exists(target_folder_full.c_str()) || !file_system_t::is_directory(target_folder_full.c_str()))
			return false;

		frame_vector_t<string_t> root_paths		   = {};
		bool					 had_engine_folder = false;
		collect_unique_root_folder_paths(_manager->_table_folders, folder_guids, target_folder_guid, true, root_paths, had_engine_folder);

		bool all_moved = !had_engine_folder;

		if (root_paths.empty())
			return all_moved;

		struct moved_folder_entry_t
		{
			string_t relative_path = {};
			sid_t	 guid		   = NULL_SID;
			sid_t	 parent_guid   = NULL_SID;
		};

		struct moved_source_entry_t
		{
			string_t relative_path = {};
			sid_t	 old_guid	   = NULL_SID;
			sid_t	 new_guid	   = NULL_SID;
			sid_t	 parent_guid   = NULL_SID;
			u32		 ref_count	   = 0;
		};

		frame_vector_t<sid_t> moved_asset_guids	   = {};
		string_t			  old_full_path		   = {};
		string_t			  new_full_path		   = {};
		batch_issue_t		  descendant_issues	   = {};
		batch_issue_t		  exists_issues		   = {};
		batch_issue_t		  move_failed_issues   = {};
		batch_issue_t		  update_failed_issues = {};

		for (const string_t& old_prefix : root_paths)
		{
			if (!target_folder_rel.empty() && is_same_or_descendant_path(target_folder_rel, old_prefix))
			{
				SFG_ERR("cannot move folder {0} into itself or a descendant {1}", old_prefix, target_folder_rel);
				descendant_issues.record(get_leaf_name(old_prefix));
				all_moved = false;
				continue;
			}

			const string_t leaf_name  = get_leaf_name(old_prefix);
			string_t	   new_prefix = target_folder_rel;

			if (!new_prefix.empty())
				new_prefix += '/';

			new_prefix += leaf_name;

			old_full_path = assets_path;
			old_full_path += old_prefix;

			new_full_path = assets_path;
			new_full_path += new_prefix;

			if (file_system_t::exists(new_full_path.c_str()))
			{
				SFG_ERR("cannot move folder {0}, destination already exists: {1}", old_full_path, new_full_path);
				exists_issues.record(leaf_name);
				all_moved = false;
				continue;
			}

			std::error_code ec = {};
			std::filesystem::rename(old_full_path.c_str(), new_full_path.c_str(), ec);

			if (ec)
			{
				SFG_ERR("failed to move folder {0} to {1}: {2}", old_full_path, new_full_path, ec.message());
				move_failed_issues.record(leaf_name);
				all_moved = false;
				continue;
			}

			frame_vector_t<moved_folder_entry_t> updated_folders = {};

			for (auto it = _manager->_table_folders.begin(); it != _manager->_table_folders.end();)
			{
				if (!it->second.is_engine_asset && is_same_or_descendant_path(it->second.relative_path, old_prefix))
				{
					string_t updated_rel = new_prefix;
					updated_rel += it->second.relative_path.substr(old_prefix.size());

					const sid_t new_guid	= TO_SID(updated_rel);
					const sid_t parent_guid = compute_parent_folder_guid(updated_rel);
					updated_folders.push_back({.relative_path = std::move(updated_rel), .guid = new_guid, .parent_guid = parent_guid});
					it = _manager->_table_folders.erase(it);
				}
				else
					++it;
			}

			for (moved_folder_entry_t& entry : updated_folders)
				_manager->_table_folders.emplace(entry.guid, editor_asset_folder_t{.relative_path = std::move(entry.relative_path), .parent_folder_guid = entry.parent_guid, .is_engine_asset = false});

			frame_vector_t<moved_source_entry_t> updated_sources = {};

			for (auto it = _manager->_table_sources.begin(); it != _manager->_table_sources.end();)
			{
				if (!it->second.is_engine_asset && is_strict_descendant_path(it->second.relative_path, old_prefix))
				{
					string_t updated_rel = new_prefix;
					updated_rel += it->second.relative_path.substr(old_prefix.size());

					const sid_t new_guid	= TO_SID(updated_rel);
					const sid_t parent_guid = compute_parent_folder_guid(updated_rel);
					updated_sources.push_back({.relative_path = std::move(updated_rel), .old_guid = it->first, .new_guid = new_guid, .parent_guid = parent_guid, .ref_count = it->second.ref_count});
					it = _manager->_table_sources.erase(it);
				}
				else
					++it;
			}

			for (moved_source_entry_t& entry : updated_sources)
				_manager->_table_sources.emplace(entry.new_guid, editor_asset_source_t{.relative_path = std::move(entry.relative_path), .parent_folder_guid = entry.parent_guid, .ref_count = entry.ref_count, .is_engine_asset = false});

			for (auto& pair : _manager->_table_assets)
			{
				editor_asset_t& asset = pair.second;

				if (asset.runtime.is_engine_asset)
					continue;

				bool file_modified = false;

				if (is_strict_descendant_path(asset.runtime.relative_path, old_prefix))
				{
					string_t updated_rel = new_prefix;
					updated_rel += asset.runtime.relative_path.substr(old_prefix.size());

					asset.runtime.relative_path		 = std::move(updated_rel);
					asset.runtime.parent_folder_guid = compute_parent_folder_guid(asset.runtime.relative_path);

					if (!contains_sid(moved_asset_guids, asset.guid))
						moved_asset_guids.push_back(asset.guid);
				}

				if (asset.source_guid != NULL_SID)
				{
					for (const moved_source_entry_t& moved_source : updated_sources)
					{
						if (moved_source.old_guid == asset.source_guid)
						{
							asset.source_guid = moved_source.new_guid;
							file_modified	  = true;
							break;
						}
					}
				}

				if (file_modified)
				{
					new_full_path = assets_path;
					new_full_path += asset.runtime.relative_path;

					if (!write_asset_file(new_full_path.c_str(), asset))
					{
						update_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
						all_moved = false;
					}
				}
			}
		}

		if (!moved_asset_guids.empty())
			on_assets_action(editor_asset_action_e::moved, {.data = moved_asset_guids.data(), .size = moved_asset_guids.size()});

		push_batch_notification(descendant_issues, editor_notification_severity_e::error, "Cannot move folder '%s' into itself or a subfolder.", "Cannot move %u folders into themselves or a subfolder.");
		push_batch_notification(exists_issues, editor_notification_severity_e::error, "Cannot move folder '%s': destination already exists.", "Cannot move %u folders: destination already exists.");
		push_batch_notification(move_failed_issues, editor_notification_severity_e::error, "Failed to move folder '%s'.", "Failed to move %u folders.");
		push_batch_notification(update_failed_issues, editor_notification_severity_e::error, "Failed to update moved asset '%s'.", "Failed to update %u moved assets.");

		return all_moved;
	}

	bool editor_asset_operations_t::rename_folder(sid_t folder_guid, const char* new_name, sid_t* out_new_folder_guid)
	{
		SFG_ASSERT(_manager != nullptr);

		if (folder_guid == NULL_SID || !editor_directories_t::is_valid_asset_name(new_name))
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		const auto folder_it = _manager->_table_folders.find(folder_guid);

		if (folder_it == _manager->_table_folders.end() || folder_it->second.is_engine_asset || folder_it->second.relative_path.empty())
			return false;

		const string_t old_prefix = folder_it->second.relative_path;
		string_t	   new_prefix = {};
		const size_t   slash	  = old_prefix.rfind('/');

		if (slash != string_t::npos)
			new_prefix.assign(old_prefix.data(), slash + 1);

		new_prefix += new_name;

		if (new_prefix == old_prefix)
		{
			if (out_new_folder_guid != nullptr)
				*out_new_folder_guid = folder_guid;

			return true;
		}

		string_t old_full_path = assets_path;
		old_full_path += old_prefix;

		string_t new_full_path = assets_path;
		new_full_path += new_prefix;

		if (file_system_t::exists(new_full_path.c_str()))
		{
			SFG_ERR("cannot rename folder {0}, destination already exists: {1}", old_full_path, new_full_path);
			push_operation_notification(editor_notification_severity_e::error, "Cannot rename folder to '%s': destination already exists.", new_name);
			return false;
		}

		std::error_code ec = {};
		std::filesystem::rename(old_full_path.c_str(), new_full_path.c_str(), ec);

		if (ec)
		{
			SFG_ERR("failed to rename folder {0} to {1}: {2}", old_full_path, new_full_path, ec.message());
			push_operation_notification(editor_notification_severity_e::error, "Failed to rename folder to '%s'.", new_name);
			return false;
		}

		struct renamed_folder_entry_t
		{
			string_t relative_path = {};
			sid_t	 guid		   = NULL_SID;
			sid_t	 parent_guid   = NULL_SID;
		};

		struct renamed_source_entry_t
		{
			string_t relative_path = {};
			sid_t	 old_guid	   = NULL_SID;
			sid_t	 new_guid	   = NULL_SID;
			sid_t	 parent_guid   = NULL_SID;
			u32		 ref_count	   = 0;
		};

		frame_vector_t<renamed_folder_entry_t> updated_folders = {};

		for (auto it = _manager->_table_folders.begin(); it != _manager->_table_folders.end();)
		{
			if (!it->second.is_engine_asset && is_same_or_descendant_path(it->second.relative_path, old_prefix))
			{
				string_t updated_rel = new_prefix;
				updated_rel += it->second.relative_path.substr(old_prefix.size());

				const sid_t new_guid	= TO_SID(updated_rel);
				const sid_t parent_guid = compute_parent_folder_guid(updated_rel);
				updated_folders.push_back({.relative_path = std::move(updated_rel), .guid = new_guid, .parent_guid = parent_guid});
				it = _manager->_table_folders.erase(it);
			}
			else
				++it;
		}

		for (renamed_folder_entry_t& entry : updated_folders)
			_manager->_table_folders.emplace(entry.guid, editor_asset_folder_t{.relative_path = std::move(entry.relative_path), .parent_folder_guid = entry.parent_guid, .is_engine_asset = false});

		frame_vector_t<renamed_source_entry_t> updated_sources = {};

		for (auto it = _manager->_table_sources.begin(); it != _manager->_table_sources.end();)
		{
			if (!it->second.is_engine_asset && is_strict_descendant_path(it->second.relative_path, old_prefix))
			{
				string_t updated_rel = new_prefix;
				updated_rel += it->second.relative_path.substr(old_prefix.size());

				const sid_t new_guid	= TO_SID(updated_rel);
				const sid_t parent_guid = compute_parent_folder_guid(updated_rel);
				updated_sources.push_back({.relative_path = std::move(updated_rel), .old_guid = it->first, .new_guid = new_guid, .parent_guid = parent_guid, .ref_count = it->second.ref_count});
				it = _manager->_table_sources.erase(it);
			}
			else
				++it;
		}

		for (renamed_source_entry_t& entry : updated_sources)
			_manager->_table_sources.emplace(entry.new_guid, editor_asset_source_t{.relative_path = std::move(entry.relative_path), .parent_folder_guid = entry.parent_guid, .ref_count = entry.ref_count, .is_engine_asset = false});

		frame_vector_t<sid_t> moved_asset_guids	   = {};
		bool				  all_updated		   = true;
		batch_issue_t		  update_failed_issues = {};

		for (auto& pair : _manager->_table_assets)
		{
			editor_asset_t& asset = pair.second;

			if (asset.runtime.is_engine_asset)
				continue;

			bool file_modified = false;

			if (is_strict_descendant_path(asset.runtime.relative_path, old_prefix))
			{
				string_t updated_rel = new_prefix;
				updated_rel += asset.runtime.relative_path.substr(old_prefix.size());

				asset.runtime.relative_path		 = std::move(updated_rel);
				asset.runtime.parent_folder_guid = compute_parent_folder_guid(asset.runtime.relative_path);

				if (!contains_sid(moved_asset_guids, asset.guid))
					moved_asset_guids.push_back(asset.guid);
			}

			if (asset.source_guid != NULL_SID)
			{
				for (const renamed_source_entry_t& renamed_source : updated_sources)
				{
					if (renamed_source.old_guid == asset.source_guid)
					{
						asset.source_guid = renamed_source.new_guid;
						file_modified	  = true;
						break;
					}
				}
			}

			if (file_modified)
			{
				new_full_path = assets_path;
				new_full_path += asset.runtime.relative_path;

				if (!write_asset_file(new_full_path.c_str(), asset))
				{
					update_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
					all_updated = false;
				}
			}
		}

		if (out_new_folder_guid != nullptr)
			*out_new_folder_guid = TO_SID(new_prefix);

		if (!moved_asset_guids.empty())
			on_assets_action(editor_asset_action_e::moved, {.data = moved_asset_guids.data(), .size = moved_asset_guids.size()});

		push_batch_notification(update_failed_issues, editor_notification_severity_e::error, "Failed to update asset '%s' after renaming folder.", "Failed to update %u assets after renaming folder.");

		return all_updated;
	}

	bool editor_asset_operations_t::duplicate_folders(span_t<const sid_t> folder_guids)
	{
		SFG_ASSERT(_manager != nullptr);

		if (folder_guids.size == 0)
			return true;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		frame_vector_t<string_t> root_paths		   = {};
		bool					 had_engine_folder = false;
		collect_unique_root_folder_paths(_manager->_table_folders, folder_guids, NULL_SID, false, root_paths, had_engine_folder);

		bool all_duplicated = !had_engine_folder;

		if (root_paths.empty())
			return all_duplicated;

		struct duplicated_folder_entry_t
		{
			string_t relative_path = {};
			sid_t	 guid		   = NULL_SID;
			sid_t	 parent_guid   = NULL_SID;
		};

		struct duplicated_source_entry_t
		{
			string_t relative_path = {};
			sid_t	 old_guid	   = NULL_SID;
			sid_t	 new_guid	   = NULL_SID;
			sid_t	 parent_guid   = NULL_SID;
		};

		frame_vector_t<sid_t> duplicated_asset_guids  = {};
		string_t			  old_full_path			  = {};
		string_t			  new_full_path			  = {};
		batch_issue_t		  duplicate_failed_issues = {};
		batch_issue_t		  write_failed_issues	  = {};

		for (const string_t& old_prefix : root_paths)
		{
			old_full_path = assets_path;
			old_full_path += old_prefix;

			string_t duplicated_folder_full = file_system_t::duplicate(old_full_path.c_str());

			if (duplicated_folder_full.empty())
			{
				SFG_ERR("failed to duplicate folder {0}", old_full_path);
				duplicate_failed_issues.record(get_leaf_name(old_prefix));
				all_duplicated = false;
				continue;
			}

			file_system_t::fix_path(duplicated_folder_full);
			const string_t new_prefix = make_relative_entry_path(assets_path, duplicated_folder_full);

			frame_vector_t<duplicated_folder_entry_t> duplicated_folders = {};

			for (const auto& pair : _manager->_table_folders)
			{
				if (!pair.second.is_engine_asset && is_same_or_descendant_path(pair.second.relative_path, old_prefix))
				{
					string_t duplicated_rel = new_prefix;
					duplicated_rel += pair.second.relative_path.substr(old_prefix.size());

					const sid_t new_guid	= TO_SID(duplicated_rel);
					const sid_t parent_guid = compute_parent_folder_guid(duplicated_rel);
					duplicated_folders.push_back({.relative_path = std::move(duplicated_rel), .guid = new_guid, .parent_guid = parent_guid});
				}
			}

			for (duplicated_folder_entry_t& entry : duplicated_folders)
				_manager->_table_folders.emplace(entry.guid, editor_asset_folder_t{.relative_path = std::move(entry.relative_path), .parent_folder_guid = entry.parent_guid, .is_engine_asset = false});

			frame_vector_t<duplicated_source_entry_t> duplicated_sources = {};

			for (const auto& pair : _manager->_table_sources)
			{
				if (!pair.second.is_engine_asset && is_strict_descendant_path(pair.second.relative_path, old_prefix))
				{
					string_t duplicated_rel = new_prefix;
					duplicated_rel += pair.second.relative_path.substr(old_prefix.size());

					const sid_t new_guid	= TO_SID(duplicated_rel);
					const sid_t parent_guid = compute_parent_folder_guid(duplicated_rel);
					duplicated_sources.push_back({.relative_path = std::move(duplicated_rel), .old_guid = pair.first, .new_guid = new_guid, .parent_guid = parent_guid});
				}
			}

			for (duplicated_source_entry_t& entry : duplicated_sources)
				_manager->_table_sources.emplace(entry.new_guid, editor_asset_source_t{.relative_path = std::move(entry.relative_path), .parent_folder_guid = entry.parent_guid, .ref_count = 0, .is_engine_asset = false});

			frame_vector_t<editor_asset_t> source_assets = {};

			for (const auto& pair : _manager->_table_assets)
			{
				if (!pair.second.runtime.is_engine_asset && is_strict_descendant_path(pair.second.runtime.relative_path, old_prefix))
					source_assets.push_back(pair.second);
			}

			for (const editor_asset_t& source_asset : source_assets)
			{
				string_t duplicated_rel = new_prefix;
				duplicated_rel += source_asset.runtime.relative_path.substr(old_prefix.size());

				editor_asset_t duplicated_asset				= source_asset;
				duplicated_asset.guid						= generate_unique_guid();
				duplicated_asset.thumbnail_guid				= generate_unique_guid(duplicated_asset.guid);
				duplicated_asset.runtime.relative_path		= std::move(duplicated_rel);
				duplicated_asset.runtime.parent_folder_guid = compute_parent_folder_guid(duplicated_asset.runtime.relative_path);
				duplicated_asset.runtime.fingerprint		= 0;
				duplicated_asset.runtime.is_engine_asset	= false;

				if (_manager->is_file_source_asset(duplicated_asset))
				{
					for (const duplicated_source_entry_t& duplicated_source : duplicated_sources)
					{
						if (duplicated_source.old_guid == duplicated_asset.source_guid)
						{
							duplicated_asset.source_guid = duplicated_source.new_guid;
							break;
						}
					}
				}

				new_full_path = assets_path;
				new_full_path += duplicated_asset.runtime.relative_path;

				if (!write_asset_file(new_full_path.c_str(), duplicated_asset))
				{
					if (file_system_t::exists(new_full_path.c_str()))
						file_system_t::delete_file(new_full_path.c_str());

					write_failed_issues.record(file_system_t::get_filename_from_path(duplicated_asset.runtime.relative_path));
					all_duplicated = false;
					continue;
				}

				const sid_t duplicated_guid = duplicated_asset.guid;
				_manager->insert_asset(std::move(duplicated_asset));
				duplicated_asset_guids.push_back(duplicated_guid);
			}
		}

		if (!duplicated_asset_guids.empty())
		{
			on_assets_action(editor_asset_action_e::duplicated, {.data = duplicated_asset_guids.data(), .size = duplicated_asset_guids.size()});
			enqueue_cook_for_cookable({.data = duplicated_asset_guids.data(), .size = duplicated_asset_guids.size()});
		}

		push_batch_notification(duplicate_failed_issues, editor_notification_severity_e::error, "Failed to duplicate folder '%s'.", "Failed to duplicate %u folders.");
		push_batch_notification(write_failed_issues, editor_notification_severity_e::error, "Failed to write duplicated asset '%s'.", "Failed to write %u duplicated assets.");

		return all_duplicated;
	}

	bool editor_asset_operations_t::save_embedded_source(sid_t asset_guid, const string_t& embedded_source)
	{
		return save_embedded_sources({.data = &asset_guid, .size = 1}, {.data = &embedded_source, .size = 1});
	}

	bool editor_asset_operations_t::save_embedded_sources(span_t<const sid_t> asset_guids, span_t<const string_t> embedded_sources)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0 || asset_guids.size != embedded_sources.size)
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		bool				  all_saved			 = true;
		string_t			  full_path			 = {};
		frame_vector_t<sid_t> saved_guids		 = {};
		batch_issue_t		  read_only_issues	 = {};
		batch_issue_t		  save_failed_issues = {};
		saved_guids.reserve(asset_guids.size);

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t asset_guid = asset_guids.data[i];
			const auto	it		   = _manager->_table_assets.find(asset_guid);

			if (it == _manager->_table_assets.end())
			{
				SFG_ERR("cannot save embedded source for missing asset {0}", asset_guid);
				save_failed_issues.record("asset");
				all_saved = false;
				continue;
			}

			editor_asset_t& asset = it->second;

			if (asset.runtime.is_engine_asset)
			{
				SFG_WARN("cannot modify engine asset {0}", asset.runtime.relative_path);
				read_only_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_saved = false;
				continue;
			}

			if (asset.runtime.relative_path.empty())
			{
				SFG_ERR("cannot save embedded source for asset {0} with empty path", asset_guid);
				save_failed_issues.record("asset");
				all_saved = false;
				continue;
			}

			if (asset.embedded_source == embedded_sources.data[i])
				continue;

			const string_t previous_embedded = asset.embedded_source;
			asset.embedded_source			 = embedded_sources.data[i];

			full_path = assets_path;
			full_path += asset.runtime.relative_path;

			if (!write_asset_file(full_path.c_str(), asset))
			{
				asset.embedded_source = previous_embedded;
				save_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_saved = false;
				continue;
			}

			saved_guids.push_back(asset_guid);
		}

		if (!saved_guids.empty())
			enqueue_cook_for_cookable({.data = saved_guids.data(), .size = saved_guids.size()});

		push_batch_notification(read_only_issues, editor_notification_severity_e::warning, "Cannot modify read-only engine asset '%s'.", "Cannot modify %u read-only engine assets.");
		push_batch_notification(save_failed_issues, editor_notification_severity_e::error, "Failed to save asset '%s'.", "Failed to save %u assets.");

		return all_saved;
	}

	bool editor_asset_operations_t::save_cook_options(sid_t asset_guid, const string_t& cook_options)
	{
		return save_cook_options({.data = &asset_guid, .size = 1}, {.data = &cook_options, .size = 1});
	}

	bool editor_asset_operations_t::save_cook_options(span_t<const sid_t> asset_guids, span_t<const string_t> cook_options)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0 || asset_guids.size != cook_options.size)
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		bool				  all_saved			 = true;
		string_t			  full_path			 = {};
		frame_vector_t<sid_t> saved_guids		 = {};
		batch_issue_t		  read_only_issues	 = {};
		batch_issue_t		  save_failed_issues = {};
		saved_guids.reserve(asset_guids.size);

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t asset_guid = asset_guids.data[i];
			const auto	it		   = _manager->_table_assets.find(asset_guid);

			if (it == _manager->_table_assets.end())
			{
				SFG_ERR("cannot save cook options for missing asset {0}", asset_guid);
				save_failed_issues.record("asset");
				all_saved = false;
				continue;
			}

			editor_asset_t& asset = it->second;

			if (asset.runtime.is_engine_asset)
			{
				SFG_WARN("cannot modify engine asset {0}", asset.runtime.relative_path);
				read_only_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_saved = false;
				continue;
			}

			if (asset.runtime.relative_path.empty())
			{
				SFG_ERR("cannot save cook options for asset {0} with empty path", asset_guid);
				save_failed_issues.record("asset");
				all_saved = false;
				continue;
			}

			if (asset.cook_options == cook_options.data[i])
				continue;

			const string_t previous_options = asset.cook_options;
			asset.cook_options				= cook_options.data[i];

			full_path = assets_path;
			full_path += asset.runtime.relative_path;

			if (!write_asset_file(full_path.c_str(), asset))
			{
				asset.cook_options = previous_options;
				save_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_saved = false;
				continue;
			}

			saved_guids.push_back(asset_guid);
		}

		if (!saved_guids.empty())
			enqueue_cook_for_cookable({.data = saved_guids.data(), .size = saved_guids.size()});

		push_batch_notification(read_only_issues, editor_notification_severity_e::warning, "Cannot modify read-only engine asset '%s'.", "Cannot modify %u read-only engine assets.");
		push_batch_notification(save_failed_issues, editor_notification_severity_e::error, "Failed to save asset '%s'.", "Failed to save %u assets.");

		return all_saved;
	}

	bool editor_asset_operations_t::save_editor_metadata(sid_t asset_guid, const string_t& editor_metadata)
	{
		return save_editor_metadata({.data = &asset_guid, .size = 1}, {.data = &editor_metadata, .size = 1});
	}

	bool editor_asset_operations_t::save_editor_metadata(span_t<const sid_t> asset_guids, span_t<const string_t> editor_metadata)
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0 || asset_guids.size != editor_metadata.size)
			return false;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		bool		  all_saved			 = true;
		string_t	  full_path			 = {};
		batch_issue_t read_only_issues	 = {};
		batch_issue_t save_failed_issues = {};

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const sid_t asset_guid = asset_guids.data[i];
			const auto	it		   = _manager->_table_assets.find(asset_guid);

			if (it == _manager->_table_assets.end())
			{
				SFG_ERR("cannot save editor metadata for missing asset {0}", asset_guid);
				save_failed_issues.record("asset");
				all_saved = false;
				continue;
			}

			editor_asset_t& asset = it->second;

			if (asset.runtime.is_engine_asset)
			{
				SFG_WARN("cannot modify engine asset {0}", asset.runtime.relative_path);
				read_only_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_saved = false;
				continue;
			}

			if (asset.runtime.relative_path.empty())
			{
				SFG_ERR("cannot save editor metadata for asset {0} with empty path", asset_guid);
				save_failed_issues.record("asset");
				all_saved = false;
				continue;
			}

			if (asset.editor_metadata == editor_metadata.data[i])
				continue;

			const string_t previous_metadata = asset.editor_metadata;
			asset.editor_metadata			 = editor_metadata.data[i];

			full_path = assets_path;
			full_path += asset.runtime.relative_path;

			if (!write_asset_file(full_path.c_str(), asset))
			{
				asset.editor_metadata = previous_metadata;
				save_failed_issues.record(file_system_t::get_filename_from_path(asset.runtime.relative_path));
				all_saved = false;
				continue;
			}
		}

		push_batch_notification(read_only_issues, editor_notification_severity_e::warning, "Cannot modify read-only engine asset '%s'.", "Cannot modify %u read-only engine assets.");
		push_batch_notification(save_failed_issues, editor_notification_severity_e::error, "Failed to save asset '%s'.", "Failed to save %u assets.");

		return all_saved;
	}

	void editor_asset_operations_t::enqueue_cook_for_cookable(span_t<const sid_t> asset_guids) const
	{
		SFG_ASSERT(_manager != nullptr);

		if (asset_guids.size == 0)
			return;

		frame_vector_t<sid_t> cookable_guids = {};
		cookable_guids.reserve(asset_guids.size);

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const editor_asset_t* asset = _manager->find_asset(asset_guids.data[i]);

			if (asset == nullptr)
				continue;

			const editor_asset_descriptor_t* descriptor = _manager->find_descriptor(asset->descriptor);

			if (descriptor != nullptr && descriptor->cook_fn != nullptr)
				cookable_guids.push_back(asset->guid);
		}

		if (!cookable_guids.empty())
			_manager->get_importer().enqueue_cook({.data = cookable_guids.data(), .size = cookable_guids.size()});
	}
}
