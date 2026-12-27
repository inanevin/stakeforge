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
#include "core/data/frame_vector.hpp"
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

#include <algorithm>

namespace sfg
{
	namespace
	{
		constexpr u32 WORLD_MAGIC = make_resource_wire_magic('W', 'R', 'L', 'D');

		struct component_view_t
		{
			sid_t				  type	= 0;
			u32					  owner = 0;
			const nlohmann::json* json	= nullptr;
			u8*					  bytes = nullptr;
			u32					  size	= 0;
		};

		struct hierarchy_t
		{
			frame_vector_t<world_cook_entity_header_t> headers	  = {};
			frame_hash_map_t<entity_guid_t, u32>	   indices	  = {};
			frame_vector_t<component_view_t>		   components = {};

			bool read(const nlohmann::json* json, istream_t* stream, bool prefab)
			{
				const nlohmann::json* entities = json ? &json->at("local_entities") : nullptr;
				const nlohmann::json* records  = json ? &json->at("components") : nullptr;
				u32					  count	   = 0;

				if (json != nullptr)
				{
					if (!entities->is_array() || !records->is_array() || entities->size() > ECS_MAX_ENTITIES)
						return false;

					count = static_cast<u32>(entities->size());
				}
				else
				{
					if (stream->get_size() - stream->tellg() < sizeof(u32))
						return false;

					*stream >> count;

					if (count > (stream->get_size() - stream->tellg()) / world_cook_entity_header_t::MIN_WIRE_SIZE)
						return false;
				}

				if (count == 0 || count > ECS_MAX_ENTITIES)
					return false;

				headers.clear();
				headers.reserve(count);
				indices.clear();
				indices.reserve(count);

				for (u32 i = 0; i < count; ++i)
				{
					world_cook_entity_header_t& header = headers.emplace_back();

					if (json != nullptr)
						entities->at(i).get_to(header);
					else if (!header.deserialize(*stream))
						return false;

					if (header.guid == NULL_ENTITY_GUID || (prefab && (header.guid != i + 1 || header.prefab != NULL_RESOURCE_HANDLE)))
						return false;

					if (i == 0)
					{
						if (prefab && header.parent_guid != NULL_ENTITY_GUID)
							return false;
					}
					else
					{
						const auto parent = indices.find(header.parent_guid);

						if (parent == indices.end() || headers[parent->second].prefab != NULL_RESOURCE_HANDLE)
							return false;
					}

					if (!indices.emplace(header.guid, i).second)
						return false;
				}

				if (indices.contains(headers.front().parent_guid))
					return false;

				if (records != nullptr)
					count = static_cast<u32>(records->size());
				else
				{
					if (stream->get_size() - stream->tellg() < sizeof(u32))
						return false;

					*stream >> count;

					if (count > (stream->get_size() - stream->tellg()) / (sizeof(sid_t) + sizeof(entity_guid_t) + sizeof(u32)))
						return false;
				}

				components.clear();
				components.reserve(count);

				for (u32 i = 0; i < count; ++i)
				{
					component_view_t& component = components.emplace_back();
					entity_guid_t	  owner		= NULL_ENTITY_GUID;

					if (records != nullptr)
					{
						const nlohmann::json& record = records->at(i);
						component.type				 = record.at("type").get<sid_t>();
						owner						 = record.at("entity").get<entity_guid_t>();
						component.json				 = &record.at("data");

						if (!component.json->is_object())
							return false;
					}
					else
					{
						if (stream->get_size() - stream->tellg() < sizeof(sid_t) + sizeof(entity_guid_t) + sizeof(u32))
							return false;

						*stream >> component.type >> owner >> component.size;

						if (component.size > stream->get_size() - stream->tellg())
							return false;

						component.bytes = stream->get_data_current();
						stream->skip_by(component.size);
					}

					const auto it = indices.find(owner);

					if (it == indices.end())
						return false;

					component.owner = it->second;

					if (headers[component.owner].prefab != NULL_RESOURCE_HANDLE)
						components.pop_back();
				}

				return true;
			}
		};

		bool write_component(ostream_t& stream, sid_t type, entity_guid_t owner, void* data, const reflected_entity_mapper_t& mapper)
		{
			stream << type << owner;
			const size_t offset = stream.get_size();
			stream << u32{0};

			if (data != nullptr && !reflection_registry_t::get().type_to_stream(type, data, &mapper, stream))
				return false;

			const u32 size = static_cast<u32>(stream.get_size() - offset - sizeof(u32));
			SFG_MEMCPY(stream.get_raw() + offset, &size, sizeof(size));
			return true;
		}

