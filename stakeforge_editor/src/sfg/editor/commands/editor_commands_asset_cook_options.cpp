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

#include "editor/commands/editor_commands_asset_cook_options.hpp"
#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/editor_command_system.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>

namespace sfg
{
	namespace
	{
		chunk_handle32_t copy_asset_ids_to_aux(editor_command_system_t& system, span_t<const sid_t> asset_ids)
		{
			sid_t*				   dst	  = nullptr;
			const chunk_handle32_t handle = system.get_aux_data().allocate<sid_t>(asset_ids.size, dst);
			SFG_MEMCPY(dst, asset_ids.data, sizeof(sid_t) * asset_ids.size);
			return handle;
		}

		chunk_handle32_t copy_text_to_aux(editor_command_system_t& system, const string_t& text)
		{
			if (text.empty())
				return {};

			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(text.size(), alignof(char));
			SFG_MEMCPY(system.get_aux_data().get<char>(handle), text.data(), text.size());
			return handle;
		}

		chunk_handle32_t copy_jsons_to_aux(editor_command_system_t& system, span_t<const string_t> jsons)
		{
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(sizeof(chunk_handle32_t) * jsons.size, alignof(chunk_handle32_t));
			chunk_handle32_t*	   dst	  = system.get_aux_data().get<chunk_handle32_t>(handle);

			for (size_t i = 0; i < jsons.size; ++i)
				dst[i] = copy_text_to_aux(system, jsons.data[i]);

			return handle;
		}

		void free_jsons(editor_command_system_t& system, chunk_handle32_t jsons_handle, u32 count)
		{
			if (!jsons_handle)
				return;

			chunk_handle32_t* jsons = system.get_aux_data().get<chunk_handle32_t>(jsons_handle);

			for (u32 i = 0; i < count; ++i)
			{
				if (jsons[i])
				{
					system.get_aux_data().free(jsons[i]);
					jsons[i] = {};
				}
			}

			system.get_aux_data().free(jsons_handle);
		}

		bool cook_options_equal(span_t<const string_t> a, span_t<const string_t> b)
		{
			if (a.size != b.size)
				return false;

			for (size_t i = 0; i < a.size; ++i)
			{
				if (a.data[i] != b.data[i])
					return false;
			}

			return true;
		}

		bool apply_cook_options_jsons(editor_command_system_t& system, const editor_command_asset_cook_options_edit_payload_t& payload, chunk_handle32_t jsons_handle)
		{
			const sid_t*			asset_ids = system.get_aux_data().get<sid_t>(payload.asset_ids);
			const chunk_handle32_t* jsons	  = system.get_aux_data().get<chunk_handle32_t>(jsons_handle);

			frame_vector_t<string_t> cook_options = {};
			cook_options.reserve(payload.count);

			for (u32 i = 0; i < payload.count; ++i)
			{
				if (jsons[i] && jsons[i].size > 0)
				{
					const char* text = system.get_aux_data().get<char>(jsons[i]);
					cook_options.emplace_back(text, jsons[i].size);
				}
				else
					cook_options.emplace_back();
			}

			return editor_asset_manager_v2_t::get().get_operations().save_cook_options({.data = asset_ids, .size = payload.count}, {.data = cook_options.data(), .size = cook_options.size()});
		}

		bool asset_cook_options_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_asset_cook_options_edit_payload_t& payload = system.get_payload_as<editor_command_asset_cook_options_edit_payload_t>(command);
			return apply_cook_options_jsons(system, payload, payload.previous_jsons);
		}

		bool asset_cook_options_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_asset_cook_options_edit_payload_t& payload = system.get_payload_as<editor_command_asset_cook_options_edit_payload_t>(command);
			return apply_cook_options_jsons(system, payload, payload.post_jsons);
		}

		bool asset_cook_options_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_asset_cook_options_edit_payload_t& payload = system.get_payload_as<editor_command_asset_cook_options_edit_payload_t>(command);
			free_jsons(system, payload.previous_jsons, payload.count);
			free_jsons(system, payload.post_jsons, payload.count);

			if (payload.asset_ids)
				system.get_aux_data().free(payload.asset_ids);

			payload = {};
			return true;
		}
	}

	bool editor_command_asset_cook_options_edit_t::edit(sid_t asset_id, const string_t& previous_json, const string_t& post_json)
	{
		return edit({.data = &asset_id, .size = 1}, {.data = &previous_json, .size = 1}, {.data = &post_json, .size = 1});
	}

	bool editor_command_asset_cook_options_edit_t::edit(span_t<const sid_t> asset_ids, span_t<const string_t> previous_jsons, span_t<const string_t> post_jsons)
	{
		if (asset_ids.size == 0 || previous_jsons.size != asset_ids.size || post_jsons.size != asset_ids.size)
			return false;

		if (cook_options_equal(previous_jsons, post_jsons))
			return true;

		editor_command_system_t& command_system = editor_command_system_t::get();

		editor_command_asset_cook_options_edit_payload_t payload = {};
		payload.asset_ids										 = copy_asset_ids_to_aux(command_system, asset_ids);
		payload.previous_jsons									 = copy_jsons_to_aux(command_system, previous_jsons);
		payload.post_jsons										 = copy_jsons_to_aux(command_system, post_jsons);
		payload.count											 = static_cast<u32>(asset_ids.size);

		const editor_command_issue_desc_t desc{
			.undo		= asset_cook_options_edit_undo,
			.redo		= asset_cook_options_edit_redo,
			.cleanup	= asset_cook_options_edit_cleanup,
			.debug_name = "Asset Cook Options Edit",
			.type		= editor_command_type_e::asset_cook_options_edit,
			.notify		= false,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue asset cook options edit command");
			return false;
		}

		return true;
	}
}
