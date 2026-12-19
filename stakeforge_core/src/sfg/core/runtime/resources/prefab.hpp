// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/runtime/resources/common_resources.hpp"

namespace sfg
{
	/// <summary>
	/// Runtime payload for a loaded prefab resource (entity hierarchy bytes live in <see cref="prefab_internals_t"/>).
	/// </summary>
	struct prefab_runtime_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Stores the cooked binary entity-hierarchy stream backing a loaded prefab resource.
	/// </summary>
	struct prefab_internals_t
	{
		chunk_handle32_t source = {};
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::prefab"/> assets.
	/// </summary>
	class SFG_API prefab_loader_t
	{
	public:
		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('P', 'R', 'F', 'B');
		static constexpr u32 WIRE_VERSION = 7;

		/// <summary>[Engine Internal] Loads a cooked prefab payload from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases memory chunks owned by a loaded prefab resource.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);

	private:
		static bool read_source(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset, chunk_handle32_t& out_source);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for prefab resources.</summary>
	extern SFG_API const resource_type_desc_t prefab_resource_desc;
}
