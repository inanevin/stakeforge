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

#include "core/runtime/resources/world_cook.hpp"
#include "core/runtime/resources/world_cook_entity_header.hpp"

#include "core/data/frame_hash_map.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/ecs_component_type.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/world.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/prefab.hpp"
#include "core/vendor/nhlohmann/json.hpp"

namespace sfg
{
	namespace
	{
		struct read_entity_t
		{
			world_cook_entity_header_t header	= {};
			entity_guid_t			   new_guid = NULL_ENTITY_GUID;
			entity_id_t				   entity	= NULL_ENTITY_ID;
		};

		struct prefab_batch_t
		{
			frame_hash_map_t<resource_handle_t, nlohmann::json> sources = {};

			~prefab_batch_t()
			{
				for (const auto& [handle, source] : sources)
					resource_manager_t::get().unload_resource(handle);
			}

			entity_id_t read_entity(world_t& world, const nlohmann::json& in_json);
			entity_id_t spawn(world_t& world, resource_handle_t prefab_handle, const vector_t<entity_guid_t>& reserved_guids);
		};

		struct json_entity_load_t
		{
			world_t&					world;
			frame_vector_t<entity_id_t> entities = {};
			bool						complete = false;

			~json_entity_load_t()
			{
				if (complete)
					return;

				for (entity_id_t entity : entities)
				{
					if (world.is_alive(entity))
						world.destroy_entity_tree(entity);
				}
			}
		};

		void fix_entity_guid_references(void* component, reflected_field_span_t fields, const frame_vector_t<read_entity_t>& read_entities)
		{
			reflection_registry_t& registry = reflection_registry_t::get();

			for (u32 i = fields.start; i < fields.end; i++)
			{
				const reflected_field_t* field = registry.get_field(i);

				if (field == nullptr)
					continue;

				u8* field_ptr = reinterpret_cast<u8*>(component) + field->offset;

				if (field->value_type == reflected_value_type_e::object)
				{
					const reflected_type_t* type = registry.find_type(field->sub_type_id);
					fix_entity_guid_references(field_ptr, type->fields, read_entities);
					continue;
				}

				if (field->value_type == reflected_value_type_e::container)
				{
					const reflected_value_type_e element_type = field->container_ops.element_value_type;
					const u32					 element_size = static_cast<u32>(field->container_ops.get_element_size_fn(field_ptr));

					if (element_type == reflected_value_type_e::u64 && field->container_ops.element_sub_type_id == REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID)
					{
						for (u32 elem_index = 0; elem_index < element_size; ++elem_index)
						{
							u64& entity_ref_guid = *reinterpret_cast<u64*>(field->container_ops.get_element_ptr_fn(field_ptr, elem_index));
							auto it				 = std::find_if(read_entities.begin(), read_entities.end(), [entity_ref_guid](const read_entity_t& e) -> bool { return e.header.guid == entity_ref_guid; });

							if (it != read_entities.end())
								entity_ref_guid = it->new_guid;
						}
					}
					else if (element_type == reflected_value_type_e::object)
					{
						const reflected_type_t* nested_type = registry.find_type(field->container_ops.element_sub_type_id);

						for (u32 elem_index = 0; elem_index < element_size; ++elem_index)
							fix_entity_guid_references(field->container_ops.get_element_ptr_fn(field_ptr, elem_index), nested_type->fields, read_entities);
					}

					continue;
				}

				if (field->value_type != reflected_value_type_e::u64 || field->sub_type_id != REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID)
					continue;

				u64& entity_ref_guid = *reinterpret_cast<u64*>(field_ptr);
				auto it				 = std::find_if(read_entities.begin(), read_entities.end(), [entity_ref_guid](const read_entity_t& e) -> bool { return e.header.guid == entity_ref_guid; });

				if (it != read_entities.end())
					entity_ref_guid = it->new_guid;
			}
		}

