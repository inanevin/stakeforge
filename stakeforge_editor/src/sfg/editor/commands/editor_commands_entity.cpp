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
#include "editor/commands/editor_commands_entity.hpp"
#include "editor_command_entity_util.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/editor_command_system.hpp"
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

namespace sfg
{
	namespace
	{
		chunk_handle32_t copy_stream_to_aux(editor_command_system_t& system, const ostream_t& stream)
		{
			if (stream.get_size() == 0)
				return {};

			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(stream.get_size(), alignof(u8));
			SFG_MEMCPY(system.get_aux_data().get<u8>(handle), stream.get_raw(), stream.get_size());
			return handle;
		}

		void free_selection(editor_command_system_t& system, chunk_handle32_t& handle)
		{
			if (handle)
			{
				system.get_aux_data().free(handle);
				handle = {};
			}
		}

		chunk_handle32_t copy_entity_parents_to_aux(editor_command_system_t& system, const world_t& world, const frame_vector_t<entity_id_t>& entities)
		{
			entity_guid_t*		   dst	  = nullptr;
			const chunk_handle32_t handle = system.get_aux_data().allocate<entity_guid_t>(entities.size(), dst);

			for (size_t i = 0; i < entities.size(); ++i)
				dst[i] = world.get_entity_guid(world.get_entity_parent(entities[i]));

			return handle;
		}

		chunk_handle32_t create_entity_array(editor_command_system_t& system, size_t count, entity_guid_t value)
		{
			entity_guid_t*		   dst	  = nullptr;
			const chunk_handle32_t handle = system.get_aux_data().allocate<entity_guid_t>(count, dst);

			for (size_t i = 0; i < count; ++i)
				dst[i] = value;

			return handle;
		}

		chunk_handle32_t create_stream_array(editor_command_system_t& system, size_t count)
		{
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(sizeof(chunk_handle32_t) * count, alignof(chunk_handle32_t));
			SFG_MEMSET(system.get_aux_data().get<chunk_handle32_t>(handle), 0, handle.size);
			return handle;
		}

		void free_streams(editor_command_system_t& system, chunk_handle32_t streams_handle, u32 count)
		{
			if (!streams_handle)
				return;

			chunk_handle32_t* streams = system.get_aux_data().get<chunk_handle32_t>(streams_handle);
			for (u32 i = 0; i < count; ++i)
			{
				if (streams[i])
				{
					system.get_aux_data().free(streams[i]);
					streams[i] = {};
				}
			}
		}

		bool create_entity_undo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_create_entity_payload_t& payload = system.get_payload_as<editor_command_create_entity_payload_t>(command);
			world_t&								world	= editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			const entity_id_t						entity	= world.find_by_guid(payload.guid);

			if (entity == NULL_ENTITY_ID)
				return false;

			if (payload.folder_guid != 0 && payload.guid != NULL_ENTITY_GUID)
			{
				const entity_guid_t guid = payload.guid;
				editor_world_controller_t::get().get_editor_world(payload.world)->get_edit_context().deassign_entities_from_folder({.data = &guid, .size = 1});
			}

			world.destroy_entity_tree(entity);
			world_util_t::sync_resources(world);
			editor_command_entity_util_t::restore_selection(payload.world, system.get_aux_data(), payload.previous_selection, payload.previous_anchor_guid);

			return true;
		}

		bool create_entity_redo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_create_entity_payload_t& payload		 = system.get_payload_as<editor_command_create_entity_payload_t>(command);
			editor_world_t&							editor_world = *editor_world_controller_t::get().get_editor_world(payload.world);
			world_t&								world		 = editor_world.get_world();
			const entity_id_t						parent		 = world.find_by_guid(payload.parent_guid);

			if (payload.parent_guid != NULL_ENTITY_GUID && parent == NULL_ENTITY_ID)
				return false;

			if (world.find_by_guid(payload.guid) != NULL_ENTITY_ID)
				return false;

			const entity_id_t entity = world.create_entity(payload.name, payload.guid);

			if (parent != NULL_ENTITY_ID)
				world.attach_to(entity, parent, false);

