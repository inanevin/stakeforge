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

#include "core/math/vec3f.hpp"
#include "core/math/quat.hpp"
#include "core/runtime/resources/common_resources.hpp"

namespace sfg
{
	class istream_t;
	class chunk_allocator_t;

	/// <summary>One template node. The array index plus one is its local ID.</summary>
	struct prefab_entity_t
	{
		const char* name		= nullptr;
		vec3f_t		local_pos	= vec3f_t::zero;
		quat_t		local_rot	= quat_t::identity;
		vec3f_t		local_scale = vec3f_t::one;
		u32			parent		= 0;
	};

	/// <summary>Decoded ECS value and the range of entity fields to patch on spawn. Owner is a zero-based node index.</summary>
	struct prefab_component_t
	{
		sid_t type			  = 0;
		u32	  owner			  = 0;
		u32	  offset		  = 0;
		u32	  size			  = 0;
		u32	  first_reference = 0;
		u32	  reference_count = 0;
	};

	/// <summary>Loaded prefab template shared by all instances of the resource.</summary>
	struct prefab_runtime_t
	{
		const prefab_entity_t*	  entities			= nullptr;
		const prefab_component_t* components		= nullptr;
		const u8*				  data				= nullptr;
		const u32*				  reference_offsets = nullptr;
		u32						  entity_count		= 0;
		u32						  component_count	= 0;
	};

	/// <summary>[Engine Internal] Owns the template arrays, names and component data.</summary>
	struct prefab_internals_t
	{
		chunk_handle32_t entities		   = {};
		chunk_handle32_t components		   = {};
		chunk_handle32_t data			   = {};
		chunk_handle32_t reference_offsets = {};
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::prefab"/> assets.
	/// </summary>
	class SFG_API prefab_loader_t final
	{
	public:
		prefab_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('P', 'R', 'F', 'B');
		static constexpr u32 WIRE_VERSION = 8;

		/// <summary>[Engine Internal] Loads a cooked prefab payload from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases memory chunks owned by a loaded prefab resource.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);

	private:
		static bool decode(istream_t& stream, chunk_allocator_t& memory, prefab_runtime_t& runtime, prefab_internals_t& storage);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for prefab resources.</summary>
	extern SFG_API const resource_type_desc_t prefab_resource_desc;
}