		entity_id_t find_parent_entity(const world_t& world, const frame_vector_t<read_entity_t>& read_entities, entity_guid_t parent_guid)
		{
			if (parent_guid == NULL_ENTITY_GUID)
				return NULL_ENTITY_ID;

			const auto parent_it = std::find_if(read_entities.begin(), read_entities.end(), [&](const read_entity_t& other) { return other.header.guid == parent_guid; });
			return parent_it != read_entities.end() ? parent_it->entity : world.find_by_guid(parent_guid);
		}
	}

	void world_cooker_t::world_to_stream(const world_t& world, ostream_t& out_stream)
	{
	}

	bool world_cooker_t::world_to_json(const world_t& world, nlohmann::json& out_json)
	{
		try
		{
			out_json				  = nlohmann::json::object();
			out_json["root_entities"] = nlohmann::json::array();

			const ecs_component_table_t& hierarchy_table	= *world.find_component_table(type_id_t<component_hierarchy_t>::value);
			const ecs_component_table_t& alive_table		= *world.find_component_table(type_id_t<component_alive_t>::value);
			const ecs_component_table_t& no_serialize_table = *world.find_component_table(type_id_t<component_no_serialize_t>::value);

			const ecs_component_table_ref_t table_refs[] = {
				alive_table.ref(),
				hierarchy_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_hierarchy_t& hierarchy = row.get<component_hierarchy_t>(1);

				if (hierarchy.parent != NULL_ENTITY_ID || no_serialize_table.has(row.id))
					continue;

				nlohmann::json root_entity_json = nlohmann::json::object();

				if (!entity_into_world_json(world, row.id, root_entity_json))
					return false;

				if (!root_entity_json.value<nlohmann::json>("local_entities", nlohmann::json::array()).empty())
					out_json["root_entities"].push_back(root_entity_json);
			}

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize world/entity JSON: {0}", error.what());
			return false;
		}
	}

	bool world_cooker_t::world_from_json(world_t& world, const nlohmann::json& in_json)
	{
		json_entity_load_t load{.world = world};

		try
		{
			if (!in_json.is_object())
			{
				SFG_ERR("invalid world JSON structure");
				return false;
			}

			const nlohmann::json& root_entities_json = in_json.at("root_entities");

			if (!root_entities_json.is_array())
			{
				SFG_ERR("invalid world JSON structure");
				return false;
			}

			prefab_batch_t batch = {};
			load.entities.reserve(root_entities_json.size());

			for (const nlohmann::json& root_entity_json : root_entities_json)
			{
				const entity_id_t entity = batch.read_entity(world, root_entity_json);

				if (entity == NULL_ENTITY_ID)
					return false;

				load.entities.push_back(entity);
			}

			world_util_t::sync_resources(world);
			load.complete = true;

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize world JSON: {0}", error.what());
			return false;
		}
	}

