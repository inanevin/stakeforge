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

#include "editor/commands/editor_command_skeleton.hpp"
#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/ui/panels/editor_panel_skeleton_viewer.hpp"

#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		chunk_handle32_t edits_to_aux(editor_command_system_t& system, const skeleton_def_t& skeleton)
		{
			ostream_t stream = {};

			stream << static_cast<u32>(skeleton.slots.size());

			for (const skeleton_slot_def_t& slot : skeleton.slots)
			{
				if (!reflection_registry_t::get().type_to_stream(type_id_t<skeleton_slot_def_t>::value, const_cast<skeleton_slot_def_t*>(&slot), nullptr, stream))
				{
					SFG_ERR("failed to serialize skeleton slot");
					return {};
				}
			}

			stream << static_cast<u32>(skeleton.masks.size());

			for (const skeleton_mask_def_t& mask : skeleton.masks)
			{
				if (!reflection_registry_t::get().type_to_stream(type_id_t<skeleton_mask_def_t>::value, const_cast<skeleton_mask_def_t*>(&mask), nullptr, stream))
				{
					SFG_ERR("failed to serialize skeleton mask");
					return {};
				}
			}

			stream << skeleton.motion_joint_index;
			stream << skeleton.preview_mesh;
			stream << skeleton.preview_animation;

			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(stream.get_size(), alignof(u8));

			SFG_MEMCPY(system.get_aux_data().get<u8>(handle), stream.get_raw(), stream.get_size());
			return handle;
		}

		bool edits_from_aux(editor_command_system_t& system, editor_panel_skeleton_viewer_t& viewer, chunk_handle32_t handle, u32 selected_joint, u32 selected_slot)
		{
			istream_t stream(system.get_aux_data().get<u8>(handle), handle.size);
			u32		  count = 0;

			stream >> count;

			vector_t<skeleton_slot_def_t> slots = {};
			slots.resize(count);

			for (skeleton_slot_def_t& slot : slots)
			{
				if (!reflection_registry_t::get().type_from_stream(type_id_t<skeleton_slot_def_t>::value, &slot, nullptr, stream))
				{
					SFG_ERR("failed to deserialize skeleton slot");
					return false;
				}
			}

			stream >> count;

			vector_t<skeleton_mask_def_t> masks = {};

			masks.resize(count);

			for (skeleton_mask_def_t& mask : masks)
			{
				if (!reflection_registry_t::get().type_from_stream(type_id_t<skeleton_mask_def_t>::value, &mask, nullptr, stream))
				{
					SFG_ERR("failed to deserialize skeleton mask");
					return false;
				}
			}

			u32				  motion_joint		= SKELETON_JOINT_NO_PARENT;
			resource_handle_t preview_mesh		= NULL_RESOURCE_HANDLE;
			resource_handle_t preview_animation = NULL_RESOURCE_HANDLE;

			stream >> motion_joint;
			stream >> preview_mesh;
			stream >> preview_animation;
			viewer.apply_edits(std::move(slots), std::move(masks), selected_joint, selected_slot, motion_joint, preview_mesh, preview_animation);

			return true;
		}

		bool save_skeleton_asset(editor_panel_skeleton_viewer_t& viewer)
		{
			if (viewer.get_skeleton_guid() == NULL_SID)
				return false;

			const skeleton_def_t& skeleton		  = viewer.get_skeleton_def();
			nlohmann::json		  embedded_source = nlohmann::json::object();

			if (!reflection_registry_t::get().type_to_json(type_id_t<skeleton_def_t>::value, &viewer.get_skeleton_def(), nullptr, embedded_source))
			{
				SFG_ERR("failed to serialize skeleton definition for asset {0}", viewer.get_skeleton_guid());
				return false;
			}

			embedded_source.erase("preview_mesh");
			embedded_source.erase("preview_animation");
			embedded_source["schema"] = "sfg.schema.skeleton";

			nlohmann::json editor_metadata		 = nlohmann::json::object();
			editor_metadata["preview_mesh"]		 = skeleton.preview_mesh;
			editor_metadata["preview_animation"] = skeleton.preview_animation;

			editor_asset_operations_t& operations = editor_asset_manager_v2_t::get().get_operations();

			if (!operations.save_embedded_source(viewer.get_skeleton_guid(), embedded_source.dump()) || !operations.save_editor_metadata(viewer.get_skeleton_guid(), editor_metadata.dump()))
			{
				SFG_ERR("failed to save skeleton asset {0}", viewer.get_skeleton_guid());
				return false;
			}

			return true;
		}

		bool skeleton_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_skeleton_edit_payload_t& payload = system.get_payload_as<editor_command_skeleton_edit_payload_t>(command);
			editor_panel_skeleton_viewer_t&				  viewer  = *static_cast<editor_panel_skeleton_viewer_t*>(command.user_data);

			if (!edits_from_aux(system, viewer, payload.previous_stream, payload.previous_joint, payload.previous_slot))
				return false;

			save_skeleton_asset(viewer);
			return true;
		}

		bool skeleton_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_skeleton_edit_payload_t& payload = system.get_payload_as<editor_command_skeleton_edit_payload_t>(command);
			editor_panel_skeleton_viewer_t&				  viewer  = *static_cast<editor_panel_skeleton_viewer_t*>(command.user_data);

			if (!edits_from_aux(system, viewer, payload.post_stream, payload.post_joint, payload.post_slot))
				return false;

			save_skeleton_asset(viewer);
			return true;
		}

		bool skeleton_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_skeleton_edit_payload_t& payload = system.get_payload_as<editor_command_skeleton_edit_payload_t>(command);

			system.get_aux_data().free(payload.previous_stream);
			system.get_aux_data().free(payload.post_stream);
			payload = {};
			return true;
		}
	}

	bool editor_command_skeleton_edit_t::begin(editor_panel_skeleton_viewer_t& viewer)
	{
		SFG_ASSERT(!viewer._edit_previous_stream);

		editor_command_system_t& command_system = editor_command_system_t::get();
		const chunk_handle32_t	 stream			= edits_to_aux(command_system, viewer.get_skeleton_def());

		if (!stream)
			return false;

		viewer._edit_previous_stream = stream;
		viewer._edit_previous_joint	 = viewer._selected_joint_index;
		viewer._edit_previous_slot	 = viewer._selected_slot_index;

		return true;
	}

	bool editor_command_skeleton_edit_t::submit(editor_panel_skeleton_viewer_t& viewer, const char* debug_name, bool notify)
	{
		SFG_ASSERT(viewer._edit_previous_stream);

		editor_command_system_t& command_system = editor_command_system_t::get();
		const chunk_handle32_t	 post_stream	= edits_to_aux(command_system, viewer.get_skeleton_def());

		if (!post_stream)
		{
			edits_from_aux(command_system, viewer, viewer._edit_previous_stream, viewer._edit_previous_joint, viewer._edit_previous_slot);
			command_system.get_aux_data().free(viewer._edit_previous_stream);
			viewer._edit_previous_stream = {};

			return false;
		}

		const bool is_same = viewer._edit_previous_stream.size == post_stream.size && SFG_MEMCMP(command_system.get_aux_data().get<u8>(viewer._edit_previous_stream), command_system.get_aux_data().get<u8>(post_stream), post_stream.size) == 0;

		if (is_same)
		{
			command_system.get_aux_data().free(viewer._edit_previous_stream);
			command_system.get_aux_data().free(post_stream);
			viewer._edit_previous_stream = {};

			return true;
		}

		const editor_command_skeleton_edit_payload_t payload{
			.previous_stream = viewer._edit_previous_stream,
			.post_stream	 = post_stream,
			.previous_joint	 = viewer._edit_previous_joint,
			.previous_slot	 = viewer._edit_previous_slot,
			.post_joint		 = viewer._selected_joint_index,
			.post_slot		 = viewer._selected_slot_index,
		};

		const editor_command_issue_desc_t desc{
			.undo		= skeleton_edit_undo,
			.redo		= skeleton_edit_redo,
			.cleanup	= skeleton_edit_cleanup,
			.user_data	= &viewer,
			.debug_name = debug_name,
			.type		= editor_command_type_e::skeleton_edit,
			.run_redo	= false,
			.notify		= notify,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			edits_from_aux(command_system, viewer, viewer._edit_previous_stream, viewer._edit_previous_joint, viewer._edit_previous_slot);
			command_system.get_aux_data().free(viewer._edit_previous_stream);
			command_system.get_aux_data().free(post_stream);
			viewer._edit_previous_stream = {};
			SFG_ERR("failed to issue skeleton edit command");

			return false;
		}

		viewer._edit_previous_stream = {};
		save_skeleton_asset(viewer);

		return true;
	}

	void editor_command_skeleton_edit_t::cancel(editor_panel_skeleton_viewer_t& viewer)
	{
		if (!viewer._edit_previous_stream)
			return;

		editor_command_system_t::get().get_aux_data().free(viewer._edit_previous_stream);
		viewer._edit_previous_stream = {};
	}
}
