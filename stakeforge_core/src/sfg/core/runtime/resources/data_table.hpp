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

#include "core/common/sfg_exports.hpp"

#include "core/memory/chunk_handle.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/data_table_def.hpp"

namespace sfg
{
	struct data_table_entry_runtime_t
	{
		sid_t					key_hash	  = NULL_SID;
		u64						data_a		  = 0;
		u64						data_b		  = 0;
		data_table_value_type_e type		  = data_table_value_type_e::invalid;
		resource_type_e			resource_type = resource_type_e::invalid;
		u16						padding		  = 0;
	};

	static_assert(sizeof(data_table_entry_runtime_t) == 32);

	struct SFG_API data_table_runtime_t
	{
		const data_table_entry_runtime_t* entries		   = nullptr;
		const char*						  string_blob	   = nullptr;
		chunk_handle32_t				  entries_chunk	   = {};
		chunk_handle32_t				  string_chunk	   = {};
		u32								  entry_count	   = 0;
		u32								  string_blob_size = 0;

		const data_table_entry_runtime_t* find_entry(sid_t key_hash) const;
		bool							  try_get_string(sid_t key_hash, const char*& out_text, u32* out_length = nullptr) const;
		bool							  try_get_int(sid_t key_hash, i32& out_value) const;
		bool							  try_get_float(sid_t key_hash, f32& out_value) const;
		bool							  try_get_bool(sid_t key_hash, bool& out_value) const;
		bool							  try_get_color(sid_t key_hash, vec4f_t& out_value) const;
		bool							  try_get_vec2(sid_t key_hash, vec2f_t& out_value) const;
		bool							  try_get_vec4(sid_t key_hash, vec4f_t& out_value) const;
		bool							  try_get_resource(sid_t key_hash, resource_handle_t& out_handle, resource_type_e* out_type = nullptr) const;
		bool							  try_get_resource(sid_t key_hash, resource_type_e expected_type, resource_handle_t& out_handle) const;
	};

	struct data_table_internals_t
	{
		u32 reserved = 0;
	};

	class SFG_API data_table_loader_t final
	{
	public:
		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('D', 'T', 'B', 'L');
		static constexpr u32 WIRE_VERSION = 0;

		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	extern SFG_API const resource_type_desc_t data_table_resource_desc;
}