		struct hierarchy_writer_t
		{
			const world_t&								 world;
			const ecs_component_table_t&				 hierarchy	  = *world.find_component_table(type_id_t<component_hierarchy_t>::value);
			const ecs_component_table_t&				 excluded	  = *world.find_component_table(type_id_t<component_no_serialize_t>::value);
			const ecs_component_table_t&				 links		  = *world.find_component_table(type_id_t<component_prefab_reference_t>::value);
			frame_vector_t<entity_id_t>					 entities	  = {};
			frame_vector_t<const ecs_component_table_t*> tables		  = {};
			bool										 tables_ready = false;
			frame_hash_map_t<entity_guid_t, u32>		 local_ids	  = {};
			entity_id_t									 owner		  = NULL_ENTITY_ID;
			bool										 prefab		  = false;

			static bool map(void* context, u64& value, bool& local)
			{
				if (value == NULL_ENTITY_GUID)
					return true;

				const auto& writer = *static_cast<hierarchy_writer_t*>(context);

				if (writer.prefab)
				{
					const auto it = writer.local_ids.find(value);

					if (it == writer.local_ids.end())
					{
						SFG_ERR("prefab references entity {0} outside its hierarchy", value);
						return false;
					}

					value = it->second;
					return true;
				}

				const entity_id_t target = writer.world.find_by_guid(value);

				if (target == NULL_ENTITY_ID)
					return true;

				const auto* ref = writer.links.find_as_const<component_prefab_reference_t>(target);

				if (ref == nullptr || ref->is_root)
					return true;

				if (ref->root != writer.owner || ref->local_id < 2)
				{
					SFG_ERR("entity {0} references a private prefab child {1}", writer.world.get_entity_guid(writer.owner), value);
					return false;
				}

				value = ref->local_id;
				local = true;
				return true;
			}

			void collect(entity_id_t entity)
			{
				if (excluded.has(entity))
					return;

				const auto* ref = links.find_as_const<component_prefab_reference_t>(entity);

				if (!prefab && ref != nullptr && !ref->is_root)
					return;

				entities.push_back(entity);

				if (prefab)
					local_ids.emplace(world.get_entity_guid(entity), static_cast<u32>(entities.size()));
				else if (ref != nullptr)
					return;

				const auto& node = hierarchy.get_as_const<component_hierarchy_t>(entity);

				for (entity_id_t child = node.first_child; child != NULL_ENTITY_ID; child = hierarchy.get_as_const<component_hierarchy_t>(child).next_sibling)
					collect(child);
			}

			bool write(entity_id_t root, nlohmann::json* json, ostream_t* stream)
			{
				entities.clear();
				local_ids.clear();
				collect(root);

				if (entities.empty())
					return false;

				nlohmann::json* headers = nullptr;
				nlohmann::json* records = nullptr;

				if (json != nullptr)
				{
					*json	= nlohmann::json::object();
					headers = &((*json)["local_entities"] = nlohmann::json::array());
					records = &((*json)["components"] = nlohmann::json::array());
					headers->get_ref<nlohmann::json::array_t&>().reserve(entities.size());
				}
				else
					*stream << static_cast<u32>(entities.size());

				for (u32 i = 0; i < entities.size(); ++i)
				{
					const entity_id_t	id	   = entities[i];
					const entity_guid_t parent = world.get_entity_guid(world.get_entity_parent(id));
					const auto*			ref	   = links.find_as_const<component_prefab_reference_t>(id);

					const world_cook_entity_header_t header = {
						.guid		 = prefab ? i + 1 : world.get_entity_guid(id),
						.parent_guid = prefab ? (i == 0 ? NULL_ENTITY_GUID : local_ids.at(parent)) : parent,
						.name		 = world.get_entity_name(id),
						.local_pos	 = world.get_entity_pos_local(id),
						.local_rot	 = world.get_entity_rot_local(id),
						.local_scale = world.get_entity_scale_local(id),
						.prefab		 = prefab || ref == nullptr ? NULL_RESOURCE_HANDLE : ref->prefab,
					};

					if (headers != nullptr)
						headers->emplace_back(header);
					else
						*stream << header;
				}

				const size_t offset = stream ? stream->get_size() : 0;
				u32			 count	= 0;

				if (stream != nullptr)
					*stream << count;

				reflection_registry_t&			registry = reflection_registry_t::get();
				const reflected_entity_mapper_t mapper	 = {this, map};

				if (!tables_ready)
				{
					tables_ready = true;

					for (const auto& table : world.get_component_tables())
					{
						const auto* desc = registry.find_type(table.get_type_id());

						if (desc != nullptr && !desc->flags.is_set(reflected_type_flag_no_serialization) && !table.is_empty())
							tables.push_back(&table);
					}
				}

				for (u32 i = 0; i < entities.size(); ++i)
				{
					owner = entities[i];

					if (!prefab && links.has(owner))
						continue;

					const entity_guid_t guid = prefab ? i + 1 : world.get_entity_guid(owner);

					for (const ecs_component_table_t* table : tables)
					{
						if (!table->has(owner))
							continue;

						const sid_t type = table->get_type_id();
						void*		data = const_cast<void*>(table->get(owner));

						if (records != nullptr)
						{
							nlohmann::json& record = records->emplace_back();
							record["type"]		   = type;
							record["entity"]	   = guid;

							if (data == nullptr)
								record["data"] = nlohmann::json::object();
							else if (!registry.type_to_json(type, data, &mapper, record["data"]))
								return false;
						}
						else if (!write_component(*stream, type, guid, data, mapper))
							return false;

						++count;
					}
				}

				if (stream != nullptr)
					SFG_MEMCPY(stream->get_raw() + offset, &count, sizeof(count));

				return true;
			}

