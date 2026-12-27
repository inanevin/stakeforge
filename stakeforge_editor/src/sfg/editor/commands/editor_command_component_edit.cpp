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

#include "editor/commands/editor_command_component_edit.hpp"
#include "editor_command_entity_util.hpp"
#include "editor_commands_component.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/editor_command_system.hpp"
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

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

		chunk_handle32_t copy_streams_to_aux(editor_command_system_t& system, span_t<const ostream_t> streams)
		{
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(sizeof(chunk_handle32_t) * streams.size, alignof(chunk_handle32_t));
			chunk_handle32_t*	   dst	  = system.get_aux_data().get<chunk_handle32_t>(handle);
			for (size_t i = 0; i < streams.size; ++i)
				dst[i] = copy_stream_to_aux(system, streams.data[i]);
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

		void free_component_edit_payload(editor_command_system_t& system, editor_command_component_edit_payload_t& payload)
		{
			free_streams(system, payload.previous_streams, payload.count);
			free_streams(system, payload.post_streams, payload.count);

			if (payload.previous_streams)
			{
				system.get_aux_data().free(payload.previous_streams);
				payload.previous_streams = {};
			}

			if (payload.post_streams)
			{
				system.get_aux_data().free(payload.post_streams);
				payload.post_streams = {};
			}

			if (payload.entity_guids)
			{
				system.get_aux_data().free(payload.entity_guids);
				payload.entity_guids = {};
			}
		}

		bool streams_equal(span_t<const ostream_t> a, span_t<const ostream_t> b)
		{
			if (a.size != b.size)
				return false;

			for (size_t i = 0; i < a.size; ++i)
			{
				if (a.data[i].get_size() != b.data[i].get_size())
					return false;
				if (a.data[i].get_size() != 0 && SFG_MEMCMP(a.data[i].get_raw(), b.data[i].get_raw(), a.data[i].get_size()) != 0)
					return false;
			}
			return true;
		}

		bool can_edit(const world_t& world, span_t<const entity_id_t> entities, sid_t type)
		{
			const auto& links = world.get_component_table<component_prefab_reference_t>();

			for (entity_id_t entity : entities)
			{
				const auto* link = links.find_as_const<component_prefab_reference_t>(entity);

				if (link != nullptr && (!link->is_root || type != type_id_t<component_transform_t>::value))
					return false;
			}

			return true;
		}

		bool apply_component_streams(editor_command_system_t& system, editor_command_component_edit_payload_t& payload, chunk_handle32_t streams_handle)
		{
			world_t&					world	 = editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			frame_vector_t<entity_id_t> entities = {};

			if (!editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.entity_guids, entities))
				return false;

			ecs_component_table_t* table = world.find_component_table(payload.component_type);

			if (table == nullptr)
				return false;

			const chunk_handle32_t*			streams = system.get_aux_data().get<chunk_handle32_t>(streams_handle);
			const span_t<const entity_id_t> targets{.data = entities.data(), .size = entities.size()};

			if (!can_edit(world, targets, payload.component_type))
				return false;

			if (!editor_commands_component_t::apply_streams(world, *table, targets, system.get_aux_data(), {.data = streams, .size = payload.count}, editor_component_stream_mode_e::edit))
				return false;

			if (payload.component_type == type_id_t<component_transform_t>::value)
			{
				for (entity_id_t entity : entities)
				{
					component_system_transform_t& system_transform = world.get_component_table<component_system_transform_t>().get_as<component_system_transform_t>(entity);

					system_transform.flags |= system_transform_flag_dirty;
				}
			}

			for (entity_id_t entity : entities)
				world.mark_entity_teleported(entity);

			editor_world_controller_t::get().mark_world_dirty(payload.world);

			return true;
		}

		bool component_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_component_edit_payload_t& payload = system.get_payload_as<editor_command_component_edit_payload_t>(command);

			return apply_component_streams(system, payload, payload.previous_streams);
		}

		bool component_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_component_edit_payload_t& payload = system.get_payload_as<editor_command_component_edit_payload_t>(command);

			return apply_component_streams(system, payload, payload.post_streams);
		}

		bool component_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_component_edit_payload_t& payload = system.get_payload_as<editor_command_component_edit_payload_t>(command);
			free_component_edit_payload(system, payload);
			return true;
		}
	}

	bool editor_command_component_edit_t::edit(editor_world_handle_t world, span_t<const entity_id_t> entities, sid_t component_type, span_t<const ostream_t> previous_streams, span_t<const ostream_t> post_streams)
	{
		if (entities.size == 0 || previous_streams.size != entities.size || post_streams.size != entities.size)
			return false;

		if (streams_equal(previous_streams, post_streams))
			return true;

		editor_world_t&					   editor_world = *editor_world_controller_t::get().get_editor_world(world);
		const editor_world_edit_context_t& context		= editor_world.get_edit_context();

		if (!can_edit(editor_world.get_world(), entities, component_type))
			return false;

		world_util_t::sync_resources(editor_world.get_world(), component_type);

		if (component_type == type_id_t<component_transform_t>::value && context.has_property_listener())
		{
			frame_vector_t<component_transform_t> previous = {};
			previous.resize(entities.size);

			for (size_t i = 0; i < entities.size; ++i)
			{
				istream_t stream(previous_streams.data[i].get_raw(), previous_streams.data[i].get_size());

				if (!reflection_registry_t::get().type_from_stream(component_type, &previous[i], nullptr, stream))
					return false;
			}

			if (context.notify_property_edit({.kind = editor_property_kind_e::transform, .entities = entities, .previous = {.data = previous.data(), .size = previous.size()}}))
				return true;
		}

		const editor_property_field_t& field = context.get_submitted_field();

		if (field.component_type == component_type && context.notify_property_edit({.entities = entities, .field = field}))
			return true;

		editor_command_system_t& command_system = editor_command_system_t::get();

		editor_command_component_edit_payload_t payload = {};

		payload.previous_streams = copy_streams_to_aux(command_system, previous_streams);
		payload.post_streams	 = copy_streams_to_aux(command_system, post_streams);
		payload.entity_guids	 = editor_command_entity_util_t::capture_entities(editor_world.get_world(), command_system.get_aux_data(), entities);
		payload.world			 = world;
		payload.component_type	 = component_type;
		payload.count			 = static_cast<u32>(entities.size);

		const editor_command_issue_desc_t desc{
			.undo		= component_edit_undo,
			.redo		= component_edit_redo,
			.cleanup	= component_edit_cleanup,
			.debug_name = "Component Edit",
			.type		= editor_command_type_e::component_edit,
			.world		= world,
			.run_redo	= false,
			.notify		= false,
		};

		const editor_command_handle_t handle = command_system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue component edit command");
			free_component_edit_payload(command_system, payload);

			return false;
		}

		editor_world_controller_t::get().mark_world_dirty(payload.world);

		return true;
	}
}
