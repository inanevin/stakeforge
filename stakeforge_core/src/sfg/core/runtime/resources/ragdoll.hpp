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
#include "core/runtime/resources/ragdoll_def.hpp"

namespace sfg
{
	/// <summary>Runtime ragdoll body/joint part layout (identical to <see cref="ragdoll_part_def_t"/>).</summary>
	using ragdoll_part_runtime_t = ragdoll_part_def_t;

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::ragdoll"/> asset storing its rigid-body capsule parts and simulation defaults.
	/// </summary>
	struct ragdoll_runtime_t
	{
		chunk_handle32_t  parts				= {};
		resource_handle_t target_skeleton	= NULL_RESOURCE_HANDLE;
		resource_handle_t physical_material = NULL_RESOURCE_HANDLE;
		f32				  gravity_factor	= 1.0f;
		f32				  linear_damping	= 0.05f;
		f32				  angular_damping	= 0.05f;
		u32				  part_count		= 0;
		u8				  allow_sleep		= 1;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for ragdoll resources.
	/// </summary>
	struct ragdoll_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::ragdoll"/> assets.
	/// </summary>
	class SFG_API ragdoll_loader_t final
	{
	public:
		ragdoll_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('R', 'A', 'G', 'D');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads cooked ragdoll part definitions from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases ragdoll part chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for ragdoll resources.</summary>
	extern SFG_API const resource_type_desc_t ragdoll_resource_desc;
}