			bool write_world(nlohmann::json* json, ostream_t* stream)
			{
				const ecs_component_table_ref_t refs[] = {
					world.find_component_table(type_id_t<component_alive_t>::value)->ref(),
					hierarchy.ref(),
				};

				u32 count = 0;

				if (json != nullptr)
					*json = nlohmann::json::array();
				else
					*stream << WORLD_MAGIC << world_cooker_t::WIRE_VERSION << count;

				const size_t offset = stream ? stream->get_size() - sizeof(count) : 0;

				for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
				{
					if (row.get<component_hierarchy_t>(1).parent != NULL_ENTITY_ID || excluded.has(row.id))
						continue;

					if (!write(row.id, json ? &json->emplace_back() : nullptr, stream))
						return false;

					++count;
				}

				if (stream != nullptr)
					SFG_MEMCPY(stream->get_raw() + offset, &count, sizeof(count));

				return true;
			}
		};

		struct hierarchy_compiler_t
		{
			hierarchy_t hierarchy = {};
			void*		scratch	  = nullptr;
			size_t		capacity  = 0;
			size_t		alignment = 0;
			bool		prefab	  = false;

			static bool validate_reference(void* context, u64& value, bool& local)
			{
				const auto& compiler = *static_cast<hierarchy_compiler_t*>(context);
				return !local && (!compiler.prefab || value == NULL_ENTITY_GUID || (value > 0 && value <= compiler.hierarchy.headers.size()));
			}

			bool compile(const nlohmann::json& source, ostream_t& stream)
			{
				if (!hierarchy.read(&source, nullptr, prefab))
					return false;

				stream << static_cast<u32>(hierarchy.headers.size());

				for (const auto& header : hierarchy.headers)
					stream << header;

				stream << static_cast<u32>(hierarchy.components.size());
				const reflected_entity_mapper_t mapper	 = {this, validate_reference};
				reflection_registry_t&			registry = reflection_registry_t::get();

				for (const component_view_t& record : hierarchy.components)
				{
					const reflected_type_t* desc = registry.find_type(record.type);

					if (desc == nullptr || desc->flags.is_set(reflected_type_flag_no_serialization) || desc->default_init_fn == nullptr)
					{
						SFG_ERR("cannot cook component {0}", record.type);
						return false;
					}

					const auto& header = hierarchy.headers[record.owner];
					void*		data   = nullptr;

					if (!desc->flags.is_set(reflected_type_flag_tag_component))
					{
						if (!desc->flags.is_set(reflected_type_flag_component))
							return false;

						if (desc->size > capacity || desc->alignment > alignment)
						{
							capacity  = std::max(capacity, desc->size);
							alignment = std::max(alignment, desc->alignment);
							scratch	  = frame_allocator_tls_t::allocate(capacity, alignment);
						}

						data = scratch;
						desc->default_init_fn(data);

						if (!registry.type_from_json(record.type, data, &mapper, *record.json))
							return false;
					}

					if (!write_component(stream, record.type, header.guid, data, mapper))
						return false;
				}

				return true;
			}
		};

		struct load_t
		{
			world_t&													 world;
			ecs_component_table_t&										 links	   = world.get_component_table<component_prefab_reference_t>();
			frame_vector_t<entity_id_t>									 created   = {};
			frame_hash_map_t<resource_handle_t, const prefab_runtime_t*> prefabs   = {};
			frame_vector_t<u32>											 offsets   = {};
			frame_hash_map_t<sid_t, ecs_component_table_t*>				 tables	   = {};
			hierarchy_t													 hierarchy = {};
			bool														 complete  = false;

			~load_t()
			{
				if (!complete)
				{
					for (entity_id_t entity : created)
					{
						if (world.is_alive(entity))
							world.destroy_entity_tree(entity);
					}
				}

				for (const auto& [handle, prefab] : prefabs)
					resource_manager_t::get().unload_resource(handle);
			}

			static bool resolve_reference(void* context, u64& value, bool& local)
			{
				if (local)
					return false;

				if (value == NULL_ENTITY_GUID)
					return true;

				const auto& load = *static_cast<load_t*>(context);
				const auto	it	 = load.hierarchy.indices.find(value);

				if (it != load.hierarchy.indices.end())
				{
					value = load.world.get_entity_guid(load.created[load.offsets[it->second]]);
					return true;
				}

				const entity_id_t target = load.world.find_by_guid(value);

				if (target == NULL_ENTITY_ID)
					return true;

				const auto* ref = load.links.find_as_const<component_prefab_reference_t>(target);
				return ref == nullptr || ref->is_root;
			}