	entity_id_t world_cooker_t::entity_from_stream(world_t& world, istream_t& in_stream, bool generate_new_guids)
	{
		const ecs_component_table_t& guid_table = *world.find_component_table(type_id_t<component_guid_t>::value);

		u32 entity_count = 0;
		in_stream >> entity_count;
		frame_vector_t<read_entity_t> read_entities = {};
		read_entities.reserve(entity_count);

		for (u32 i = 0; i < entity_count; ++i)
		{
			world_cook_entity_header_t header = {};
			in_stream >> header;

			entity_id_t entity = NULL_ENTITY_ID;
			entity			   = world.create_entity(header.name.c_str(), generate_new_guids ? NULL_ENTITY_GUID : header.guid);

			const component_guid_t& guid = guid_table.get_as_const<component_guid_t>(entity);
			read_entities.push_back({.header = header, .new_guid = guid.guid, .entity = entity});
		}

		for (const read_entity_t& read_entity : read_entities)
		{
			const entity_id_t parent = find_parent_entity(world, read_entities, read_entity.header.parent_guid);

			if (parent != NULL_ENTITY_ID)
				world.attach_to(read_entity.entity, parent, false);

			world.set_entity_pos_local(read_entity.entity, read_entity.header.local_pos);
			world.set_entity_rot_local(read_entity.entity, read_entity.header.local_rot);
			world.set_entity_scale_local(read_entity.entity, read_entity.header.local_scale);
		}

		u32 component_count = 0;
		in_stream >> component_count;

		for (u32 i = 0; i < component_count; ++i)
		{
			sid_t		  component_type_id	 = 0;
			u32			  component_size	 = 0;
			entity_guid_t target_entity_guid = NULL_ENTITY_GUID;
			in_stream >> component_type_id >> component_size >> target_entity_guid;

			const reflected_type_t* reflected_type	= reflection_registry_t::get().find_type(component_type_id);
			ecs_component_table_t*	component_table = world.find_component_table(component_type_id);
			const auto				target_it		= std::find_if(read_entities.begin(), read_entities.end(), [&](const read_entity_t& other) { return other.header.guid == target_entity_guid; });

			if (reflected_type == nullptr || component_table == nullptr || target_it == read_entities.end())
			{
				in_stream.skip_by(component_size);
				continue;
			}

			const reflected_field_span_t fields = reflected_type->fields;

			void* component = component_table->add(target_it->entity);

			if (component != nullptr)
			{
				reflection_registry_t::get().initialize_type(component_type_id, component);
				istream_t component_stream = {};
				component_stream.open(in_stream.get_data_current(), component_size);
				const bool deserialized = reflection_registry_t::get().type_from_stream(component_type_id, component, nullptr, component_stream);
				SFG_ASSERT(deserialized);

				if (generate_new_guids)
					fix_entity_guid_references(component, fields, read_entities);
			}

			in_stream.skip_by(component_size);
		}

		return read_entities.empty() ? NULL_ENTITY_ID : read_entities[0].entity;
	}

	void world_cooker_t::entity_to_stream(const world_t& world, entity_id_t entity, ostream_t& out_stream)
	{
		SFG_ASSERT(world.is_alive(entity));

		struct written_entity_t
		{
			entity_id_t	  entity = NULL_ENTITY_ID;
			entity_guid_t guid	 = NULL_ENTITY_GUID;
		};

		frame_vector_t<written_entity_t> written_entities = {};

		const ecs_component_table_t& hierarchy_table	= *world.find_component_table(type_id_t<component_hierarchy_t>::value);
		const ecs_component_table_t& no_serialize_table = *world.find_component_table(type_id_t<component_no_serialize_t>::value);
		const ecs_component_table_t& prefab_table		= *world.find_component_table(type_id_t<component_prefab_reference_t>::value);

		const size_t count_offset = out_stream.get_size();
		u32			 total_count  = 0;
		out_stream << total_count;

		const auto write_entity = [&](const auto& self, entity_id_t current) -> void {
			if (no_serialize_table.has(current))
				return;

			total_count++;

			const component_prefab_reference_t* ref	   = prefab_table.find_as_const<component_prefab_reference_t>(current);
			const resource_handle_t				prefab = ref == nullptr ? NULL_RESOURCE_HANDLE : ref->prefab;

			const entity_guid_t				 guid	= world.get_entity_guid(current);
			const entity_id_t				 parent = world.get_entity_parent(current);
			const world_cook_entity_header_t header{
				.guid		 = guid,
				.parent_guid = world.get_entity_guid(parent),
				.name		 = world.get_entity_name(current),
				.local_pos	 = world.get_entity_pos_local(current),
				.local_rot	 = world.get_entity_rot_local(current),
				.local_scale = world.get_entity_scale_local(current),
			};
			out_stream << header;
			written_entities.push_back({.entity = current, .guid = guid});

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
			{
				const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
				self(self, child);
				child = child_hierarchy.next_sibling;
			}
		};

		write_entity(write_entity, entity);
		SFG_MEMCPY(out_stream.get_raw() + count_offset, &total_count, sizeof(total_count));

		const vector_t<ecs_component_table_t>& component_tables		  = world.get_component_tables();
		const size_t						   component_count_offset = out_stream.get_size();
		u32									   component_count		  = 0;
		out_stream << component_count;

		for (const written_entity_t& written_entity : written_entities)
		{
			for (const ecs_component_table_t& component_table : component_tables)
			{
				const sid_t				component_type_id = component_table.get_type_desc().type_id;
				const reflected_type_t* reflected_type	  = reflection_registry_t::get().find_type(component_type_id);
				SFG_ASSERT(reflected_type != nullptr);

				if (reflected_type->flags.is_set(reflected_type_flag_no_serialization))
					continue;

				if (!component_table.has(written_entity.entity))
					continue;

				ostream_t	component_stream = {};
				const void* component		 = component_table.get(written_entity.entity);

				if (component != nullptr)
				{
					const bool serialized = reflection_registry_t::get().type_to_stream(component_type_id, const_cast<void*>(component), nullptr, component_stream);
					SFG_ASSERT(serialized);
				}

				const u32 component_size = static_cast<u32>(component_stream.get_size());
				component_count++;
				out_stream << component_type_id << component_size << written_entity.guid;

				if (component_size != 0)
					out_stream.write_raw(component_stream.get_raw(), component_size);
			}
		}

		SFG_MEMCPY(out_stream.get_raw() + component_count_offset, &component_count, sizeof(component_count));
	}

