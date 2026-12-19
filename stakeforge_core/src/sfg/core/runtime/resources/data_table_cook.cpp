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

#include "core/runtime/resources/data_table_cook.hpp"

#include "core/runtime/resources/data_table.hpp"
#include "core/runtime/resources/data_table_def.hpp"
#include "core/common/hashing.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"

namespace sfg
{
	bool data_table_cooker_t::cook_from_def(const data_table_def_t& def, resource_header_t& out_header, ostream_t& stream)
	{
		vector_t<data_table_entry_runtime_t> cooked_entries = {};
		cooked_entries.reserve(def.entries.size());

		vector_t<resource_dependency_t> dependencies = {};
		vector_t<char>					string_blob	 = {};

		for (size_t i = 0; i < def.entries.size(); ++i)
		{
			const data_table_entry_def_t& entry = def.entries[i];

			if (entry.type == data_table_value_type_e::invalid)
			{
				SFG_ERR("data table entry {0} has invalid value type", i);
				return false;
			}

			if (entry.key.empty())
			{
				SFG_ERR("data table entry {0} has empty key", i);
				return false;
			}

			const sid_t key_hash = hashing_t::to_sid(entry.key);

			for (const data_table_entry_runtime_t& existing : cooked_entries)
			{
				if (existing.key_hash == key_hash)
				{
					SFG_ERR("data table entry key hash is duplicated: {0}", entry.key.c_str());
					return false;
				}
			}

			data_table_entry_runtime_t runtime_entry = {};
			runtime_entry.key_hash					 = key_hash;
			runtime_entry.type						 = entry.type;

			switch (entry.type)
			{
			case data_table_value_type_e::string: {
				const u32 offset = static_cast<u32>(string_blob.size());
				const u32 length = static_cast<u32>(entry.string_value.size());

				string_blob.resize(static_cast<size_t>(offset) + static_cast<size_t>(length) + 1);

				if (length > 0)
					SFG_MEMCPY(string_blob.data() + offset, entry.string_value.data(), length);

				string_blob[static_cast<size_t>(offset) + static_cast<size_t>(length)] = '\0';
				runtime_entry.data_a												   = static_cast<u64>(offset) | (static_cast<u64>(length) << 32u);
				break;
			}
			case data_table_value_type_e::int32: {
				u32 bits = 0;
				SFG_MEMCPY(&bits, &entry.int_value, sizeof(i32));
				runtime_entry.data_a = bits;
				break;
			}
			case data_table_value_type_e::float32: {
				u32 bits = 0;
				SFG_MEMCPY(&bits, &entry.float_value, sizeof(f32));
				runtime_entry.data_a = bits;
				break;
			}
			case data_table_value_type_e::boolean:
				runtime_entry.data_a = entry.bool_value ? 1ull : 0ull;
				break;
			case data_table_value_type_e::vec2:
				SFG_MEMCPY(&runtime_entry.data_a, &entry.vec2_value, sizeof(vec2f_t));
				break;
			case data_table_value_type_e::color:
			case data_table_value_type_e::vec4: {
				const f32 xy[2] = {entry.vec4_value.x, entry.vec4_value.y};
				const f32 zw[2] = {entry.vec4_value.z, entry.vec4_value.w};
				SFG_MEMCPY(&runtime_entry.data_a, xy, sizeof(xy));
				SFG_MEMCPY(&runtime_entry.data_b, zw, sizeof(zw));
				break;
			}
			case data_table_value_type_e::resource: {
				if (entry.resource_handle != NULL_RESOURCE_HANDLE && entry.resource_type == resource_type_e::invalid)
				{
					SFG_ERR("data table resource entry '{0}' has invalid resource type", entry.key.c_str());
					return false;
				}

				runtime_entry.data_a		= entry.resource_handle;
				runtime_entry.resource_type = entry.resource_type;

				if (entry.resource_handle != NULL_RESOURCE_HANDLE)
				{
					const auto it = std::find_if(dependencies.begin(), dependencies.end(), [&](const resource_dependency_t& dep) { return dep.handle == entry.resource_handle && dep.type == entry.resource_type; });

					if (it == dependencies.end())
					{
						dependencies.push_back({
							.handle = entry.resource_handle,
							.type	= entry.resource_type,
						});
					}
				}

				break;
			}
			default:
				return false;
			}

			cooked_entries.push_back(runtime_entry);
		}

		std::sort(cooked_entries.begin(), cooked_entries.end(), [](const data_table_entry_runtime_t& left, const data_table_entry_runtime_t& right) { return left.key_hash < right.key_hash; });

		out_header = {
			.type			  = resource_type_e::data_table,
			.magic			  = data_table_loader_t::WIRE_MAGIC,
			.version		  = data_table_loader_t::WIRE_VERSION,
			.dependency_count = static_cast<u32>(dependencies.size()),
		};

		for (const resource_dependency_t& dependency : dependencies)
			stream << dependency;

		const u32 entry_count	   = static_cast<u32>(cooked_entries.size());
		const u32 string_blob_size = static_cast<u32>(string_blob.size());
		stream << entry_count;
		stream << string_blob_size;

		if (entry_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(cooked_entries.data()), sizeof(data_table_entry_runtime_t) * entry_count);

		if (string_blob_size > 0)
			stream.write_raw(reinterpret_cast<const u8*>(string_blob.data()), string_blob_size);

		return true;
	}
}
