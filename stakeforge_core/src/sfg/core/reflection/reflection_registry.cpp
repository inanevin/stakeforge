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

#include "core/reflection/reflection_registry.hpp"
#include "core/data/ostream.hpp"
#include "core/data/istream.hpp"
#include "core/data/string_util.hpp"
#include "core/io/assert.hpp"
#include "core/math/math.hpp"
#include "core/memory/memory.hpp"
#include "core/vendor/nhlohmann/json.hpp"

#include <algorithm>

namespace sfg
{
#define PLUGIN_INDEX_BASE		   0x80000000u
#define FLOAT_ROUND_PRECISION_JSON 1'000'000.0f

	namespace
	{
		bool field_to_stream(const reflected_field_t& field, void* obj, const reflected_entity_mapper_t* entities, ostream_t& out_stream)
		{
			u8* data = reinterpret_cast<u8*>(obj) + field.offset;

			if (entities != nullptr && field.sub_type_id == REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID && field.value_type == reflected_value_type_e::u64)
			{
				if (field.size != sizeof(u64))
					return false;

				u64	 value = *reinterpret_cast<const u64*>(data);
				bool local = false;

				if (!entities->map(entities->context, value, local))
					return false;

				out_stream << static_cast<u8>(local) << value;
				return true;
			}

			if (field.value_type == reflected_value_type_e::invalid)
			{
				SFG_ERR("can't write field to stream because value type is invalid!");
				return false;
			}

			if (field.value_type == reflected_value_type_e::object)
			{
				return reflection_registry_t::get().type_to_stream(field.sub_type_id, data, entities, out_stream);
			}

			if (field.value_type == reflected_value_type_e::container)
			{
				if (field.container_ops.get_element_ptr_fn == nullptr || field.container_ops.get_element_size_fn == nullptr)
					return false;

				const u32 item_size = static_cast<u32>(field.container_ops.get_element_size_fn(data));
				out_stream << item_size;

				const reflected_field_t element_field = {
					.sub_type_id = field.container_ops.element_sub_type_id,
					.size		 = field.container_ops.element_value_size,
					.value_type	 = field.container_ops.element_value_type,
				};

				for (size_t i = 0; i < item_size; i++)
				{
					u8* element_data = field.container_ops.get_element_ptr_fn(data, static_cast<u32>(i));

					if (!field_to_stream(element_field, element_data, entities, out_stream))
						return false;
				}

				return true;
			}

			if (field.value_type == reflected_value_type_e::string)
			{
				string_t* str = reinterpret_cast<string_t*>(data);
				out_stream << *str;
				return true;
			}

			SFG_ASSERT(field.size != 0);
			const size_t write_size = field.size;
			out_stream.write_raw(data, write_size);
			return true;
		}

		bool field_from_stream(const reflected_field_t& field, void* obj, const reflected_entity_mapper_t* entities, istream_t& in_stream)
		{
			u8* data = reinterpret_cast<u8*>(obj) + field.offset;

			if (entities != nullptr && field.sub_type_id == REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID && field.value_type == reflected_value_type_e::u64)
			{
				if (field.size != sizeof(u64))
					return false;

				if (in_stream.get_size() - in_stream.tellg() < sizeof(u8) + sizeof(u64))
					return false;

				u8	 tag   = 0;
				u64& value = *reinterpret_cast<u64*>(data);
				in_stream >> tag >> value;
				bool local = tag == 1;
				return tag <= 1 && entities->map(entities->context, value, local);
			}

			if (field.value_type == reflected_value_type_e::invalid)
			{
				SFG_ERR("can't write field to stream because value type is invalid!");
				return false;
			}

			if (field.value_type == reflected_value_type_e::object)
			{
				return reflection_registry_t::get().type_from_stream(field.sub_type_id, data, entities, in_stream);
			}

			if (field.value_type == reflected_value_type_e::container)
			{
				if (in_stream.get_size() - in_stream.tellg() < sizeof(u32))
					return false;

				u32 item_size = 0;
				in_stream >> item_size;

				if (field.container_ops.capacity != 0 && item_size > field.container_ops.capacity)
					return false;

				const bool fixed_array = field.container_ops.storage == reflected_container_storage_e::fixed_array;

				if (!fixed_array && (field.container_ops.reset_fn == nullptr || field.container_ops.add_element_ptr_fn == nullptr))
					return false;

				if (!fixed_array)
					field.container_ops.reset_fn(data);

				const reflected_field_t element_field = {
					.sub_type_id = field.container_ops.element_sub_type_id,
					.size		 = field.container_ops.element_value_size,
					.value_type	 = field.container_ops.element_value_type,
				};

				for (size_t i = 0; i < item_size; i++)
				{
					u8* element_data = fixed_array ? field.container_ops.get_element_ptr_fn(data, static_cast<u32>(i)) : field.container_ops.add_element_ptr_fn(data);

					if (element_data == nullptr)
						return false;

					if (!field_from_stream(element_field, element_data, entities, in_stream))
						return false;
				}

				return true;
			}

			if (field.value_type == reflected_value_type_e::string)
			{
				string_t& str = *reinterpret_cast<string_t*>(data);

				if (in_stream.get_size() - in_stream.tellg() < sizeof(u32))
					return false;

				u32 size = 0;
				in_stream >> size;

				if (size > in_stream.get_size() - in_stream.tellg())
					return false;

				str.assign(reinterpret_cast<const char*>(in_stream.get_data_current()), size);
				in_stream.skip_by(size);
				return true;
			}

			SFG_ASSERT(field.size != 0);
			const size_t read_size = field.size;

			if (in_stream.get_size() - in_stream.tellg() < read_size)
				return false;

			in_stream.read_to_raw(data, read_size);
			return true;
		}