	entity_id_t world_cooker_t::entity_from_json(world_t& world, const nlohmann::json& in_json)
	{
		prefab_batch_t	  batch = {};
		const entity_id_t root	= batch.read_entity(world, in_json);

		if (root != NULL_ENTITY_ID)
			world_util_t::sync_resources(world);

		return root;
	}

	entity_id_t prefab_batch_t::read_entity(world_t& world, const nlohmann::json& in_json)
	{
		json_entity_load_t load{.world = world};

		try
		{
			const nlohmann::json& entities_json = in_json.at("local_entities");

			if (!entities_json.is_array() || entities_json.empty())
			{
				SFG_ERR("entity JSON must contain a nonempty local_entities array");
				return NULL_ENTITY_ID;
			}

			const ecs_component_table_t& guid_table = *world.find_component_table(type_id_t<component_guid_t>::value);

			frame_vector_t<read_entity_t> read_entities = {};

			read_entities.reserve(entities_json.size());
			load.entities.reserve(entities_json.size());

			for (const nlohmann::json& entity_json : entities_json)
			{
				if (!entity_json.is_object())
				{
					SFG_ERR("invalid entity header JSON");
					return NULL_ENTITY_ID;
				}

				const world_cook_entity_header_t header = entity_json.get<world_cook_entity_header_t>();

				entity_id_t entity = NULL_ENTITY_ID;

				if (header.prefab != NULL_RESOURCE_HANDLE)
				{
					const entity_id_t prefab = spawn(world, header.prefab, header.prefab_entity_guids);

					if (prefab == NULL_ENTITY_ID)
						return NULL_ENTITY_ID;

					entity = prefab;
				}
				else
					entity = world.create_entity(header.name.c_str(), header.guid);

				const component_guid_t& guid = guid_table.get_as_const<component_guid_t>(entity);
				load.entities.push_back(entity);
				read_entities.push_back({.header = header, .new_guid = guid.guid, .entity = entity});
			}

			for (const read_entity_t& read_entity : read_entities)
			{
				const entity_id_t parent = find_parent_entity(world, read_entities, read_entity.header.parent_guid);

				if (parent != NULL_ENTITY_ID)
					world.attach_to(read_entity.entity, parent, false);

				world.set_entity_pos_local(read_entity.entity, read_entity.header.local_pos);
				world.set_entity_rot_local(read_entity.entity, read_entity.header.local_rot);
				world.set_entity_scale_local(read_entity.entity, read_entity.header.local_scale);
			}

			const nlohmann::json& components_json = in_json.at("components");

			if (!components_json.is_array())
			{
				SFG_ERR("entity components JSON must be an array");
				return NULL_ENTITY_ID;
			}

			for (const nlohmann::json& component_json : components_json)
			{
				if (!component_json.is_object())
				{
					SFG_ERR("invalid component JSON");
					return NULL_ENTITY_ID;
				}

				const sid_t			  component_type_id	 = component_json.value<sid_t>("type", 0);
				const entity_guid_t	  target_entity_guid = component_json.value<entity_guid_t>("entity", NULL_ENTITY_GUID);
				const nlohmann::json& component_data	 = component_json.at("data");

				if (!component_data.is_object())
				{
					SFG_ERR("invalid component data JSON for type {0}", component_type_id);
					return NULL_ENTITY_ID;
				}

				const reflected_type_t* reflected_type	= reflection_registry_t::get().find_type(component_type_id);
				ecs_component_table_t*	component_table = world.find_component_table(component_type_id);
				const auto				target_it		= std::find_if(read_entities.begin(), read_entities.end(), [&](const read_entity_t& other) { return other.header.guid == target_entity_guid; });

				if (reflected_type == nullptr || component_table == nullptr || target_it == read_entities.end())
					continue;

				void* component = component_table->add(target_it->entity);

				if (component != nullptr)
				{
					reflection_registry_t::get().initialize_type(component_type_id, component);
					const bool deserialized = reflection_registry_t::get().type_from_json(component_type_id, component, nullptr, component_data);

					if (!deserialized)
						return NULL_ENTITY_ID;
				}
			}

			for (const read_entity_t& read_entity : read_entities)
			{
				if (read_entity.header.prefab != NULL_RESOURCE_HANDLE && !world.is_entity_enabled(read_entity.entity))
					world.set_entity_enabled(read_entity.entity, false, true);
			}

			load.complete = true;

			return read_entities[0].entity;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize prefab/entity JSON: {0}", error.what());
			return NULL_ENTITY_ID;
		}
	}