			switch (payload.preset)
			{
			case editor_entity_preset_e::decal:
				world.get_component_table<component_decal_renderer_t>().add_or_get_as<component_decal_renderer_t>(entity);
				world_util_t::sync_resources(world);
				break;
			case editor_entity_preset_e::camera:
				world.get_component_table<component_camera_t>().add_or_get_as<component_camera_t>(entity);
				break;
			case editor_entity_preset_e::directional_light:
			case editor_entity_preset_e::point_light:
			case editor_entity_preset_e::spot_light:
			case editor_entity_preset_e::area_light: {
				component_light_t& light = world.get_component_table<component_light_t>().add_or_get_as<component_light_t>(entity);

				light.type = static_cast<light_type_e>(static_cast<u8>(payload.preset) - static_cast<u8>(editor_entity_preset_e::directional_light));
				break;
			}

			case editor_entity_preset_e::ground:
			case editor_entity_preset_e::character: {
				const bool				   ground	= payload.preset == editor_entity_preset_e::ground;
				component_mesh_renderer_t& renderer = world.get_component_table<component_mesh_renderer_t>().add_or_get_as<component_mesh_renderer_t>(entity);

				renderer.mesh = ground ? DEFAULT_MESH_PLANE_GUID : DEFAULT_MESH_CAPSULE_GUID;
				renderer.materials.resize(0);
				renderer.materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);

				if (ground)
				{
					world.set_entity_scale_local(entity, {10.0f, 1.0f, 10.0f});

					component_physical_t& physical = world.get_component_table<component_physical_t>().add_or_get_as<component_physical_t>(entity);

					physical.shape			= physics_shape_type_e::box;
					physical.motion_type	= physics_motion_type_e::static_body;
					physical.half_extent	= {0.5f, 0.05f, 0.5f};
					physical.local_position = {0.0f, -0.05f, 0.0f};
				}
				else
				{
					component_character_mover_t& mover = world.get_component_table<component_character_mover_t>().add_or_get_as<component_character_mover_t>(entity);

					mover.radius	  = 0.5f;
					mover.half_height = 0.5f;

					world.set_entity_pos_local(entity, {0.0f, 1.0f, 0.0f});
				}

				world_util_t::sync_resources(world);
				break;
			}