		bool field_to_json(const reflected_field_t& field, void* obj, const reflected_entity_mapper_t* entities, nlohmann::json& out_json)
		{
			u8* data = reinterpret_cast<u8*>(obj) + field.offset;

			if (entities != nullptr && field.sub_type_id == REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID && field.value_type == reflected_value_type_e::u64)
			{
				if (field.size != sizeof(u64))
					return false;

				u64	 value = *reinterpret_cast<const u64*>(data);
				bool local = false;

				if (!entities->map(entities->context, value, local))
					return false;

				if (local)
					out_json["local_id"] = value;
				else
					out_json = value;

				return true;
			}

			if (field.value_type == reflected_value_type_e::invalid)
			{
				SFG_ERR("can't write field to stream because value type is invalid!");
				return false;
			}

			if (field.value_type == reflected_value_type_e::container)
			{
				if (field.container_ops.get_element_ptr_fn == nullptr || field.container_ops.get_element_size_fn == nullptr)
					return false;

				const size_t item_size = field.container_ops.get_element_size_fn(data);

				out_json	   = nlohmann::json::array();
				auto& elements = out_json.get_ref<nlohmann::json::array_t&>();
				elements.resize(item_size);

				const reflected_field_t element_field = {
					.sub_type_id = field.container_ops.element_sub_type_id,
					.size		 = field.container_ops.element_value_size,
					.value_type	 = field.container_ops.element_value_type,
				};

				for (size_t i = 0; i < item_size; i++)
				{
					u8* element_data = field.container_ops.get_element_ptr_fn(data, static_cast<u32>(i));

					if (!field_to_json(element_field, element_data, entities, elements[i]))
						return false;
				}

				return true;
			}

			switch (field.value_type)
			{
			case reflected_value_type_e::object:
				return reflection_registry_t::get().type_to_json(field.sub_type_id, data, entities, out_json);
			case reflected_value_type_e::string:
				out_json = *reinterpret_cast<const string_t*>(data);
				break;
			case reflected_value_type_e::char_array:
				out_json = reinterpret_cast<const char*>(data);
				break;
			case reflected_value_type_e::boolean:
				out_json = *reinterpret_cast<const bool*>(data);
				break;
			case reflected_value_type_e::f32: {
				const float v = *reinterpret_cast<const float*>(data);
				out_json	  = math::round(v * FLOAT_ROUND_PRECISION_JSON) / FLOAT_ROUND_PRECISION_JSON;
				break;
			}

			case reflected_value_type_e::u64:
			case reflected_value_type_e::bitmask:
				switch (field.size)
				{
				case sizeof(u8):
					out_json = *reinterpret_cast<const u8*>(data);
					break;
				case sizeof(u16):
					out_json = *reinterpret_cast<const u16*>(data);
					break;
				case sizeof(u32):
					out_json = *reinterpret_cast<const u32*>(data);
					break;
				case sizeof(u64):
					out_json = *reinterpret_cast<const u64*>(data);
					break;
				default:
					SFG_ASSERT(false);
					break;
				}
				break;

			case reflected_value_type_e::i64:
				out_json = *reinterpret_cast<const i64*>(data);
				break;

			case reflected_value_type_e::u32:
				out_json = *reinterpret_cast<const u32*>(data);
				break;

			case reflected_value_type_e::i32:
				out_json = *reinterpret_cast<const i32*>(data);
				break;

			case reflected_value_type_e::u16:
				out_json = *reinterpret_cast<const u16*>(data);
				break;

			case reflected_value_type_e::i16:
				out_json = *reinterpret_cast<const i16*>(data);
				break;

			case reflected_value_type_e::u8:
				out_json = *reinterpret_cast<const u8*>(data);
				break;

			case reflected_value_type_e::i8:
				out_json = *reinterpret_cast<const i8*>(data);
				break;

			default:
				SFG_ERR("unsupported reflected value type");
				return false;
			}

			return true;
		}