			ecs_component_table_t* find_table(sid_t type)
			{
				const auto it = tables.find(type);

				if (it != tables.end())
					return it->second;

				return tables.emplace(type, world.find_component_table(type)).first->second;
			}

			bool apply(entity_id_t entity, const component_view_t& record)
			{
				reflection_registry_t&	registry = reflection_registry_t::get();
				const reflected_type_t* desc	 = registry.find_type(record.type);
				ecs_component_table_t*	table	 = find_table(record.type);

				if (desc == nullptr || table == nullptr || desc->flags.is_set(reflected_type_flag_no_serialization) || table->has(entity))
				{
					SFG_ERR("invalid or duplicate component {0}", record.type);
					return false;
				}

				void* data = table->add(entity);

				if (data == nullptr)
					return record.size == 0;

				const reflected_entity_mapper_t mapper = {this, resolve_reference};
				registry.initialize_type(record.type, data);

				if (record.json != nullptr)
					return registry.type_from_json(record.type, data, &mapper, *record.json);

				istream_t stream = {record.bytes, record.size};
				return registry.type_from_stream(record.type, data, &mapper, stream) && stream.is_eof();
			}

			template <typename T> void place(entity_id_t entity, entity_id_t parent, const T& node)
			{
				if (parent != NULL_ENTITY_ID)
					world.attach_to(entity, parent, false);

				world.set_entity_pos_local(entity, node.local_pos);
				world.set_entity_rot_local(entity, node.local_rot);
				world.set_entity_scale_local(entity, node.local_scale);
			}

			const prefab_runtime_t* acquire(resource_handle_t handle)
			{
				resource_manager_t& resources = resource_manager_t::get();
				const auto			used	  = world.get_used_resources().find(handle);

				if (used != world.get_used_resources().end())
					return used->second == resource_type_e::prefab ? resources.find_runtime<prefab_runtime_t>(handle) : nullptr;

				const auto it = prefabs.find(handle);

				if (it != prefabs.end())
					return it->second;

				if (resources.load_resource(handle, resource_type_e::prefab) != resource_state_e::ready)
					return nullptr;

				return prefabs.emplace(handle, resources.find_runtime<prefab_runtime_t>(handle)).first->second;
			}

			entity_id_t spawn(resource_handle_t handle, entity_guid_t guid, const world_cook_entity_header_t* override_root, entity_id_t existing_root = NULL_ENTITY_ID)
			{
				const prefab_runtime_t* loaded = acquire(handle);

				if (loaded == nullptr)
					return NULL_ENTITY_ID;

				const prefab_runtime_t& runtime = *loaded;

				if (runtime.entity_count > world.get_available_entity_count() + (existing_root != NULL_ENTITY_ID ? 1 : 0))
					return NULL_ENTITY_ID;

				const u32 start = static_cast<u32>(created.size());

				if (existing_root != NULL_ENTITY_ID)
					created.push_back(existing_root);

				for (u32 i = existing_root == NULL_ENTITY_ID ? 0 : 1; i < runtime.entity_count; ++i)
				{
					const prefab_entity_t& node = runtime.entities[i];
					const char*			   name = i == 0 && override_root != nullptr ? override_root->name.c_str() : node.name;
					const entity_id_t	   id	= world.create_entity(name, i == 0 ? guid : NULL_ENTITY_GUID);
					created.push_back(id);
					auto& link	  = links.add_or_get_as<component_prefab_reference_t>(id);
					link.prefab	  = handle;
					link.root	  = created[start];
					link.local_id = i + 1;
					link.is_root  = i == 0;

					if (i != 0 || override_root == nullptr)
						place(id, i == 0 ? NULL_ENTITY_ID : created[start + node.parent - 1], node);
				}

				for (u32 i = 0; i < runtime.component_count; ++i)
				{
					const prefab_component_t& component = runtime.components[i];

					const entity_id_t	   owner = created[start + component.owner];
					ecs_component_table_t* table = find_table(component.type);

					if (table == nullptr || table->get_type_desc().size != component.size || table->has(owner))
						return NULL_ENTITY_ID;

					u8* data = static_cast<u8*>(table->add(owner));

					if (component.size == 0)
						continue;

					SFG_MEMCPY(data, runtime.data + component.offset, component.size);

					for (u32 j = 0; j < component.reference_count; ++j)
					{
						const u32	   offset = runtime.reference_offsets[component.first_reference + j];
						entity_guid_t& local  = *reinterpret_cast<entity_guid_t*>(data + offset);
						local				  = world.get_entity_guid(created[start + local - 1]);
					}
				}

				return created[start];
			}

