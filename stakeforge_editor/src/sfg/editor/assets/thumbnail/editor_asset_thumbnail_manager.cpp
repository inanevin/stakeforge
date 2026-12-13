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

#include "editor/assets/thumbnail/editor_asset_thumbnail_manager.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"
#include "editor/assets/thumbnail/editor_thumbnail_render_service.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_project.hpp"

#include <sfg/core/data/char_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/texture.hpp>

#include <algorithm>

namespace sfg
{
	void editor_asset_thumbnail_manager_t::init()
	{
		editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();
		_render_requests.reserve(asset_manager.get_assets().size());

		if (_action_listener.is_null())
			_action_listener = asset_manager.get_operations().add_action_listener(on_assets_action, this);

		enqueue_stale_render_thumbnails();
	}

	void editor_asset_thumbnail_manager_t::uninit()
	{
		if (!_action_listener.is_null())
		{
			editor_asset_manager_t::get().get_operations().remove_action_listener(_action_listener);
			_action_listener = {};
		}

		_render_requests.resize(0);

		for (thumbnail_lru_t& thumbnail : _thumbnails)
		{
			if (thumbnail.thumbnail_guid != NULL_SID)
				resource_manager_t::get().unload_resource(thumbnail.thumbnail_guid);

			thumbnail = {};
		}
	}

	void editor_asset_thumbnail_manager_t::enqueue_stale_render_thumbnails()
	{
		const string_t& cache_path = editor_project_t::get()._runtime.cache_path;

		if (cache_path.empty())
			return;

		const editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();

		for (const auto& pair : asset_manager.get_assets())
		{
			const editor_asset_t& asset = pair.second;

			if (asset.runtime.is_broken() || asset.thumbnail_guid == NULL_SID || asset.runtime.fingerprint == 0)
				continue;

			const editor_asset_descriptor_t* descriptor = asset_manager.find_descriptor(asset.descriptor);

			if (descriptor == nullptr || descriptor->thumbnail_mode != editor_asset_thumbnail_mode_e::gpu_rendered)
				continue;

			const u64 thumb_fingerprint = editor_asset_validator_t::read_cached_fingerprint(cache_path, asset.thumbnail_guid, texture_loader_t::WIRE_VERSION);

			if (thumb_fingerprint != editor_asset_thumbnailer_t::make_thumbnail_fingerprint(asset.runtime.fingerprint))
				request_render(asset.guid);
		}
	}

	void editor_asset_thumbnail_manager_t::tick()
	{
		editor_thumbnail_render_service_t& render_service = editor_thumbnail_render_service_t::get();

		if (!_render_requests.empty())
		{
			const editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();

			for (const sid_t asset_guid : _render_requests)
			{
				const editor_asset_t* asset = asset_manager.find_asset(asset_guid);

				if (asset == nullptr || asset->runtime.is_broken() || asset->thumbnail_guid == NULL_SID)
					continue;

				const editor_asset_descriptor_t* descriptor = asset_manager.find_descriptor(asset->descriptor);

				if (descriptor == nullptr || descriptor->thumbnail_mode != editor_asset_thumbnail_mode_e::gpu_rendered)
					continue;

				const string_t display_name = !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : string_t();
				render_service.request_thumbnail(asset->guid, asset->thumbnail_guid, asset->descriptor, asset->runtime.fingerprint, display_name.c_str());
			}

			_render_requests.resize(0);
		}

		if (render_service.has_pending_work())
			editor_app_t::get().stop_render();

		render_service.tick();
	}

	void editor_asset_thumbnail_manager_t::request_thumbnail(sid_t thumbnail_guid)
	{
		if (thumbnail_guid == NULL_SID || editor_asset_manager_t::get().is_builtin_thumbnail(thumbnail_guid))
			return;

		const u64		 tick		= editor_app_t::get().get_tick_count();
		thumbnail_lru_t* candidate	= nullptr;
		u64				 oldest_age = 0;

		for (thumbnail_lru_t& thumbnail : _thumbnails)
		{
			if (thumbnail.thumbnail_guid == thumbnail_guid)
			{
				thumbnail.last_used_tick = tick;
				return;
			}

			if (thumbnail.thumbnail_guid == NULL_SID)
			{
				if (candidate == nullptr || candidate->thumbnail_guid != NULL_SID)
					candidate = &thumbnail;

				continue;
			}

			const u64 age = tick - thumbnail.last_used_tick;

			if (age > 2 * REQUEST_INTERVAL_TICKS && (candidate == nullptr || (candidate->thumbnail_guid != NULL_SID && age > oldest_age)))
			{
				candidate  = &thumbnail;
				oldest_age = age;
			}
		}

		if (candidate == nullptr)
			return;

		char  guid_text[32] = {};
		char* guid_cur		= guid_text;
		char_util::append_u64(guid_cur, guid_text + sizeof(guid_text), thumbnail_guid);

		_cache_path = editor_project_t::get()._runtime.cache_path;
		_cache_path += guid_text;
		_cache_path += ".sfg_bin";

		if (!file_system_t::exists(_cache_path.c_str()))
			return;

		resource_manager_t& resource_manager = resource_manager_t::get();

		if (candidate->thumbnail_guid != NULL_SID)
			resource_manager.unload_resource(candidate->thumbnail_guid);

		*candidate = {};

		if (resource_manager.load_resource(thumbnail_guid, resource_type_e::texture) != resource_state_e::failed)
			*candidate = {.thumbnail_guid = thumbnail_guid, .last_used_tick = tick};
	}