		bool field_from_json(const reflected_field_t& field, void* obj, const reflected_entity_mapper_t* entities, const nlohmann::json& in_json)
		{
			u8* data = reinterpret_cast<u8*>(obj) + field.offset;

			if (entities != nullptr && field.sub_type_id == REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID && field.value_type == reflected_value_type_e::u64)
			{
				if (field.size != sizeof(u64))
					return false;

				bool local = in_json.is_object();
				u64& value = *reinterpret_cast<u64*>(data);
				value	   = local ? in_json.at("local_id").get<u64>() : in_json.get<u64>();
				return entities->map(entities->context, value, local);
			}

			if (field.value_type == reflected_value_type_e::invalid)
			{
				SFG_ERR("can't write field to stream because value type is invalid!");
				return false;
			}

			if (field.value_type == reflected_value_type_e::container)
			{
				const bool fixed_array = field.container_ops.storage == reflected_container_storage_e::fixed_array;

				if (!fixed_array && (field.container_ops.reset_fn == nullptr || field.container_ops.add_element_ptr_fn == nullptr))
					return false;

				if (!in_json.is_array())
					return false;

				const size_t sz = field.container_ops.storage == reflected_container_storage_e::dynamic ? in_json.size() : std::min(in_json.size(), static_cast<size_t>(field.container_ops.capacity));

				if (!fixed_array)
					field.container_ops.reset_fn(data);

				const reflected_field_t element_field = {
					.sub_type_id = field.container_ops.element_sub_type_id,
					.size		 = field.container_ops.element_value_size,
					.value_type	 = field.container_ops.element_value_type,
				};

				for (size_t i = 0; i < sz; i++)
				{
					u8* element_data = fixed_array ? field.container_ops.get_element_ptr_fn(data, static_cast<u32>(i)) : field.container_ops.add_element_ptr_fn(data);

					if (element_data == nullptr)
						return false;

					if (!field_from_json(element_field, element_data, entities, in_json[i]))
						return false;
				}

				return true;
			}

			switch (field.value_type)
			{
			case reflected_value_type_e::object:
				return reflection_registry_t::get().type_from_json(field.sub_type_id, data, entities, in_json);
			case reflected_value_type_e::string:
				in_json.get_to(*reinterpret_cast<string_t*>(data));
				break;
			case reflected_value_type_e::char_array: {
				const auto& val = in_json.get_ref<const nlohmann::json::string_t&>();

				if (val.size() >= field.size)
				{
					SFG_ERR("text exceeds character array capacity {0}", field.size);
					return false;
				}

				SFG_MEMCPY(data, val.data(), val.size());
				reinterpret_cast<char*>(data)[val.size()] = '\0';
				break;
			}
			case reflected_value_type_e::boolean:
				*reinterpret_cast<bool*>(data) = in_json;
				break;
			case reflected_value_type_e::f32:
				*reinterpret_cast<f32*>(data) = in_json;
				break;

			case reflected_value_type_e::u64:
			case reflected_value_type_e::bitmask: {
				const u64 value = in_json.get<u64>();

				switch (field.size)
				{
				case sizeof(u8):
					*reinterpret_cast<u8*>(data) = static_cast<u8>(value);
					break;
				case sizeof(u16):
					*reinterpret_cast<u16*>(data) = static_cast<u16>(value);
					break;
				case sizeof(u32):
					*reinterpret_cast<u32*>(data) = static_cast<u32>(value);
					break;
				case sizeof(u64):
					*reinterpret_cast<u64*>(data) = value;
					break;
				default:
					SFG_ASSERT(false);
					break;
				}
				break;
			}

			case reflected_value_type_e::i64:
				*reinterpret_cast<i64*>(data) = in_json;
				break;

			case reflected_value_type_e::u32:
				*reinterpret_cast<u32*>(data) = in_json;
				break;

			case reflected_value_type_e::i32:
				*reinterpret_cast<i32*>(data) = in_json;
				break;

			case reflected_value_type_e::u16:
				*reinterpret_cast<u16*>(data) = in_json;
				break;

			case reflected_value_type_e::i16:
				*reinterpret_cast<i16*>(data) = in_json;
				break;

			case reflected_value_type_e::u8:
				*reinterpret_cast<u8*>(data) = in_json;
				break;

			case reflected_value_type_e::i8:
				*reinterpret_cast<i8*>(data) = in_json;
				break;

			default:
				SFG_ERR("unsupported reflected value type");
				return false;
			}

			return true;
		}
	}