	entity_id_t world_cooker_t::spawn_prefab(world_t& world, resource_handle_t prefab_handle, const vector_t<entity_guid_t>& reserved_guids)
	{
		prefab_batch_t	  batch = {};
		const entity_id_t root	= batch.spawn(world, prefab_handle, reserved_guids);

		if (root != NULL_ENTITY_ID)
			world_util_t::sync_resources(world);

		return root;
	}

	entity_id_t prefab_batch_t::spawn(world_t& world, resource_handle_t prefab_handle, const vector_t<entity_guid_t>& reserved_guids)
	{
		json_entity_load_t load{.world = world};

		try
		{
			auto it = sources.find(prefab_handle);

			if (it == sources.end())
			{
				resource_manager_t& resources = resource_manager_t::get();

				if (resources.load_resource(prefab_handle, resource_type_e::prefab) != resource_state_e::ready)
					return NULL_ENTITY_ID;

				const prefab_internals_t* prefab = resources.find_internals<prefab_internals_t>(prefab_handle);
				const char*				  source = resources.get_memory().get_text(prefab->source);
				it								 = sources.emplace(prefab_handle, nlohmann::json::parse(source, nullptr, false)).first;

				if (it->second.is_discarded() || !it->second.is_object())
				{
					SFG_ERR("invalid prefab JSON for resource {0}", prefab_handle);
					return NULL_ENTITY_ID;
				}
			}

			const nlohmann::json& prefab_json	= it->second;
			const nlohmann::json& entities_json = prefab_json.at("local_entities");

			if (!entities_json.is_array() || entities_json.empty())
			{
				SFG_ERR("entity JSON must contain a nonempty local_entities array");
				return NULL_ENTITY_ID;
			}

			const ecs_component_table_t& guid_table = *world.find_component_table(type_id_t<component_guid_t>::value);

			frame_vector_t<read_entity_t> read_entities = {};

			read_entities.reserve(entities_json.size());
			load.entities.reserve(entities_json.size());

			for (const nlohmann::json& entity_json : entities_json)
			{
				if (!entity_json.is_object())
				{
					SFG_ERR("invalid entity header JSON");
					return NULL_ENTITY_ID;
				}

				const u32						 id		= static_cast<u32>(read_entities.size());
				const world_cook_entity_header_t header = entity_json.get<world_cook_entity_header_t>();

				entity_id_t				entity = world.create_entity(header.name.c_str(), id < reserved_guids.size() ? reserved_guids[id] : NULL_ENTITY_GUID);
				const component_guid_t& guid   = guid_table.get_as_const<component_guid_t>(entity);
				load.entities.push_back(entity);
				read_entities.push_back({.header = header, .new_guid = guid.guid, .entity = entity});
			}

			for (const read_entity_t& read_entity : read_entities)
			{
				const entity_id_t parent = find_parent_entity(world, read_entities, read_entity.header.parent_guid);

				if (parent != NULL_ENTITY_ID)
					world.attach_to(read_entity.entity, parent, false);

				world.set_entity_pos_local(read_entity.entity, read_entity.header.local_pos);
				world.set_entity_rot_local(read_entity.entity, read_entity.header.local_rot);
				world.set_entity_scale_local(read_entity.entity, read_entity.header.local_scale);
			}

			const nlohmann::json& components_json = prefab_json.at("components");

			if (!components_json.is_array())
			{
				SFG_ERR("entity components JSON must be an array");
				return NULL_ENTITY_ID;
			}

			for (const nlohmann::json& component_json : components_json)
			{
				if (!component_json.is_object())
				{
					SFG_ERR("invalid component JSON");
					return NULL_ENTITY_ID;
				}

				const sid_t			  component_type_id	 = component_json.value<sid_t>("type", 0);
				const entity_guid_t	  target_entity_guid = component_json.value<entity_guid_t>("entity", NULL_ENTITY_GUID);
				const nlohmann::json& component_data	 = component_json.at("data");

				if (!component_data.is_object())
				{
					SFG_ERR("invalid component data JSON for type {0}", component_type_id);
					return NULL_ENTITY_ID;
				}

				const reflected_type_t* reflected_type	= reflection_registry_t::get().find_type(component_type_id);
				ecs_component_table_t*	component_table = world.find_component_table(component_type_id);
				const auto				target_it		= std::find_if(read_entities.begin(), read_entities.end(), [&](const read_entity_t& other) { return other.header.guid == target_entity_guid; });

				if (reflected_type == nullptr || component_table == nullptr || target_it == read_entities.end())
					continue;

				const reflected_field_span_t fields = reflected_type->fields;

				void* component = component_table->add(target_it->entity);

				if (component != nullptr)
				{
					reflection_registry_t::get().initialize_type(component_type_id, component);
					const bool deserialized = reflection_registry_t::get().type_from_json(component_type_id, component, nullptr, component_data);

					if (!deserialized)
						return NULL_ENTITY_ID;

					fix_entity_guid_references(component, fields, read_entities);
				}
			}

			if (read_entities.empty())
				return NULL_ENTITY_ID;

			world_cooker_t::make_prefab_chain(world, read_entities[0].entity, prefab_handle);
			load.complete = true;

			return read_entities[0].entity;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize prefab/entity JSON: {0}", error.what());
			return NULL_ENTITY_ID;
		}
	}

