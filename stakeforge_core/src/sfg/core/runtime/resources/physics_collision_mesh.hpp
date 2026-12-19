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
	/// Runtime triangle-mesh geometry and serialized Jolt mesh-shape bytes for a loaded <see cref="resource_type_e::physics_collision_mesh"/> asset.
	/// </summary>
	struct physics_collision_mesh_runtime_t
	{
		chunk_handle32_t vertices	  = {};
		chunk_handle32_t indices	  = {};
		chunk_handle32_t mesh_shape	  = {};
		u32				 vertex_count = 0;
		u32				 index_count  = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::physics_collision_mesh"/> assets.
	/// </summary>
	class SFG_API physics_collision_mesh_loader_t final
	{
	public:
		physics_collision_mesh_loader_t() = delete;

		static inline constexpr u32 WIRE_MAGIC	 = make_resource_wire_magic('P', 'C', 'M', 'H');
		static inline constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads cooked collision mesh geometry and baked physics shape data from <paramref name="rfs"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Loads cooked collision mesh data from an in-memory <paramref name="stream"/>.</summary>
		static bool runtime_load(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream);

		/// <summary>[Engine Internal] Releases vertex, index, and baked shape chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for physics collision mesh resources.</summary>
	extern SFG_API const resource_type_desc_t physics_collision_mesh_resource_desc;
}