	reflection_registry_t::reflection_registry_t()
	{
		init();
	}

	reflection_registry_t::~reflection_registry_t()
	{
		uninit();
	}

	void reflection_registry_t::init()
	{
		_types.reserve(512);
		_type_indices.reserve(_types.capacity());
		_fields.reserve(1024);

		_text_allocator.init(2 * 1024 * 1024);
		_game_plugin_text_allocator.init(PLUGIN_TEXT_CAPACITY);
		_game_plugin_types.reserve(PLUGIN_TYPE_CAPACITY);
		_game_plugin_fields.reserve(PLUGIN_FIELD_CAPACITY);
	}

	void reflection_registry_t::uninit()
	{
		_type_indices.clear();
		_types.resize(0);
		_fields.resize(0);

		_game_plugin_types.resize(0);
		_game_plugin_fields.resize(0);
		_game_plugin_text_allocator.uninit();
		_text_allocator.uninit();
	}

	void reflection_registry_t::initialize_type(sid_t type_id, void* obj) const
	{
		const reflected_type_t* type = find_type(type_id);

		SFG_ASSERT(type != nullptr && type->default_init_fn != nullptr);

		type->default_init_fn(obj);
	}

	bool reflection_registry_t::type_to_stream(sid_t type_id, void* obj, const reflected_entity_mapper_t* entities, ostream_t& out_stream)
	{
		const reflected_type_t* type = find_type(type_id);

		if (type == nullptr)
		{
			SFG_ERR("type id could not be found! {0}", type_id);
			return false;
		}

		if (type->flags.is_set(reflected_type_flags_e::reflected_type_flag_enum))
		{
			out_stream.write_raw(reinterpret_cast<u8*>(obj), type->size);
			return true;
		}

		for (size_t i = type->fields.start; i < type->fields.end; i++)
		{
			const reflected_field_t& field = *get_field(static_cast<u32>(i));

			if (!field_to_stream(field, obj, entities, out_stream))
				return false;
		}

		return true;
	}

	bool reflection_registry_t::type_to_json(sid_t type_id, void* obj, const reflected_entity_mapper_t* entities, nlohmann::json& out_json)
	{
		const reflected_type_t* type = find_type(type_id);

		if (type == nullptr)
		{
			SFG_ERR("type id could not be found! {0}", type_id);
			return false;
		}

		try
		{
			if (type->flags.is_set(reflected_type_flags_e::reflected_type_flag_enum))
			{
				if (type->size == sizeof(u8))
				{
					out_json = *reinterpret_cast<u8*>(obj);
				}
				else if (type->size == sizeof(u16))
				{
					out_json = *reinterpret_cast<u16*>(obj);
				}
				else if (type->size == sizeof(u32))
				{
					out_json = *reinterpret_cast<u32*>(obj);
				}
				else
				{
					SFG_ERR("enum type size mismatch!");
					return false;
				}

				return true;
			}

			nlohmann::json type_json = nlohmann::json::object();

			for (size_t i = type->fields.start; i < type->fields.end; i++)
			{
				const reflected_field_t& field = *get_field(static_cast<u32>(i));

				if (!field_to_json(field, obj, entities, type_json[field.name]))
					return false;
			}

			out_json = std::move(type_json);
			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize JSON for type {0}: {1}", type_id, error.what());
			return false;
		}
	}