	void world_cooker_t::make_prefab_chain(world_t& world, entity_id_t entity, resource_handle_t prefab_handle)
	{
		SFG_ASSERT(world.is_alive(entity));
		ecs_component_table_t&		 prefab_table	 = *world.find_component_table(type_id_t<component_prefab_reference_t>::value);
		const ecs_component_table_t& hierarchy_table = *world.find_component_table(type_id_t<component_hierarchy_t>::value);

		const auto scan = [&](const auto& self, entity_id_t current) -> void {
			component_prefab_reference_t& ref = prefab_table.add_or_get_as<component_prefab_reference_t>(current);
			ref.is_root						  = current == entity;
			ref.prefab						  = prefab_handle;

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
			{
				const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
				const entity_id_t			 next_child		 = child_hierarchy.next_sibling;
				self(self, child);
				child = next_child;
			}
		};
		scan(scan, entity);
	}

	void world_cooker_t::break_prefab_chain(world_t& world, entity_id_t entity)
	{
		SFG_ASSERT(world.is_alive(entity));
		ecs_component_table_t&		 prefab_table	 = *world.find_component_table(type_id_t<component_prefab_reference_t>::value);
		const ecs_component_table_t& hierarchy_table = *world.find_component_table(type_id_t<component_hierarchy_t>::value);

		const auto scan = [&](const auto& self, entity_id_t current) -> void {
			if (prefab_table.has(current))
				prefab_table.remove(current);

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
			{
				const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
				const entity_id_t			 next_child		 = child_hierarchy.next_sibling;
				self(self, child);
				child = next_child;
			}
		};
		scan(scan, entity);
	}

