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
	/// <summary>
	/// Packed 32-byte key/value record stored sorted by <see cref="key_hash"/> inside a <see cref="data_table_runtime_t"/>.
	/// </summary>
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

	/// <summary>
	/// Runtime key-value lookup table for a loaded <see cref="resource_type_e::data_table"/> asset.
	/// </summary>
	/// <remarks>Entries are sorted by <see cref="sid_t"/> key hash for binary search lookup via the typed <c>try_get_*</c> helpers.</remarks>
	struct SFG_API data_table_runtime_t
	{
		const data_table_entry_runtime_t* entries		   = nullptr;
		const char*						  string_blob	   = nullptr;
		chunk_handle32_t				  entries_chunk	   = {};
		chunk_handle32_t				  string_chunk	   = {};
		u32								  entry_count	   = 0;
		u32								  string_blob_size = 0;

		/// <summary>Finds the raw entry matching <paramref name="key_hash"/>, or returns <c>nullptr</c> if absent.</summary>
		const data_table_entry_runtime_t* find_entry(sid_t key_hash) const;

		/// <summary>Retrieves a null-terminated string value for <paramref name="key_hash"/>, optionally writing its byte length to <paramref name="out_length"/>.</summary>
		bool try_get_string(sid_t key_hash, const char*& out_text, u32* out_length = nullptr) const;

		/// <summary>Retrieves a 32-bit signed integer value for <paramref name="key_hash"/>.</summary>
		bool try_get_int(sid_t key_hash, i32& out_value) const;

		/// <summary>Retrieves a 32-bit floating-point value for <paramref name="key_hash"/>.</summary>
		bool try_get_float(sid_t key_hash, f32& out_value) const;

		/// <summary>Retrieves a boolean value for <paramref name="key_hash"/>.</summary>
		bool try_get_bool(sid_t key_hash, bool& out_value) const;

		/// <summary>Retrieves an RGBA color value for <paramref name="key_hash"/>.</summary>
		bool try_get_color(sid_t key_hash, vec4f_t& out_value) const;

		/// <summary>Retrieves a <see cref="vec2f_t"/> value for <paramref name="key_hash"/>.</summary>
		bool try_get_vec2(sid_t key_hash, vec2f_t& out_value) const;

		/// <summary>Retrieves a <see cref="vec4f_t"/> value for <paramref name="key_hash"/>.</summary>
		bool try_get_vec4(sid_t key_hash, vec4f_t& out_value) const;

		/// <summary>Retrieves a resource handle (and optionally its <see cref="resource_type_e"/>) for <paramref name="key_hash"/>.</summary>
		bool try_get_resource(sid_t key_hash, resource_handle_t& out_handle, resource_type_e* out_type = nullptr) const;

		/// <summary>Retrieves a resource handle for <paramref name="key_hash"/> only if its stored type matches <paramref name="expected_type"/>.</summary>
		bool try_get_resource(sid_t key_hash, resource_type_e expected_type, resource_handle_t& out_handle) const;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for data table resources.
	/// </summary>
	struct data_table_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::data_table"/> assets.
	/// </summary>
	class SFG_API data_table_loader_t final
	{
	public:
		data_table_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('D', 'T', 'B', 'L');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads cooked data table entries and string blob from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases entry and string-blob memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for data table resources.</summary>
	extern SFG_API const resource_type_desc_t data_table_resource_desc;
}