			entity_id_t read(const nlohmann::json* json, istream_t* stream, bool generate)
			{
				if (!hierarchy.read(json, stream, false))
					return NULL_ENTITY_ID;

				offsets.clear();
				offsets.reserve(hierarchy.headers.size());

				for (const auto& header : hierarchy.headers)
				{
					const entity_guid_t guid = generate ? NULL_ENTITY_GUID : header.guid;

					if (world.find_by_guid(guid) != NULL_ENTITY_ID || world.get_available_entity_count() == 0)
						return NULL_ENTITY_ID;

					const auto		  it	 = hierarchy.indices.find(header.parent_guid);
					const entity_id_t parent = it == hierarchy.indices.end() ? world.find_by_guid(header.parent_guid) : created[offsets[it->second]];

					if (parent != NULL_ENTITY_ID && it == hierarchy.indices.end() && links.has(parent))
						return NULL_ENTITY_ID;

					offsets.push_back(static_cast<u32>(created.size()));
					entity_id_t id = NULL_ENTITY_ID;

					if (header.prefab != NULL_RESOURCE_HANDLE)
						id = spawn(header.prefab, guid, &header);
					else
					{
						id = world.create_entity(header.name.c_str(), guid);
						created.push_back(id);
					}

					if (id == NULL_ENTITY_ID)
						return NULL_ENTITY_ID;

					place(id, parent, header);
				}

				for (const auto& record : hierarchy.components)
				{
					if (!apply(created[offsets[record.owner]], record))
						return NULL_ENTITY_ID;
				}

				return created[offsets.front()];
			}

			bool finish()
			{
				world_util_t::sync_resources(world);
				complete = true;
				return true;
			}
		};
	}

	bool prefab_loader_t::decode(istream_t& stream, chunk_allocator_t& memory, prefab_runtime_t& runtime, prefab_internals_t& storage)
	{
		hierarchy_t hierarchy = {};

		if (!hierarchy.read(nullptr, &stream, true) || !stream.is_eof())
			return false;

		size_t bytes = 0;

		for (const auto& header : hierarchy.headers)
			bytes += header.name.size() + 1;

		reflection_registry_t& registry = reflection_registry_t::get();

		for (const auto& component : hierarchy.components)
		{
			const reflected_type_t* desc = registry.find_type(component.type);

			if (desc == nullptr || desc->flags.is_set(reflected_type_flag_no_serialization))
				return false;

			if (desc->flags.is_set(reflected_type_flag_tag_component))
			{
				if (component.size != 0)
					return false;

				continue;
			}

			if (!desc->flags.is_set(reflected_type_flag_component) || desc->default_init_fn == nullptr || desc->alignment == 0 || desc->alignment > alignof(std::max_align_t))
				return false;

			bytes = ALIGN_UP(bytes, desc->alignment) + desc->size;
		}

		if (bytes > UINT32_MAX - alignof(std::max_align_t))
			return false;

		prefab_entity_t*	nodes	= nullptr;
		prefab_component_t* records = nullptr;
		storage						= {};
		storage.entities			= memory.allocate(hierarchy.headers.size(), nodes);
		storage.data				= memory.allocate_bytes(bytes, alignof(std::max_align_t));
		u8* data					= memory.get<u8>(storage.data);

		if (!hierarchy.components.empty())
			storage.components = memory.allocate(hierarchy.components.size(), records);

		u32 offset = 0;

		for (const auto& header : hierarchy.headers)
		{
			const u32 length = static_cast<u32>(header.name.size() + 1);
			SFG_MEMCPY(data + offset, header.name.c_str(), length);

			nodes[header.guid - 1] = {
				.name		 = reinterpret_cast<const char*>(data + offset),
				.local_pos	 = header.local_pos,
				.local_rot	 = header.local_rot,
				.local_scale = header.local_scale,
				.parent		 = header.parent_guid == NULL_ENTITY_GUID ? 0 : static_cast<u32>(header.parent_guid),
			};

			offset += length;
		}

		struct fixups_t
		{
			frame_vector_t<u32> offsets = {};
			u8*					base	= nullptr;
			size_t				count	= 0;

			static bool collect(void* context, u64& value, bool& local)
			{
				auto& fixups = *static_cast<fixups_t*>(context);

				if (local)
					return false;

				if (value == NULL_ENTITY_GUID)
					return true;

				if (value == 0 || value > fixups.count)
					return false;

				// ECS components store their fields and array elements inline. These offsets live only in this loaded template.
				fixups.offsets.push_back(static_cast<u32>(reinterpret_cast<u8*>(&value) - fixups.base));
				return true;
			}
		};

		fixups_t						fixups = {.count = hierarchy.headers.size()};
		const reflected_entity_mapper_t mapper = {&fixups, fixups_t::collect};

		for (u32 i = 0; i < hierarchy.components.size(); ++i)
		{
			const component_view_t& component = hierarchy.components[i];
			const reflected_type_t& desc	  = *registry.find_type(component.type);
			prefab_component_t&		record	  = records[i];
			record							  = {.type = component.type, .owner = component.owner};

			if (desc.flags.is_set(reflected_type_flag_tag_component))
				continue;

			offset				   = static_cast<u32>(ALIGN_UP(offset, desc.alignment));
			record.offset		   = offset;
			record.size			   = static_cast<u32>(desc.size);
			record.first_reference = static_cast<u32>(fixups.offsets.size());
			fixups.base			   = data + offset;
			desc.default_init_fn(fixups.base);
			istream_t input = {component.bytes, component.size};

			if (!registry.type_from_stream(component.type, fixups.base, &mapper, input) || !input.is_eof())
			{
				memory.free(storage.components);
				memory.free(storage.entities);
				memory.free(storage.data);
				storage = {};
				return false;
			}

			record.reference_count = static_cast<u32>(fixups.offsets.size()) - record.first_reference;
			offset += record.size;
		}

		u32* references = nullptr;

		if (!fixups.offsets.empty())
		{
			storage.reference_offsets = memory.allocate(fixups.offsets.size(), references);
			SFG_MEMCPY(references, fixups.offsets.data(), fixups.offsets.size() * sizeof(u32));
		}

		runtime = {
			.entities		   = nodes,
			.components		   = records,
			.data			   = data,
			.reference_offsets = references,
			.entity_count	   = static_cast<u32>(hierarchy.headers.size()),
			.component_count   = static_cast<u32>(hierarchy.components.size()),
		};

		return true;
	}

