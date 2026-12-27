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

#include "editor/assets/editor_asset_watcher.hpp"
#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_paths.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/editor_file_watch_controller.hpp"
#include "editor/editor_project.hpp"

#include <sfg/core/data/frame_hash_map.hpp>

namespace sfg
{
	editor_asset_watcher_t::editor_asset_watcher_t(editor_asset_manager_t& manager) : _manager(manager), _operations(manager.get_operations())
	{
	}

	void editor_asset_watcher_t::process(span_t<const editor_file_change_t> changes)
	{
		bool	   overflow	 = false;
		const bool importing = _manager._importer.is_importing();

		for (const editor_file_change_t& change : changes)
		{
			if (change.root != editor_file_watch_root_e::assets)
				continue;

			if (importing)
				_manager._deferred_changes.push_back(change);
			else if (change.path_id == NULL_SID)
				overflow = true;
			else if (change.previous_path_id != NULL_SID)
				apply_file_change(change);
		}

		if (importing)
			return;

		// Move indexed paths before handling writes to their old names or children.
		for (const editor_file_change_t& change : changes)
		{
			if (change.root == editor_file_watch_root_e::assets && change.path_id != NULL_SID && change.previous_path_id == NULL_SID)
				apply_file_change(change);
		}

		if (overflow)
		{
			_operations.purge_folders();
			_operations.purge_sources();
			_operations.purge_assets(&_removed);
			_operations.rescan_folders();
			_operations.rescan_sources();

			// A lost event can also be an edit at an existing path.
			frame_vector_t<sid_t> existing = {};
			existing.reserve(_manager._table_assets.size());

			for (const auto& pair : _manager._table_assets)
			{
				if (!pair.second.runtime.is_engine_asset)
					existing.push_back(pair.first);
			}

			for (const sid_t guid : existing)
				refresh_asset(_manager._table_assets.at(guid));

			_operations.rescan_assets(NULL_SID, true, &_added);
			_changed = std::move(existing);
		}

		const string_t&				  cache_path	= editor_project_t::get()._runtime.cache_path;
		frame_vector_t<sid_t>		  guids_to_cook = {};
		frame_hash_map_t<sid_t, bool> checked		= {};

		const auto check_and_queue_if_stale = [&](sid_t guid) {
			const auto it = _manager._table_assets.find(guid);

			if (it == _manager._table_assets.end() || !checked.try_emplace(guid, true).second)
				return;

			const editor_asset_t&			 asset		= it->second;
			const editor_asset_descriptor_t* descriptor = _manager.find_descriptor(asset.descriptor);

			if (descriptor == nullptr || descriptor->cook_fn == nullptr)
				return;

			string_t source_full_path = {};

			if (descriptor->file_source && !_manager.resolve_source_full_path(asset.source_guid, source_full_path))
				return;

			const u64 expected_fp = editor_asset_cooker_t::compute_cook_fingerprint(*descriptor, source_full_path.c_str(), asset);
			const u64 current	  = asset.runtime.pending_fingerprint != 0 ? asset.runtime.pending_fingerprint : asset.runtime.fingerprint;

			if (expected_fp != current)
				guids_to_cook.push_back(guid);
		};

		for (const sid_t guid : _added)
		{
			const auto it = _manager._table_assets.find(guid);

			if (it == _manager._table_assets.end())
				continue;

			if (const auto* desc = _manager.find_descriptor(it->second.descriptor); desc != nullptr && desc->cook_fn != nullptr)
				it->second.runtime.fingerprint = editor_asset_validator_t::read_cached_fingerprint(cache_path, guid, desc->wire_version);

			check_and_queue_if_stale(guid);
		}

		for (const sid_t guid : _changed)
			check_and_queue_if_stale(guid);

		for (const sid_t source : _sources)
		{
			const auto links = _manager._assets_by_source.find(source);

			if (links != _manager._assets_by_source.end())
			{
				for (const sid_t guid : links->second)
					check_and_queue_if_stale(guid);
			}
		}

		if (_check_shaders && !overflow)
		{
			for (const sid_t guid : _manager._project_shaders)
				check_and_queue_if_stale(guid);
		}

		if (!_removed.empty())
			_operations.notify_assets_action(editor_asset_action_e::deleted, {.data = _removed.data(), .size = _removed.size()});

		if (!_moved.empty())
			_operations.notify_assets_action(editor_asset_action_e::moved, {.data = _moved.data(), .size = _moved.size()});

		if (!_added.empty())
			_operations.notify_assets_action(editor_asset_action_e::created, {.data = _added.data(), .size = _added.size()});

		if (!guids_to_cook.empty())
			_manager._importer.enqueue_cook({.data = guids_to_cook.data(), .size = guids_to_cook.size()});
	}

	void editor_asset_watcher_t::refresh_asset(editor_asset_t& asset)
	{
		editor_asset_t reloaded = {};

		if (!editor_asset_io_t::read_index(editor_asset_io_t::file_path(asset), reloaded, asset.runtime.file_hash))
			return;

		reloaded.runtime.parent_folder_guid = asset.runtime.parent_folder_guid;

		if (reloaded.guid != asset.guid)
		{
			reloaded.runtime.relative_path = asset.runtime.relative_path;
			_removed.push_back(asset.guid);
			_manager.remove_asset(asset.guid);
			_operations.insert_discovered_asset(std::move(reloaded), false, &_added);
			return;
		}

		reloaded.runtime.fingerprint		 = asset.runtime.fingerprint;
		reloaded.runtime.pending_fingerprint = asset.runtime.pending_fingerprint;
		const bool links_changed			 = asset.descriptor != reloaded.descriptor || asset.source_guid != reloaded.source_guid;

		if (links_changed)
			_manager.unindex_asset(asset);

		reloaded.runtime.relative_path = std::move(asset.runtime.relative_path);
		asset						   = std::move(reloaded);

		if (links_changed)
			_manager.index_asset(asset);

		_changed.push_back(asset.guid);
	}