	bool reflection_registry_t::type_from_stream(sid_t type_id, void* obj, const reflected_entity_mapper_t* entities, istream_t& in_stream)
	{
		const reflected_type_t* type = find_type(type_id);

		if (type == nullptr)
		{
			SFG_ERR("type id could not be found! {0}", type_id);
			return false;
		}

		if (type->flags.is_set(reflected_type_flags_e::reflected_type_flag_enum))
		{
			u8* ptr = reinterpret_cast<u8*>(obj);

			if (in_stream.get_size() - in_stream.tellg() < type->size)
				return false;

			in_stream.read_to_raw(ptr, type->size);
			return true;
		}

		for (size_t i = type->fields.start; i < type->fields.end; i++)
		{
			const reflected_field_t& field = *get_field(static_cast<u32>(i));

			if (!field_from_stream(field, obj, entities, in_stream))
				return false;
		}

		return true;
	}

	bool reflection_registry_t::type_from_json(sid_t type_id, void* obj, const reflected_entity_mapper_t* entities, const nlohmann::json& in_json)
	{
		const reflected_type_t* type = find_type(type_id);

		if (type == nullptr)
		{
			SFG_ERR("type id could not be found! {0}", type_id);
			return false;
		}

		try
		{
			if (type->flags.is_set(reflected_type_flags_e::reflected_type_flag_enum))
			{
				if (type->size == sizeof(u8))
				{
					*reinterpret_cast<u8*>(obj) = in_json;
				}
				else if (type->size == sizeof(u16))
				{
					*reinterpret_cast<u16*>(obj) = in_json;
				}
				else if (type->size == sizeof(u32))
				{
					*reinterpret_cast<u32*>(obj) = in_json;
				}
				else
				{
					SFG_ERR("enum type size mismatch!");
					return false;
				}

				return true;
			}

			for (size_t i = type->fields.start; i < type->fields.end; i++)
			{
				const reflected_field_t& field = *get_field(static_cast<u32>(i));
				const auto				 value = in_json.find(field.name);

				if (value == in_json.end())
					continue;

				if (!field_from_json(field, obj, entities, *value))
					return false;
			}

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize JSON for type {0}: {1}", type_id, error.what());
			return false;
		}
	}

	void reflection_registry_t::remove_plugin_types()
	{
		for (const reflected_type_t& type : _game_plugin_types)
			_type_indices.erase(type.type_id);

		_game_plugin_types.resize(0);
		_game_plugin_fields.resize(0);
		_game_plugin_text_allocator.reset();
	}

	const reflected_type_t* reflection_registry_t::find_type(sid_t type_id) const
	{
		const auto it = _type_indices.find(type_id);

		if (it == _type_indices.end())
			return nullptr;

		const u32 index = it->second;
		return index >= PLUGIN_INDEX_BASE ? &_game_plugin_types[index - PLUGIN_INDEX_BASE] : &_types[index];
	}

	const reflected_field_t* reflection_registry_t::get_field(u32 index) const
	{
		const bool						   plugin	   = index >= PLUGIN_INDEX_BASE;
		const vector_t<reflected_field_t>& fields	   = plugin ? _game_plugin_fields : _fields;
		const u32						   field_index = plugin ? index - PLUGIN_INDEX_BASE : index;

		return field_index < fields.size() ? &fields[field_index] : nullptr;
	}

