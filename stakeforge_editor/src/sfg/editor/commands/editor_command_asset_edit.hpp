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

#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_command_snapshot.hpp"
#include "editor/editor_command_system.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/memory/memory.hpp>

#include <algorithm>

namespace sfg
{
	template <typename T, bool cook_options = false> struct editor_command_asset_edit_t
	{
		chunk_handle32_t			 ids		 = {};
		editor_command_snapshot_t<T> definitions = {};

		static bool issue(span_t<const sid_t> assets, span_t<const T> previous, span_t<const T> post, editor_command_type_e type, const char* name)
		{
			if (assets.size == 0 || previous.size != assets.size || post.size != assets.size)
				return false;

			if (std::equal(previous.begin(), previous.end(), post.begin()))
				return true;

			editor_command_system_t& system	 = editor_command_system_t::get();
			chunk_allocator_t&		 storage = system.get_aux_data();
			sid_t*					 data	 = nullptr;
			const chunk_handle32_t	 handle	 = storage.allocate<sid_t>(assets.size, data);
			SFG_MEMCPY(data, assets.data, sizeof(sid_t) * assets.size);

			const editor_command_asset_edit_t payload{
				.ids		 = handle,
				.definitions = editor_command_snapshot_t<T>::capture(storage, previous, post),
			};

			const editor_command_issue_desc_t desc{
				.undo		= apply<true>,
				.redo		= apply<false>,
				.cleanup	= cleanup,
				.debug_name = name,
				.type		= type,
				.notify		= false,
			};

			return !system.issue_command(desc, payload).is_null();
		}

	private:
		template <bool undo> static bool apply(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_asset_edit_t&	  payload = system.get_payload_as<editor_command_asset_edit_t>(command);
			const chunk_allocator_t&			  storage = system.get_aux_data();
			const sid_t*						  assets  = storage.get<sid_t>(payload.ids);
			const T*							  values  = payload.definitions.get(storage, undo);
			frame_vector_t<editor_asset_update_t> updates = {};
			updates.reserve(payload.definitions.count);

			for (u32 i = 0; i < payload.definitions.count; ++i)
			{
				if constexpr (cook_options)
					updates.push_back({.guid = assets[i], .options = &values[i]});
				else
					updates.push_back({.guid = assets[i], .source = &values[i]});
			}

			return editor_asset_manager_t::get().get_operations().save_assets({.data = updates.data(), .size = updates.size()});
		}

		static bool cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_asset_edit_t& payload = system.get_payload_as<editor_command_asset_edit_t>(command);
			chunk_allocator_t&			 storage = system.get_aux_data();
			payload.definitions.destroy(storage);
			storage.free(payload.ids);
			return true;
		}
	};
}