	bool editor_asset_watcher_t::is_source_extension(sid_t extension)
	{
		if (_extensions.empty())
			_operations.collect_source_extensions(_extensions);

		return editor_asset_paths::contains_sid(_extensions, extension);
	}

	void editor_asset_watcher_t::discover_file(const string_t& path, sid_t extension)
	{
		if (extension == "sfg_asset"_hs)
		{
			_operations.scan_asset(path, false, &_added);
			return;
		}

		if (!is_source_extension(extension))
			return;

		const sid_t guid = TO_SID(path);
		_manager.upsert_source(guid, path, editor_asset_paths::compute_parent_folder_guid(path), false);
		_sources.push_back(guid);
	}

	void editor_asset_watcher_t::discover_folder(const string_t& path)
	{
		if (_operations.register_folder(path) == NULL_SID)
			return;

		// A directory moved into the project can arrive without child events.
		const string_t& root	  = editor_project_t::get()._runtime.assets_path;
		const string_t	full_path = root + path;

		editor_asset_paths::for_each_directory_entry(full_path.c_str(), true, [&](const std::filesystem::directory_entry& entry) {
			string_t relative = editor_asset_paths::make_relative_entry_path(root, entry.path());

			if (relative.empty() || _manager.find_file(relative) != nullptr)
				return;

			std::error_code ec = {};

			if (entry.is_directory(ec))
				_operations.register_folder(std::move(relative));
			else if (entry.is_regular_file(ec))
			{
				const string_t ext = file_system_t::get_file_extension(relative);
				discover_file(relative, editor_asset_paths::hash_lower_extension(ext.data(), ext.size()));
			}
		});
	}

	void editor_asset_watcher_t::apply_file_change(const editor_file_change_t& change)
	{
		using file_type_e	= editor_asset_manager_t::file_type_e;
		using file_lookup_t = editor_asset_manager_t::file_lookup_t;

		const auto& files = _manager._files_by_path_hash;
		auto		match = files.find(change.path_id);

		if (change.previous_path_id != NULL_SID && change.previous_path_id != change.path_id)
		{
			const auto previous = files.find(change.previous_path_id);

			if (previous != files.end() && match != files.end())
			{
				// A replacement at a known destination has two indexed paths to reconcile.
				apply_file_change({.path_id = change.previous_path_id});
				match = files.find(change.path_id);
			}
			else if (previous != files.end())
				match = previous;
		}

		const bool known = match != files.end();

		if (!known && change.relative_path.empty())
			return;

		const file_lookup_t file		  = known ? match->second : file_lookup_t{};
		string_t			fallback_path = {};

		if (change.relative_path.empty())
			fallback_path = _manager.indexed_path(file);

		const string_t& path	  = change.relative_path.empty() ? fallback_path : change.relative_path;
		const string_t	full_path = editor_project_t::get()._runtime.assets_path + path;
		std::error_code ec		  = {};
		const auto		status	  = std::filesystem::status(full_path, ec);

		if (ec && status.type() != std::filesystem::file_type::not_found)
			return;

		const bool	   directory = std::filesystem::is_directory(status);
		const bool	   regular	 = std::filesystem::is_regular_file(status);
		const string_t ext		 = file_system_t::get_file_extension(path);
		const sid_t	   extension = editor_asset_paths::hash_lower_extension(ext.data(), ext.size());
		const bool	   renamed	 = known && !change.relative_path.empty() && path != _manager.indexed_path(file);

		// Shared includes can affect shaders other than the directly indexed source.
		const bool shader_include = extension == "hlsli"_hs || extension == "h"_hs;
		const bool unlinked_hlsl  = extension == "hlsl"_hs && (!known || !_manager._assets_by_source.contains(file.guid));

		if (shader_include || unlinked_hlsl)
			_check_shaders = true;

		if (known && file.type == file_type_e::folder)
		{
			if (directory && !renamed)
				return;

			const string_t old_path = _manager.indexed_path(file);

			if (directory)
			{
				_operations.relocate_folder(old_path, path, _moved, &_sources);
				return;
			}

			_operations.remove_folder_paths(old_path);

			const size_t first = _removed.size();

			for (const auto& pair : _manager._table_assets)
			{
				const auto& runtime = pair.second.runtime;

				if (!runtime.is_engine_asset && editor_asset_paths::is_strict_descendant_path(runtime.relative_path, old_path))
					_removed.push_back(pair.first);
			}

			for (size_t i = first; i < _removed.size(); ++i)
				_manager.remove_missing_asset(_removed[i]);
		}
		else if (known && file.type == file_type_e::source)
		{
			if (regular && !renamed)
			{
				_sources.push_back(file.guid);
				return;
			}

			if (regular && is_source_extension(extension))
			{
				_operations.relocate_source(file.guid, path);
				_sources.push_back(TO_SID(path));
				return;
			}

			_operations.remove_source(file.guid);
		}
		else if (known)
		{
			editor_asset_t& asset = _manager._table_assets.at(file.guid);

			if (regular && extension == "sfg_asset"_hs)
			{
				if (renamed)
				{
					_operations.relocate_asset(asset, path);
					_moved.push_back(file.guid);
				}

				refresh_asset(asset);
				return;
			}

			_removed.push_back(file.guid);
			_manager.remove_missing_asset(file.guid);
		}

		if (directory)
			discover_folder(path);
		else if (regular)
			discover_file(path, extension);
	}
}