	void editor_asset_thumbnail_manager_t::on_thumbnail_regenerated(sid_t thumbnail_guid)
	{
		for (thumbnail_lru_t& thumbnail : _thumbnails)
		{
			if (thumbnail.thumbnail_guid != thumbnail_guid || thumbnail_guid == NULL_SID)
				continue;

			if (resource_manager_t::get().reload_resource(thumbnail_guid) == resource_state_e::failed)
				thumbnail = {};

			return;
		}
	}

	void editor_asset_thumbnail_manager_t::request_render(sid_t asset_guid)
	{
		if (asset_guid == NULL_SID)
			return;

		if (std::find(_render_requests.begin(), _render_requests.end(), asset_guid) == _render_requests.end())
			_render_requests.push_back(asset_guid);
	}

	void editor_asset_thumbnail_manager_t::remove_asset(sid_t asset_guid, sid_t thumbnail_guid)
	{
		const auto request_end = std::remove(_render_requests.begin(), _render_requests.end(), asset_guid);
		_render_requests.erase(request_end, _render_requests.end());

		editor_thumbnail_render_service_t::get().cancel_asset(asset_guid);

		for (thumbnail_lru_t& thumbnail : _thumbnails)
		{
			if (thumbnail.thumbnail_guid != thumbnail_guid || thumbnail_guid == NULL_SID)
				continue;

			resource_manager_t::get().unload_resource(thumbnail_guid);
			thumbnail = {};
			return;
		}
	}

	void editor_asset_thumbnail_manager_t::on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_guids, void* user_data)
	{
		editor_asset_thumbnail_manager_t& thumbnail_manager = *static_cast<editor_asset_thumbnail_manager_t*>(user_data);

		if (action == editor_asset_action_e::cooked)
		{
			resource_manager_t& resource_manager = resource_manager_t::get();

			for (size_t i = 0; i < asset_guids.size; ++i)
			{
				const sid_t asset_guid = asset_guids.data[i];

				if (resource_manager.find_entry(asset_guid) != nullptr)
					resource_manager.reload_resource(asset_guid);

				const editor_asset_t* asset = asset_manager.find_asset(asset_guid);

				if (asset == nullptr || asset->runtime.is_broken())
					continue;

				const editor_asset_descriptor_t* descriptor = asset_manager.find_descriptor(asset->descriptor);

				if (descriptor == nullptr)
					continue;

				if (descriptor->thumbnail_mode == editor_asset_thumbnail_mode_e::cpu_generated)
					thumbnail_manager.on_thumbnail_regenerated(asset->thumbnail_guid);
				else if (descriptor->thumbnail_mode == editor_asset_thumbnail_mode_e::gpu_rendered)
					thumbnail_manager.request_render(asset_guid);
			}

			return;
		}

		if (action == editor_asset_action_e::deleted)
		{
			for (size_t i = 0; i < asset_guids.size; ++i)
			{
				const sid_t			  asset_guid = asset_guids.data[i];
				const editor_asset_t* asset		 = asset_manager.find_asset(asset_guid);
				sid_t				  thumb_guid = NULL_SID;

				if (asset != nullptr)
				{
					const editor_asset_descriptor_t* descriptor = asset_manager.find_descriptor(asset->descriptor);

					if (descriptor != nullptr && descriptor->thumbnail_mode != editor_asset_thumbnail_mode_e::builtin)
						thumb_guid = asset->thumbnail_guid;
				}

				thumbnail_manager.remove_asset(asset_guid, thumb_guid);
			}
		}
	}
}
