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
#include "core/runtime/resources/skeleton_def.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::skeleton"/> assets.
	/// </summary>
	class SFG_API skeleton_loader_t final
	{
	public:
		skeleton_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('S', 'K', 'E', 'L');
		static constexpr u32 WIRE_VERSION = 1;

		/// <summary>[Engine Internal] Loads cooked skeleton joints, evaluation order, masks, and slots from <paramref name="rfs"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases all skeleton memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// Joint metadata for name lookups and debugging.
	/// </summary>
	struct skeleton_joint_runtime_t
	{
		sid_t			 name_hash = NULL_SID;
		chunk_handle32_t name	   = {};
	};

	/// <summary>
	/// Runtime attachment socket anchored to a joint with a local position and rotation offset.
	/// </summary>
	struct skeleton_slot_runtime_t
	{
		sid_t			 slot_name_hash	  = NULL_SID;
		chunk_handle32_t debug_name		  = {};
		quat_t			 local_rotation	  = quat_t::identity;
		vec3f_t			 local_position	  = vec3f_t::zero;
		u32				 slot_joint_index = SKELETON_JOINT_NO_PARENT;
	};

	/// <summary>
	/// Runtime named joint-filter mask inside a <see cref="skeleton_runtime_t"/>.
	/// </summary>
	struct skeleton_mask_runtime_t
	{
		skeleton_mask_t value	  = {};
		sid_t			name_hash = NULL_SID;
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::skeleton"/> asset containing joints, topological evaluation order, masks, and attachment slots.
	/// </summary>
	struct skeleton_runtime_t
	{
		chunk_handle32_t masks				   = {};
		chunk_handle32_t joints				   = {};
		chunk_handle32_t evaluation_order	   = {};
		chunk_handle32_t slots				   = {};
		chunk_handle32_t parent_indices		   = {};
		chunk_handle32_t inverse_bind_matrices = {};
		chunk_handle32_t bind_global_pose	   = {};
		chunk_handle32_t bind_local_pose	   = {};
		mat4x3_t		 skinning_transform	   = mat4x3_t::identity;
		aabb_t			 local_bounds		   = {};
		u32				 root_joint_index	   = SKELETON_JOINT_NO_PARENT;

		/// <summary>Optional joint index used for root-motion extraction, or <see cref="SKELETON_JOINT_NO_PARENT"/> if unset.</summary>
		u32		motion_joint_index		  = SKELETON_JOINT_NO_PARENT;
		vec2f_t motion_reference_position = vec2f_t::zero;

		u32 joint_count = 0;
		u32 mask_count	= 0;
		u32 slot_count	= 0;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for skeleton resources.
	/// </summary>
	struct skeleton_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for skeleton resources.</summary>
	extern SFG_API const resource_type_desc_t skeleton_resource_desc;
}