	void write_entity_guids(const world_t& world, entity_id_t entity, vector_t<entity_guid_t>& out_guids)
	{
		const ecs_component_table_t& hierarchy_table	= *world.find_component_table(type_id_t<component_hierarchy_t>::value);
		const ecs_component_table_t& no_serialize_table = *world.find_component_table(type_id_t<component_no_serialize_t>::value);
		const ecs_component_table_t& guid_table			= *world.find_component_table(type_id_t<component_guid_t>::value);

		const auto write = [&](const auto& self, entity_id_t current) -> void {
			const component_guid_t* g = guid_table.find_as_const<component_guid_t>(current);
			out_guids.push_back(g->guid);

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
			{
				const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
				self(self, child);
				child = child_hierarchy.next_sibling;
			}
		};

		write(write, entity);
	}

	bool world_cooker_t::entity_into_world_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json)
	{
		try
		{
			SFG_ASSERT(world.is_alive(entity));
			out_json				   = nlohmann::json::object();
			out_json["local_entities"] = nlohmann::json::array();
			out_json["components"]	   = nlohmann::json::array();

			struct written_entity_t
			{
				entity_id_t	  entity = NULL_ENTITY_ID;
				entity_guid_t guid	 = NULL_ENTITY_GUID;
			};

			frame_vector_t<written_entity_t> written_entities = {};

			const ecs_component_table_t& hierarchy_table	= *world.find_component_table(type_id_t<component_hierarchy_t>::value);
			const ecs_component_table_t& no_serialize_table = *world.find_component_table(type_id_t<component_no_serialize_t>::value);
			const ecs_component_table_t& prefab_table		= *world.find_component_table(type_id_t<component_prefab_reference_t>::value);

			const auto write_entity = [&](const auto& self, entity_id_t current) -> void {
				if (no_serialize_table.has(current))
					return;

				const component_prefab_reference_t* ref	   = prefab_table.find_as_const<component_prefab_reference_t>(current);
				const resource_handle_t				prefab = ref == nullptr ? NULL_RESOURCE_HANDLE : ref->prefab;

				const entity_guid_t		   guid	  = world.get_entity_guid(current);
				const entity_id_t		   parent = world.get_entity_parent(current);
				world_cook_entity_header_t header{
					.guid		 = guid,
					.parent_guid = world.get_entity_guid(parent),
					.name		 = world.get_entity_name(current),
					.local_pos	 = world.get_entity_pos_local(current),
					.local_rot	 = world.get_entity_rot_local(current),
					.local_scale = world.get_entity_scale_local(current),
					.prefab		 = prefab,
				};

				if (header.prefab != NULL_ENTITY_GUID)
					write_entity_guids(world, current, header.prefab_entity_guids);

				out_json["local_entities"].push_back(header);
				written_entities.push_back({.entity = current, .guid = guid});

				if (header.prefab != NULL_RESOURCE_HANDLE)
					return;

				const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

				for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
				{
					const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
					self(self, child);
					child = child_hierarchy.next_sibling;
				}
			};

			write_entity(write_entity, entity);

			const vector_t<ecs_component_table_t>& component_tables = world.get_component_tables();

			for (const written_entity_t& written_entity : written_entities)
			{
				for (const ecs_component_table_t& component_table : component_tables)
				{
					const sid_t				component_type_id = component_table.get_type_desc().type_id;
					const reflected_type_t* reflected_type	  = reflection_registry_t::get().find_type(component_type_id);
					SFG_ASSERT(reflected_type != nullptr);

					if (reflected_type->flags.is_set(reflected_type_flag_no_serialization))
						continue;

					if (!component_table.has(written_entity.entity))
						continue;

					nlohmann::json component_data = nlohmann::json::object();
					const void*	   component	  = component_table.get(written_entity.entity);

					if (component != nullptr)
					{
						const bool serialized = reflection_registry_t::get().type_to_json(component_type_id, const_cast<void*>(component), nullptr, component_data);

						if (!serialized)
							return false;
					}

					out_json["components"].push_back({
						{"type", component_type_id},
						{"entity", written_entity.guid},
						{"data", component_data},
					});
				}
			}

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize world/entity JSON: {0}", error.what());
			return false;
		}
	}

	bool world_cooker_t::entity_to_prefab_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json)
	{
		try
		{
			SFG_ASSERT(world.is_alive(entity));
			out_json				   = nlohmann::json::object();
			out_json["local_entities"] = nlohmann::json::array();
			out_json["components"]	   = nlohmann::json::array();

			struct written_entity_t
			{
				entity_id_t	  entity = NULL_ENTITY_ID;
				entity_guid_t guid	 = NULL_ENTITY_GUID;
			};

			frame_vector_t<written_entity_t> written_entities = {};

			const ecs_component_table_t& hierarchy_table	= *world.find_component_table(type_id_t<component_hierarchy_t>::value);
			const ecs_component_table_t& no_serialize_table = *world.find_component_table(type_id_t<component_no_serialize_t>::value);
			const ecs_component_table_t& prefab_table		= *world.find_component_table(type_id_t<component_prefab_reference_t>::value);

			const auto write_entity = [&](const auto& self, entity_id_t current) -> void {
				if (no_serialize_table.has(current))
					return;

				const component_prefab_reference_t* ref	   = prefab_table.find_as_const<component_prefab_reference_t>(current);
				const resource_handle_t				prefab = ref == nullptr ? NULL_RESOURCE_HANDLE : ref->prefab;

				const entity_guid_t		   guid	  = world.get_entity_guid(current);
				const entity_id_t		   parent = world.get_entity_parent(current);
				world_cook_entity_header_t header{
					.guid		 = guid,
					.parent_guid = world.get_entity_guid(parent),
					.name		 = world.get_entity_name(current),
					.local_pos	 = world.get_entity_pos_local(current),
					.local_rot	 = world.get_entity_rot_local(current),
					.local_scale = world.get_entity_scale_local(current),
					.prefab		 = prefab,
				};

				out_json["local_entities"].push_back(header);
				written_entities.push_back({.entity = current, .guid = guid});

				const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

				for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
				{
					const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
					self(self, child);
					child = child_hierarchy.next_sibling;
				}
			};

			write_entity(write_entity, entity);

			const vector_t<ecs_component_table_t>& component_tables = world.get_component_tables();

			for (const written_entity_t& written_entity : written_entities)
			{
				for (const ecs_component_table_t& component_table : component_tables)
				{
					const sid_t				component_type_id = component_table.get_type_desc().type_id;
					const reflected_type_t* reflected_type	  = reflection_registry_t::get().find_type(component_type_id);
					SFG_ASSERT(reflected_type != nullptr);

					if (reflected_type->flags.is_set(reflected_type_flag_no_serialization))
						continue;

					if (!component_table.has(written_entity.entity))
						continue;

					nlohmann::json component_data = nlohmann::json::object();
					const void*	   component	  = component_table.get(written_entity.entity);

					if (component != nullptr)
					{
						const bool serialized = reflection_registry_t::get().type_to_json(component_type_id, const_cast<void*>(component), nullptr, component_data);

						if (!serialized)
							return false;
					}

					out_json["components"].push_back({
						{"type", component_type_id},
						{"entity", written_entity.guid},
						{"data", component_data},
					});
				}
			}

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize world/entity JSON: {0}", error.what());
			return false;
		}
	}
}
