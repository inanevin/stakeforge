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
	class SFG_API prefab_loader_t final
	{
	public:
		prefab_loader_t() = delete;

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