	bool world_cooker_t::world_to_stream(const world_t& world, ostream_t& out_stream)
	{
		hierarchy_writer_t writer = {world};
		return writer.write_world(nullptr, &out_stream);
	}

	bool world_cooker_t::world_to_json(const world_t& world, nlohmann::json& out_json)
	{
		hierarchy_writer_t writer = {world};
		out_json				  = nlohmann::json::object();
		return writer.write_world(&out_json["root_entities"], nullptr);
	}

	bool world_cooker_t::world_json_to_stream(const nlohmann::json& source, ostream_t& out_stream)
	{
		try
		{
			const auto& roots = source.at("root_entities");

			if (!roots.is_array() || roots.size() > ECS_MAX_ENTITIES)
				return false;

			hierarchy_compiler_t compiler = {};
			out_stream << WORLD_MAGIC << WIRE_VERSION << static_cast<u32>(roots.size());

			for (const auto& root : roots)
			{
				if (!compiler.compile(root, out_stream))
					return false;
			}

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to cook world JSON: {0}", error.what());
			return false;
		}
	}

	bool world_cooker_t::prefab_json_to_stream(const nlohmann::json& source, ostream_t& out_stream)
	{
		try
		{
			hierarchy_compiler_t compiler = {.prefab = true};
			return compiler.compile(source, out_stream);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to cook prefab JSON: {0}", error.what());
			return false;
		}
	}

	bool world_cooker_t::world_from_json(world_t& world, const nlohmann::json& in_json)
	{
		try
		{
			const auto& roots = in_json.at("root_entities");

			if (!roots.is_array() || roots.size() > ECS_MAX_ENTITIES)
				return false;

			load_t load = {world};

			for (const auto& root : roots)
			{
				if (load.read(&root, nullptr, false) == NULL_ENTITY_ID)
					return false;
			}

			return load.finish();
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize world JSON: {0}", error.what());
			return false;
		}
	}

	bool world_cooker_t::world_from_stream(world_t& world, istream_t& in_stream)
	{
		if (in_stream.get_size() - in_stream.tellg() < 3 * sizeof(u32))
			return false;

		u32 magic	= 0;
		u32 version = 0;
		u32 count	= 0;
		in_stream >> magic >> version >> count;

		if (magic != WORLD_MAGIC || version != WIRE_VERSION || count > ECS_MAX_ENTITIES)
			return false;

		load_t load = {world};

		for (u32 i = 0; i < count; ++i)
		{
			if (load.read(nullptr, &in_stream, false) == NULL_ENTITY_ID)
				return false;
		}

		return in_stream.is_eof() && load.finish();
	}

