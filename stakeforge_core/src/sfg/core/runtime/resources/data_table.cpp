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

#include "core/runtime/resources/data_table.hpp"

#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"

namespace sfg
{
	const data_table_entry_runtime_t* data_table_runtime_t::find_entry(sid_t key_hash) const
	{
		if (entry_count == 0)
			return nullptr;

		SFG_ASSERT(entries != nullptr);

		const data_table_entry_runtime_t* begin = entries;
		const data_table_entry_runtime_t* end	= entries + entry_count;
		const data_table_entry_runtime_t* it	= std::lower_bound(begin, end, key_hash, [](const data_table_entry_runtime_t& entry, sid_t hash) { return entry.key_hash < hash; });

		if (it == end || it->key_hash != key_hash)
			return nullptr;

		return it;
	}

	bool data_table_runtime_t::try_get_string(sid_t key_hash, const char*& out_text, u32* out_length) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::string)
			return false;

		const u32 offset = static_cast<u32>(entry->data_a & 0xFFFFFFFFull);
		const u32 length = static_cast<u32>(entry->data_a >> 32u);

		out_text = string_blob != nullptr ? string_blob + offset : "";

		if (out_length != nullptr)
			*out_length = length;

		return true;
	}

	bool data_table_runtime_t::try_get_int(sid_t key_hash, i32& out_value) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::int32)
			return false;

		const u32 bits = static_cast<u32>(entry->data_a & 0xFFFFFFFFull);
		SFG_MEMCPY(&out_value, &bits, sizeof(i32));
		return true;
	}

	bool data_table_runtime_t::try_get_float(sid_t key_hash, f32& out_value) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::float32)
			return false;

		const u32 bits = static_cast<u32>(entry->data_a & 0xFFFFFFFFull);
		SFG_MEMCPY(&out_value, &bits, sizeof(f32));
		return true;
	}

	bool data_table_runtime_t::try_get_bool(sid_t key_hash, bool& out_value) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::boolean)
			return false;

		out_value = entry->data_a != 0;
		return true;
	}

	bool data_table_runtime_t::try_get_color(sid_t key_hash, vec4f_t& out_value) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::color)
			return false;

		f32 xy[2] = {};
		f32 zw[2] = {};
		SFG_MEMCPY(xy, &entry->data_a, sizeof(xy));
		SFG_MEMCPY(zw, &entry->data_b, sizeof(zw));
		out_value = {xy[0], xy[1], zw[0], zw[1]};
		return true;
	}

	bool data_table_runtime_t::try_get_vec2(sid_t key_hash, vec2f_t& out_value) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::vec2)
			return false;

		SFG_MEMCPY(&out_value, &entry->data_a, sizeof(vec2f_t));
		return true;
	}

	bool data_table_runtime_t::try_get_vec4(sid_t key_hash, vec4f_t& out_value) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::vec4)
			return false;

		f32 xy[2] = {};
		f32 zw[2] = {};
		SFG_MEMCPY(xy, &entry->data_a, sizeof(xy));
		SFG_MEMCPY(zw, &entry->data_b, sizeof(zw));
		out_value = {xy[0], xy[1], zw[0], zw[1]};
		return true;
	}

	bool data_table_runtime_t::try_get_resource(sid_t key_hash, resource_handle_t& out_handle, resource_type_e* out_type) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::resource)
			return false;

		out_handle = entry->data_a;

		if (out_type != nullptr)
			*out_type = entry->resource_type;

		return true;
	}

	bool data_table_runtime_t::try_get_resource(sid_t key_hash, resource_type_e expected_type, resource_handle_t& out_handle) const
	{
		const data_table_entry_runtime_t* entry = find_entry(key_hash);

		if (entry == nullptr || entry->type != data_table_value_type_e::resource)
			return false;

		if (entry->resource_type != expected_type)
			return false;

		out_handle = entry->data_a;
		return true;
	}

	bool data_table_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read data table resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};
		stream.open(file_stream.get_raw(), file_stream.get_size());

		u32 entry_count		 = 0;
		u32 string_blob_size = 0;
		stream >> entry_count;
		stream >> string_blob_size;

		chunk_allocator_t&	  memory  = ctx.resource_manager.get_memory();
		data_table_runtime_t* runtime = memory.get<data_table_runtime_t>(entry.runtime);
		*runtime					  = {};
		runtime->entry_count		  = entry_count;
		runtime->string_blob_size	  = string_blob_size;

		if (entry_count > 0)
		{
			data_table_entry_runtime_t* entries = nullptr;
			runtime->entries_chunk				= memory.allocate<data_table_entry_runtime_t>(entry_count, entries);
			runtime->entries					= entries;
			stream.read_to_raw(reinterpret_cast<u8*>(entries), sizeof(data_table_entry_runtime_t) * entry_count);
		}

		if (string_blob_size > 0)
		{
			char* string_blob	  = nullptr;
			runtime->string_chunk = memory.allocate<char>(string_blob_size, string_blob);
			runtime->string_blob  = string_blob;
			stream.read_to_raw(reinterpret_cast<u8*>(string_blob), string_blob_size);
		}

		return true;
	}

	void data_table_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	  memory  = ctx.resource_manager.get_memory();
		data_table_runtime_t* runtime = memory.get<data_table_runtime_t>(entry.runtime);

		if (runtime->entry_count > 0)
			memory.free(runtime->entries_chunk);

		if (runtime->string_blob_size > 0)
			memory.free(runtime->string_chunk);

		*runtime = {};
	}

	const resource_type_desc_t data_table_resource_desc = {
		.type				 = resource_type_e::data_table,
		.runtime_size		 = sizeof(data_table_runtime_t),
		.runtime_alignment	 = alignof(data_table_runtime_t),
		.internals_size		 = sizeof(data_table_internals_t),
		.internals_alignment = alignof(data_table_internals_t),
		.wire_magic			 = data_table_loader_t::WIRE_MAGIC,
		.wire_version		 = data_table_loader_t::WIRE_VERSION,
		.load				 = data_table_loader_t::load,
		.unload				 = data_table_loader_t::unload,
	};
}