			case editor_entity_preset_e::empty:
				break;
			}

			payload.guid = world.get_entity_guid(entity);

			if (payload.folder_guid != 0)
			{
				editor_world_edit_context_t&	   metadata = editor_world.get_edit_context();
				const editor_world_folder_handle_t folder	= metadata.get_folder_handle(payload.folder_guid);

				if (!folder.is_null())
					metadata.assign_entities_to_folder(folder, {.data = &payload.guid, .size = 1});
			}

			editor_world.get_edit_context().apply_entity_selection({.data = &entity, .size = 1}, entity);

			return true;
		}

		bool create_entity_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_create_entity_payload_t& payload = system.get_payload_as<editor_command_create_entity_payload_t>(command);
			free_selection(system, payload.previous_selection);
			return true;
		}

		bool duplicate_entity_undo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_duplicate_entity_payload_t& payload	= system.get_payload_as<editor_command_duplicate_entity_payload_t>(command);
			world_t&								   world	= editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			frame_vector_t<entity_id_t>				   entities = {};

			if (!editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.entity_guids, entities))
				return false;

			for (size_t i = entities.size(); i-- > 0;)
			{
				if (world.is_alive(entities[i]))
					world.destroy_entity_tree(entities[i]);
			}

			world_util_t::sync_resources(world);
			editor_command_entity_util_t::restore_selection(payload.world, system.get_aux_data(), payload.previous_selection, payload.previous_anchor_guid);

			return true;
		}

		bool duplicate_entity_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_duplicate_entity_payload_t& payload = system.get_payload_as<editor_command_duplicate_entity_payload_t>(command);
			free_selection(system, payload.previous_selection);
			free_streams(system, payload.streams, payload.count);

			if (payload.streams)
			{
				system.get_aux_data().free(payload.streams);
				payload.streams = {};
			}

			if (payload.source_guids)
			{
				system.get_aux_data().free(payload.source_guids);
				payload.source_guids = {};
			}

			if (payload.parent_guids)
			{
				system.get_aux_data().free(payload.parent_guids);
				payload.parent_guids = {};
			}

			if (payload.entity_guids)
			{
				system.get_aux_data().free(payload.entity_guids);
				payload.entity_guids = {};
			}

			return true;
		}

		bool duplicate_entity_redo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_duplicate_entity_payload_t& payload	= system.get_payload_as<editor_command_duplicate_entity_payload_t>(command);
			world_t&								   world	= editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			entity_guid_t*							   guids	= system.get_aux_data().get<entity_guid_t>(payload.entity_guids);
			const entity_guid_t*					   sources	= system.get_aux_data().get<entity_guid_t>(payload.source_guids);
			chunk_handle32_t*						   streams	= system.get_aux_data().get<chunk_handle32_t>(payload.streams);
			frame_vector_t<entity_id_t>				   parents	= {};
			frame_vector_t<entity_id_t>				   entities = {};

			if (!editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.parent_guids, parents, true))
				return false;

			entities.reserve(payload.count);

			for (u32 i = 0; i < payload.count; ++i)
			{
				if (guids[i] != NULL_ENTITY_GUID)
				{
					if (!editor_command_entity_util_t::can_restore_tree(world, system.get_aux_data(), streams[i]))
						return false;

					continue;
				}

				const entity_id_t source = world.find_by_guid(sources[i]);

				if (source == NULL_ENTITY_ID)
					return false;

				ostream_t stream = {};

				if (!world_cooker_t::entity_to_stream(world, source, stream))
					return false;

				streams[i] = copy_stream_to_aux(system, stream);
			}

			for (u32 i = 0; i < payload.count; ++i)
			{
				const bool		  first_spawn = guids[i] == NULL_ENTITY_GUID;
				istream_t		  stream(system.get_aux_data().get<u8>(streams[i]), streams[i].size);
				const entity_id_t entity = world_cooker_t::entity_from_stream(world, stream, first_spawn);

				if (entity == NULL_ENTITY_ID)
				{
					for (entity_id_t created : entities)
						world.destroy_entity_tree(created);

					return false;
				}

				entities.push_back(entity);
				guids[i] = world.get_entity_guid(entity);

				if (parents[i] != NULL_ENTITY_ID)
					world.attach_to(entity, parents[i], false);

				if (first_spawn)
				{
					ostream_t snapshot = {};

					if (!world_cooker_t::entity_to_stream(world, entity, snapshot))
					{
						for (entity_id_t created : entities)
							world.destroy_entity_tree(created);

						return false;
					}

					system.get_aux_data().free(streams[i]);
					streams[i] = copy_stream_to_aux(system, snapshot);
				}
			}

			world_util_t::sync_resources(world);
			editor_world_controller_t::get().get_editor_world(payload.world)->get_edit_context().apply_entity_selection({.data = entities.data(), .size = entities.size()}, entities.back());

			return true;
		}

		bool destroy_entity_undo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_destroy_entity_payload_t& payload  = system.get_payload_as<editor_command_destroy_entity_payload_t>(command);
			world_t&								 world	  = editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			chunk_handle32_t*						 streams  = system.get_aux_data().get<chunk_handle32_t>(payload.streams);
			frame_vector_t<entity_id_t>				 restored = {};

			restored.reserve(payload.count);

			for (u32 i = 0; i < payload.count; ++i)
			{
				if (!editor_command_entity_util_t::can_restore_tree(world, system.get_aux_data(), streams[i]))
					return false;
			}

			for (u32 i = payload.count; i-- > 0;)
			{
				istream_t		  stream(system.get_aux_data().get<u8>(streams[i]), streams[i].size);
				const entity_id_t entity = world_cooker_t::entity_from_stream(world, stream, false);

				if (entity == NULL_ENTITY_ID)
				{
					for (entity_id_t created : restored)
						world.destroy_entity_tree(created);

					return false;
				}

				restored.push_back(entity);
			}

			world_util_t::sync_resources(world);
			free_streams(system, payload.streams, payload.count);
			editor_command_entity_util_t::restore_selection(payload.world, system.get_aux_data(), payload.previous_selection, payload.previous_anchor_guid);

			return true;
		}

		bool destroy_entity_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_destroy_entity_payload_t& payload = system.get_payload_as<editor_command_destroy_entity_payload_t>(command);
			free_selection(system, payload.previous_selection);
			free_streams(system, payload.streams, payload.count);

			if (payload.streams)
			{
				system.get_aux_data().free(payload.streams);
				payload.streams = {};
			}

			if (payload.entity_guids)
			{
				system.get_aux_data().free(payload.entity_guids);
				payload.entity_guids = {};
			}

			return true;
		}

		bool destroy_entity_redo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_destroy_entity_payload_t& payload  = system.get_payload_as<editor_command_destroy_entity_payload_t>(command);
			world_t&								 world	  = editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			chunk_handle32_t*						 streams  = system.get_aux_data().get<chunk_handle32_t>(payload.streams);
			frame_vector_t<entity_id_t>				 entities = {};

			if (!editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.entity_guids, entities))
				return false;

			for (entity_id_t entity : entities)
			{
				for (entity_id_t parent = world.get_entity_parent(entity); parent != NULL_ENTITY_ID; parent = world.get_entity_parent(parent))
				{
					if (std::find(entities.begin(), entities.end(), parent) != entities.end())
						return false;
				}
			}

			for (u32 i = 0; i < payload.count; ++i)
			{
				ostream_t stream = {};

				if (!world_cooker_t::entity_to_stream(world, entities[i], stream))
					return false;

				streams[i] = copy_stream_to_aux(system, stream);
			}

			editor_world_controller_t::get().get_editor_world(payload.world)->get_edit_context().apply_entity_selection({}, NULL_ENTITY_ID);

			for (entity_id_t entity : entities)
				world.destroy_entity_tree(entity);

			world_util_t::sync_resources(world);
			return true;
		}

		bool apply_entity_parents(editor_command_system_t& system, const editor_command_reparent_entity_payload_t& payload, chunk_handle32_t parents_handle)
		{
			world_t&					world	 = editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			frame_vector_t<entity_id_t> entities = {};
			frame_vector_t<entity_id_t> parents	 = {};

			if (!editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.entity_guids, entities))
				return false;

			if (!editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), parents_handle, parents, true))
				return false;

			frame_vector_t<entity_id_t> ancestors = {};

			ancestors.reserve(payload.count);

			for (u32 i = 0; i < payload.count; ++i)
			{
				ancestors.resize(0);

				for (entity_id_t ancestor = parents[i]; ancestor != NULL_ENTITY_ID;)
				{
					if (ancestor == entities[i])
						return false;

					if (std::find(ancestors.begin(), ancestors.end(), ancestor) != ancestors.end())
						return false;

					ancestors.push_back(ancestor);

					const auto target = std::find(entities.begin(), entities.end(), ancestor);

					ancestor = target == entities.end() ? world.get_entity_parent(ancestor) : parents[static_cast<size_t>(target - entities.begin())];
				}
			}

			for (entity_id_t entity : entities)
				world.detach(entity);

			for (u32 i = 0; i < payload.count; ++i)
			{
				if (parents[i] != NULL_ENTITY_ID)
					world.attach_to(entities[i], parents[i]);
			}

			return true;
		}

		bool reparent_entity_undo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_reparent_entity_payload_t& payload = system.get_payload_as<editor_command_reparent_entity_payload_t>(command);

			return apply_entity_parents(system, payload, payload.previous_parent_guids);
		}

		bool reparent_entity_redo(editor_command_system_t& system, editor_command_t& command)
		{
			const editor_command_reparent_entity_payload_t& payload = system.get_payload_as<editor_command_reparent_entity_payload_t>(command);

			return apply_entity_parents(system, payload, payload.next_parent_guids);
		}

		bool reparent_entity_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_reparent_entity_payload_t& payload = system.get_payload_as<editor_command_reparent_entity_payload_t>(command);

			if (payload.entity_guids)
			{
				system.get_aux_data().free(payload.entity_guids);
				payload.entity_guids = {};
			}

			if (payload.previous_parent_guids)
			{
				system.get_aux_data().free(payload.previous_parent_guids);
				payload.previous_parent_guids = {};
			}

			if (payload.next_parent_guids)
			{
				system.get_aux_data().free(payload.next_parent_guids);
				payload.next_parent_guids = {};
			}

			return true;
		}
	}

	entity_id_t editor_commands_entity_t::create(editor_world_handle_t world, entity_id_t parent, editor_world_folder_handle_t folder, editor_entity_preset_e preset)
	{
		editor_world_t*				 editor_world = editor_world_controller_t::get().get_editor_world(world);
		editor_world_edit_context_t& context	  = editor_world->get_edit_context();

		if (parent != NULL_ENTITY_ID && !context.is_entity_child_insertion_allowed(editor_world->get_world(), parent))
			return NULL_ENTITY_ID;

		editor_command_system_t&		command_system = editor_command_system_t::get();
		const span_t<const entity_id_t> selection	   = context.get_selected_entities();

		editor_command_create_entity_payload_t payload = {};

		payload.world				 = world;
		payload.previous_selection	 = editor_command_entity_util_t::capture_entities(editor_world->get_world(), command_system.get_aux_data(), selection);
		payload.parent_guid			 = editor_world->get_world().get_entity_guid(parent);
		payload.previous_anchor_guid = editor_world->get_world().get_entity_guid(context.get_entity_anchor());
		payload.folder_guid			 = folder.is_null() ? 0 : editor_world_controller_t::get().get_editor_world(world)->get_edit_context().get_folder(folder).guid;
		payload.preset				 = preset;

		const char* entity_name = "Entity";

		switch (preset)
		{
		case editor_entity_preset_e::decal:
			entity_name = "Decal";
			break;
		case editor_entity_preset_e::camera:
			entity_name = "Camera";
			break;
		case editor_entity_preset_e::directional_light:
			entity_name = "Directional Light";
			break;
		case editor_entity_preset_e::point_light:
			entity_name = "Point Light";
			break;
		case editor_entity_preset_e::spot_light:
			entity_name = "Spot Light";
			break;
		case editor_entity_preset_e::area_light:
			entity_name = "Area Light";
			break;
		case editor_entity_preset_e::ground:
			entity_name = "Ground";
			break;
		case editor_entity_preset_e::character:
			entity_name = "Character";
			break;
		case editor_entity_preset_e::empty:
			break;
		}

		const size_t entity_len = std::strlen(entity_name);
		const size_t entity_n	= entity_len < EDITOR_ENTITY_COMMAND_NAME_SIZE - 1 ? entity_len : EDITOR_ENTITY_COMMAND_NAME_SIZE - 1;
		SFG_MEMCPY(payload.name, entity_name, entity_n);
		payload.name[entity_n] = '\0';

		const editor_command_issue_desc_t desc{
			.undo			   = create_entity_undo,
			.redo			   = create_entity_redo,
			.cleanup		   = create_entity_cleanup,
			.debug_name		   = "Create Entity",
			.type			   = editor_command_type_e::entity_create,
			.world			   = world,
			.entity_generation = true,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue create entity command");

			return NULL_ENTITY_ID;
		}

		editor_command_t&						command		   = command_system.get_command(handle);
		editor_command_create_entity_payload_t& stored_payload = command_system.get_payload_as<editor_command_create_entity_payload_t>(command);

		return editor_world->get_world().find_by_guid(stored_payload.guid);
	}

	entity_id_t editor_commands_entity_t::duplicate(editor_world_handle_t world, entity_id_t entity)
	{
		frame_vector_t<entity_id_t> entities	 = {};
		frame_vector_t<entity_id_t> out_entities = {};

		entities.push_back(entity);

		if (!duplicate(world, entities, out_entities))
			return NULL_ENTITY_ID;

		return out_entities[0];
	}

	bool editor_commands_entity_t::duplicate(editor_world_handle_t world, const frame_vector_t<entity_id_t>& entities, frame_vector_t<entity_id_t>& out_entities)
	{
		out_entities.resize(0);

		if (entities.empty())
			return false;

		editor_world_t*				 editor_world	  = editor_world_controller_t::get().get_editor_world(world);
		world_t&					 world_ref		  = editor_world->get_world();
		editor_world_edit_context_t& context		  = editor_world->get_edit_context();
		frame_vector_t<entity_id_t>	 mutable_entities = {};

		mutable_entities.resize(entities.size());
		mutable_entities.resize(context.collect_mutable_entities(world_ref, {.data = entities.data(), .size = entities.size()}, {.data = mutable_entities.data(), .size = mutable_entities.size()}));

		if (mutable_entities.empty())
			return false;

		editor_command_system_t&		command_system = editor_command_system_t::get();
		const span_t<const entity_id_t> selection	   = context.get_selected_entities();

		editor_command_duplicate_entity_payload_t payload = {};

		payload.previous_selection	 = editor_command_entity_util_t::capture_entities(editor_world->get_world(), command_system.get_aux_data(), selection);
		payload.streams				 = create_stream_array(command_system, mutable_entities.size());
		payload.source_guids		 = editor_command_entity_util_t::capture_entities(world_ref, command_system.get_aux_data(), {.data = mutable_entities.data(), .size = mutable_entities.size()});
		payload.parent_guids		 = copy_entity_parents_to_aux(command_system, world_ref, mutable_entities);
		payload.entity_guids		 = create_entity_array(command_system, mutable_entities.size(), NULL_ENTITY_GUID);
		payload.world				 = world;
		payload.previous_anchor_guid = editor_world->get_world().get_entity_guid(context.get_entity_anchor());
		payload.count				 = static_cast<u32>(mutable_entities.size());

		const editor_command_issue_desc_t desc{
			.undo			   = duplicate_entity_undo,
			.redo			   = duplicate_entity_redo,
			.cleanup		   = duplicate_entity_cleanup,
			.debug_name		   = "Duplicate Entity",
			.type			   = editor_command_type_e::entity_duplicate,
			.world			   = world,
			.entity_generation = true,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue duplicate entity command");

			return false;
		}

		editor_command_t&						   command		   = command_system.get_command(handle);
		editor_command_duplicate_entity_payload_t& stored_payload  = command_system.get_payload_as<editor_command_duplicate_entity_payload_t>(command);
		const entity_guid_t*					   stored_entities = command_system.get_aux_data().get<entity_guid_t>(stored_payload.entity_guids);
		out_entities.reserve(stored_payload.count);

		for (u32 i = 0; i < stored_payload.count; ++i)
			out_entities.push_back(world_ref.find_by_guid(stored_entities[i]));

		return true;
	}

	bool editor_commands_entity_t::destroy(editor_world_handle_t world, entity_id_t entity)
	{
		frame_vector_t<entity_id_t> entities = {};

		entities.push_back(entity);

		return destroy(world, entities);
	}

	bool editor_commands_entity_t::destroy(editor_world_handle_t world, const frame_vector_t<entity_id_t>& entities)
	{
		if (entities.empty())
			return false;

		editor_world_t*				 editor_world	  = editor_world_controller_t::get().get_editor_world(world);
		world_t&					 world_ref		  = editor_world->get_world();
		editor_world_edit_context_t& context		  = editor_world->get_edit_context();
		frame_vector_t<entity_id_t>	 mutable_entities = {};

		mutable_entities.resize(entities.size());
		mutable_entities.resize(context.collect_mutable_entities(world_ref, {.data = entities.data(), .size = entities.size()}, {.data = mutable_entities.data(), .size = mutable_entities.size()}));

		if (mutable_entities.empty())
			return false;

		frame_vector_t<entity_id_t> roots = {};

		roots.reserve(mutable_entities.size());

		for (entity_id_t entity : mutable_entities)
		{
			bool nested = false;

			for (entity_id_t parent = world_ref.get_entity_parent(entity); parent != NULL_ENTITY_ID; parent = world_ref.get_entity_parent(parent))
			{
				if (std::find(mutable_entities.begin(), mutable_entities.end(), parent) != mutable_entities.end())
				{
					nested = true;
					break;
				}
			}

			if (!nested && std::find(roots.begin(), roots.end(), entity) == roots.end())
				roots.push_back(entity);
		}

		editor_command_system_t&		command_system = editor_command_system_t::get();
		const span_t<const entity_id_t> selection	   = context.get_selected_entities();

		editor_command_destroy_entity_payload_t payload = {};

		payload.previous_selection	 = editor_command_entity_util_t::capture_entities(editor_world->get_world(), command_system.get_aux_data(), selection);
		payload.streams				 = create_stream_array(command_system, roots.size());
		payload.entity_guids		 = editor_command_entity_util_t::capture_entities(world_ref, command_system.get_aux_data(), {.data = roots.data(), .size = roots.size()});
		payload.world				 = world;
		payload.previous_anchor_guid = editor_world->get_world().get_entity_guid(context.get_entity_anchor());
		payload.count				 = static_cast<u32>(roots.size());

		const editor_command_issue_desc_t desc{
			.undo			   = destroy_entity_undo,
			.redo			   = destroy_entity_redo,
			.cleanup		   = destroy_entity_cleanup,
			.debug_name		   = "Destroy Entity",
			.type			   = editor_command_type_e::entity_destroy,
			.world			   = world,
			.entity_generation = true,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue destroy entity command");

			return false;
		}

		return true;
	}

	bool editor_commands_entity_t::reparent(editor_world_handle_t world, const frame_vector_t<entity_id_t>& entities, entity_id_t parent)
	{
		if (entities.empty())
			return false;

		editor_world_t*				 editor_world = editor_world_controller_t::get().get_editor_world(world);
		world_t&					 world_ref	  = editor_world->get_world();
		editor_world_edit_context_t& context	  = editor_world->get_edit_context();

		if (parent != NULL_ENTITY_ID && !context.is_entity_child_insertion_allowed(world_ref, parent))
			return false;

		frame_vector_t<entity_id_t> mutable_entities = {};

		mutable_entities.resize(entities.size());
		mutable_entities.resize(context.collect_mutable_entities(world_ref, {.data = entities.data(), .size = entities.size()}, {.data = mutable_entities.data(), .size = mutable_entities.size()}));

		if (mutable_entities.empty())
			return false;

		for (entity_id_t entity : mutable_entities)
		{
			if (!world_ref.is_alive(entity))
				return false;

			if (parent != NULL_ENTITY_ID && !world_ref.is_alive(parent))
				return false;

			if (entity == parent)
				return false;

			for (entity_id_t cur = parent; cur != NULL_ENTITY_ID; cur = world_ref.get_entity_parent(cur))
			{
				if (cur == entity)
					return false;
			}
		}

		editor_command_system_t& command_system = editor_command_system_t::get();

		editor_command_reparent_entity_payload_t payload = {};

		payload.entity_guids		  = editor_command_entity_util_t::capture_entities(world_ref, command_system.get_aux_data(), {.data = mutable_entities.data(), .size = mutable_entities.size()});
		payload.previous_parent_guids = copy_entity_parents_to_aux(command_system, world_ref, mutable_entities);
		payload.next_parent_guids	  = create_entity_array(command_system, mutable_entities.size(), world_ref.get_entity_guid(parent));
		payload.world				  = world;
		payload.count				  = static_cast<u32>(mutable_entities.size());

		const editor_command_issue_desc_t desc{
			.undo			   = reparent_entity_undo,
			.redo			   = reparent_entity_redo,
			.cleanup		   = reparent_entity_cleanup,
			.debug_name		   = "Reparent Entity",
			.type			   = editor_command_type_e::entity_reparent,
			.world			   = world,
			.entity_generation = true,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue reparent entity command");

			return false;
		}

		return true;
	}
}