	bool world_cooker_t::entity_to_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json)
	{
		hierarchy_writer_t writer = {world};
		return writer.write(entity, &out_json, nullptr);
	}

	bool world_cooker_t::entity_to_stream(const world_t& world, entity_id_t entity, ostream_t& out_stream)
	{
		hierarchy_writer_t writer = {world};
		return writer.write(entity, nullptr, &out_stream);
	}

	bool world_cooker_t::entity_to_prefab_json(const world_t& world, entity_id_t entity, nlohmann::json& out_json)
	{
		hierarchy_writer_t writer = {.world = world, .prefab = true};
		return writer.write(entity, &out_json, nullptr);
	}

	bool world_cooker_t::entity_to_prefab_stream(const world_t& world, entity_id_t entity, ostream_t& out_stream)
	{
		hierarchy_writer_t writer = {.world = world, .prefab = true};
		return writer.write(entity, nullptr, &out_stream);
	}

	entity_id_t world_cooker_t::entity_from_json(world_t& world, const nlohmann::json& in_json)
	{
		try
		{
			load_t			  load = {world};
			const entity_id_t root = load.read(&in_json, nullptr, false);

			if (root != NULL_ENTITY_ID)
				load.finish();

			return root;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize entity JSON: {0}", error.what());
			return NULL_ENTITY_ID;
		}
	}

	entity_id_t world_cooker_t::entity_from_stream(world_t& world, istream_t& in_stream, bool generate_new_guids)
	{
		load_t			  load = {world};
		const entity_id_t root = load.read(nullptr, &in_stream, generate_new_guids);

		if (root != NULL_ENTITY_ID)
		{
			if (load.prefabs.empty())
				load.complete = true;
			else
				load.finish();
		}

		return root;
	}

	bool world_cooker_t::component_to_stream(const world_t& world, entity_id_t owner, sid_t type, const void* data, ostream_t& stream)
	{
		hierarchy_writer_t				writer = {.world = world, .owner = owner};
		const reflected_entity_mapper_t mapper = {&writer, hierarchy_writer_t::map};
		return reflection_registry_t::get().type_to_stream(type, const_cast<void*>(data), &mapper, stream);
	}

	bool world_cooker_t::component_from_stream(const world_t& world, entity_id_t owner, sid_t type, void* data, istream_t& stream)
	{
		struct instance_t
		{
			const world_t&						 world;
			entity_id_t							 owner	  = NULL_ENTITY_ID;
			frame_hash_map_t<u32, entity_guid_t> children = {};

			static bool resolve(void* context, u64& value, bool& local)
			{
				auto&		instance = *static_cast<instance_t*>(context);
				const auto& links	 = instance.world.get_component_table<component_prefab_reference_t>();

				if (!local)
				{
					const entity_id_t target = instance.world.find_by_guid(value);

					if (target == NULL_ENTITY_ID)
						return true;

					const auto* ref = links.find_as_const<component_prefab_reference_t>(target);
					return ref == nullptr || ref->is_root;
				}

				if (value < 2 || value > ECS_MAX_ENTITIES)
					return false;

				if (instance.children.empty())
				{
					const auto* root = links.find_as_const<component_prefab_reference_t>(instance.owner);

					if (root == nullptr || !root->is_root)
						return false;

					const auto& hierarchy = instance.world.get_component_table<component_hierarchy_t>();
					const auto	collect	  = [&](const auto& self, entity_id_t id) -> void {
						const auto& node = hierarchy.get_as_const<component_hierarchy_t>(id);

						for (entity_id_t child = node.first_child; child != NULL_ENTITY_ID; child = hierarchy.get_as_const<component_hierarchy_t>(child).next_sibling)
						{
							const auto* link = links.find_as_const<component_prefab_reference_t>(child);

							if (link == nullptr || link->root != instance.owner)
								continue;

							instance.children.emplace(link->local_id, instance.world.get_entity_guid(child));
							self(self, child);
						}
					};

					collect(collect, instance.owner);
				}

				const auto it = instance.children.find(static_cast<u32>(value));

				if (it == instance.children.end())
					return false;

				value = it->second;
				return true;
			}
		};

		instance_t						instance = {world, owner};
		const reflected_entity_mapper_t mapper	 = {&instance, instance_t::resolve};
		return reflection_registry_t::get().type_from_stream(type, data, &mapper, stream) && stream.is_eof();
	}

	entity_id_t world_cooker_t::spawn_prefab(world_t& world, resource_handle_t prefab_handle, entity_guid_t root_guid)
	{
		if (prefab_handle == NULL_RESOURCE_HANDLE || world.find_by_guid(root_guid) != NULL_ENTITY_ID)
			return NULL_ENTITY_ID;

		load_t			  load = {world};
		const entity_id_t root = load.spawn(prefab_handle, root_guid, nullptr);

		if (root != NULL_ENTITY_ID)
			load.finish();

		return root;
	}

	bool world_cooker_t::reload_prefab_instances(world_t& world, resource_handle_t prefab_handle, bool& changed)
	{
		changed									 = false;
		load_t							load	 = {world};
		const ecs_component_table_ref_t ref		 = load.links.ref();
		frame_vector_t<entity_id_t>		roots	 = {};
		size_t							children = 0;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = &ref, .size = 1}))
		{
			const auto& link = row.get<component_prefab_reference_t>(0);

			if (link.prefab != prefab_handle)
				continue;

			if (link.is_root)
				roots.push_back(row.id);
			else
				++children;
		}

		if (roots.empty())
			return true;

		const prefab_runtime_t* runtime = load.acquire(prefab_handle);

		if (runtime == nullptr || (runtime->entity_count - 1) * roots.size() > world.get_available_entity_count() + children)
			return false;

		// Check the entire replacement before releasing any live instance.
		frame_vector_t<std::pair<u32, sid_t>> components = {};
		components.reserve(runtime->component_count);

		for (u32 i = 0; i < runtime->component_count; ++i)
		{
			const prefab_component_t& component = runtime->components[i];
			const auto*				  table		= load.find_table(component.type);

			if (table == nullptr || table->get_type_desc().size != component.size)
				return false;

			components.emplace_back(component.owner, component.type);
		}

		std::sort(components.begin(), components.end());

		if (std::adjacent_find(components.begin(), components.end()) != components.end())
			return false;

		for (entity_id_t root : roots)
			world.reset_prefab_root(root);

		load.created.reserve(runtime->entity_count);

		for (entity_id_t root : roots)
		{
			load.created.clear();
			const entity_id_t result = load.spawn(prefab_handle, NULL_ENTITY_GUID, nullptr, root);
			SFG_ASSERT(result == root);
		}

		changed = true;
		return load.finish();
	}

	bool world_cooker_t::can_make_prefab_chain(const world_t& world, entity_id_t entity, const char** out_error)
	{
		if (out_error != nullptr)
			*out_error = nullptr;

		hierarchy_writer_t writer = {.world = world, .prefab = true};
		writer.collect(entity);

		if (writer.entities.empty())
		{
			if (out_error != nullptr)
				*out_error = "The hierarchy has no entities to convert.";

			return false;
		}

		for (entity_id_t id : writer.entities)
		{
			if (writer.links.has(id))
			{
				if (out_error != nullptr)
					*out_error = "Break the existing prefab link before converting this hierarchy.";

				SFG_ERR("break the existing prefab link before converting this hierarchy");
				return false;
			}
		}

		if (writer.entities.size() == 1)
			return true;

		const reflection_registry_t& registry = reflection_registry_t::get();

		const auto references_child = [&](const auto& self, const reflected_type_t& type, u8* object) -> bool {
			for (u32 i = type.fields.start; i < type.fields.end; ++i)
			{
				const reflected_field_t& field	  = *registry.get_field(i);
				const auto&				 ops	  = field.container_ops;
				const bool				 array	  = field.value_type == reflected_value_type_e::container;
				const auto				 value	  = array ? ops.element_value_type : field.value_type;
				const sid_t				 sub_type = array ? ops.element_sub_type_id : field.sub_type_id;

				if (value != reflected_value_type_e::object && (value != reflected_value_type_e::u64 || sub_type != REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID))
					continue;

				u8*			 data  = object + field.offset;
				const size_t count = array ? ops.get_element_size_fn(data) : 1;

				for (u32 j = 0; j < count; ++j)
				{
					u8* element = array ? ops.get_element_ptr_fn(data, j) : data;

					if (value == reflected_value_type_e::object)
					{
						if (self(self, *registry.find_type(sub_type), element))
							return true;

						continue;
					}

					const auto it = writer.local_ids.find(*reinterpret_cast<const entity_guid_t*>(element));

					if (it != writer.local_ids.end() && it->second != 1)
						return true;
				}
			}

			return false;
		};

		for (const auto& table : world.get_component_tables())
		{
			const reflected_type_t* type = registry.find_type(table.get_type_id());

			if (type == nullptr || type->flags.is_set(reflected_type_flag_no_serialization | reflected_type_flag_tag_component) || table.is_empty())
				continue;

			const ecs_component_table_ref_t ref = table.ref();

			for (const auto& row : ecs_t::inner_join({.data = &ref, .size = 1}))
			{
				if (writer.excluded.has(row.id) || writer.local_ids.contains(world.get_entity_guid(row.id)))
					continue;

				if (references_child(references_child, *type, static_cast<u8*>(row.components[0])))
				{
					if (out_error != nullptr)
						*out_error = "An entity outside this hierarchy references a child of the proposed prefab.";

					SFG_ERR("entity {0} references a child of the proposed prefab", world.get_entity_guid(row.id));
					return false;
				}
			}
		}

		return true;
	}

	void world_cooker_t::make_prefab_chain(world_t& world, entity_id_t entity, resource_handle_t prefab_handle)
	{
		hierarchy_writer_t writer = {.world = world, .prefab = true};
		writer.collect(entity);
		ecs_component_table_t& links = *world.find_component_table(type_id_t<component_prefab_reference_t>::value);

		for (u32 i = 0; i < writer.entities.size(); ++i)
		{
			auto& ref	 = links.add_or_get_as<component_prefab_reference_t>(writer.entities[i]);
			ref.is_root	 = i == 0;
			ref.prefab	 = prefab_handle;
			ref.root	 = entity;
			ref.local_id = i + 1;
		}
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

}