	void reflection_registry_t::register_type(const reflected_type_descriptor_t& descriptor)
	{
		SFG_ASSERT(descriptor.name != nullptr);
		SFG_ASSERT(descriptor.type_id != 0);
		SFG_ASSERT(descriptor.size != 0);

		const reflected_type_t* existing_type = find_type(descriptor.type_id);

		if (existing_type != nullptr)
		{
			SFG_WARN("reflection type already exists! {0}", existing_type->name);
			return;
		}

		const bool plugin = descriptor.owner == reflection_owner_e::game_plugin;

		vector_t<reflected_type_t>&	 types			= plugin ? _game_plugin_types : _types;
		vector_t<reflected_field_t>& fields			= plugin ? _game_plugin_fields : _fields;
		text_allocator_t&			 text_allocator = plugin ? _game_plugin_text_allocator : _text_allocator;
		const u32					 index_base		= plugin ? PLUGIN_INDEX_BASE : 0;
		reflected_type_t			 type			= {};

		SFG_ASSERT(!plugin || (types.size() < PLUGIN_TYPE_CAPACITY && fields.size() + descriptor.fields.size() <= PLUGIN_FIELD_CAPACITY));

		type.name = text_allocator.allocate(descriptor.name);

		if (descriptor.tooltip != nullptr)
			type.tooltip = text_allocator.allocate(descriptor.tooltip);

		if (descriptor.display_name != nullptr)
			type.display_name = text_allocator.allocate(descriptor.display_name);

		if (descriptor.category != nullptr)
			type.category = text_allocator.allocate(descriptor.category);

		type.type_id	  = descriptor.type_id;
		type.size		  = descriptor.size;
		type.alignment	  = descriptor.alignment;
		type.flags		  = descriptor.flags;
		type.bitmask_opts = descriptor.bitmask_opts;
		type.owner		  = descriptor.owner;
		SFG_MEMCPY(type.icon, descriptor.icon, sizeof(type.icon));

		if (descriptor.flags.is_set(reflected_type_flags_e::reflected_type_flag_enum))
		{
			SFG_ASSERT(descriptor.size == sizeof(u8) || descriptor.size == sizeof(u16) || descriptor.size == sizeof(u32));
		}

		type.fields.start	 = index_base + static_cast<u32>(fields.size());
		type.default_init_fn = descriptor.default_init_fn;

		if (descriptor.flags.is_set(reflected_type_flags_e::reflected_type_flag_component) || descriptor.flags.is_set(reflected_type_flags_e::reflected_type_flag_system_component) ||
			descriptor.flags.is_set(reflected_type_flags_e::reflected_type_flag_tag_component))
		{
			SFG_ASSERT(descriptor.default_init_fn != nullptr);
		}

		for (const reflected_field_descriptor_t& field_desc : descriptor.fields)
		{
			reflected_field_t field = {};
			SFG_ASSERT(field_desc.name != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::object || field_desc.sub_type_id != 0);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || field_desc.container_ops.get_element_ptr_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || field_desc.container_ops.get_element_size_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || field_desc.container_ops.storage == reflected_container_storage_e::fixed_array || field_desc.container_ops.add_element_ptr_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || field_desc.container_ops.storage == reflected_container_storage_e::fixed_array || field_desc.container_ops.reset_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || field_desc.container_ops.storage == reflected_container_storage_e::fixed_array || field_desc.container_ops.remove_index_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || (field_desc.container_ops.element_value_type != reflected_value_type_e::invalid && field_desc.container_ops.element_value_type != reflected_value_type_e::container));
			SFG_ASSERT(field_desc.type != reflected_value_type_e::container || field_desc.container_ops.element_value_type != reflected_value_type_e::object || field_desc.container_ops.element_sub_type_id != 0);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::bitmask || field_desc.size == sizeof(u8) || field_desc.size == sizeof(u16) || field_desc.size == sizeof(u32) || field_desc.size == sizeof(u64));
			SFG_ASSERT(field_desc.type != reflected_value_type_e::bitmask || descriptor.bitmask_opts.get_option_count_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::bitmask || descriptor.bitmask_opts.get_option_fn != nullptr);
			SFG_ASSERT(field_desc.type != reflected_value_type_e::bitmask || descriptor.bitmask_opts.build_title_fn != nullptr);

			field.name			   = text_allocator.allocate(field_desc.name);
			field.field_identifier = field_desc.field_identifier == 0 ? TO_SID(field.name) : field_desc.field_identifier;

			if (field_desc.tooltip != nullptr)
				field.tooltip = text_allocator.allocate(field_desc.tooltip);

			if (field_desc.display_name != nullptr)
				field.display_name = text_allocator.allocate(field_desc.display_name);

			field.value_type	 = field_desc.type;
			field.sub_type_id	 = field_desc.sub_type_id;
			field.filter_type_id = field_desc.filter_type_id;
			field.flags			 = field_desc.flags;
			field.offset		 = field_desc.offset;
			field.size			 = field_desc.size;

			field.ui_definition		= field_desc.ui_definition;
			field.min_clamp			= field_desc.min_clamp;
			field.max_clamp			= field_desc.max_clamp;
			field.clamp_granularity = field_desc.clamp_granularity;
			field.container_ops		= field_desc.container_ops;

			fields.push_back(field);
		}

		type.fields.end = index_base + static_cast<u32>(fields.size());
		_type_indices.emplace(type.type_id, index_base + static_cast<u32>(types.size()));
		types.push_back(type);
	}
}
