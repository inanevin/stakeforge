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

#include "core/common/type_id.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/math/aabb.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec3f.hpp"
#include "core/runtime/resources/resource_handle.hpp"

namespace sfg
{
	/// <summary>Sentinel joint index indicating a root joint with no parent (or an unassigned joint reference).</summary>
	static inline constexpr u32 SKELETON_JOINT_NO_PARENT = UINT32_MAX;

	/// <summary>
	/// Authored joint definition inside a <see cref="skeleton_def_t"/>.
	/// </summary>
	struct skeleton_joint_def_t
	{
		mat4x3_t local		  = mat4x3_t::identity;
		mat4x3_t inverse_bind = mat4x3_t::identity;
		string_t name		  = {};
		sid_t	 name_hash	  = NULL_SID;
		u32		 parent_index = SKELETON_JOINT_NO_PARENT;
	};

	/// <summary>
	/// Authored attachment socket definition anchored to a skeleton joint.
	/// </summary>
	struct SFG_API skeleton_slot_def_t
	{
		resource_handle_t preview_mesh	   = NULL_RESOURCE_HANDLE;
		char			  slot_name[128]   = {};
		u32				  slot_joint_index = SKELETON_JOINT_NO_PARENT;
		vec3f_t			  local_position   = vec3f_t::zero;
		quat_t			  local_rotation   = quat_t::identity;
		vec3f_t			  preview_scale	   = vec3f_t::one;
	};

	/// <summary>
	/// Authored named list of joint indices baked into a <see cref="skeleton_mask_t"/> bitmask.
	/// </summary>
	struct SFG_API skeleton_mask_def_t
	{
		vector_t<u32> joint_indices = {};
		char		  name[256]		= {};
	};

	/// <summary>
	/// Authored skeleton hierarchy definition cooked into a <see cref="skeleton_runtime_t"/>.
	/// </summary>
	struct SFG_API skeleton_def_t
	{
		vector_t<skeleton_joint_def_t> joints			  = {};
		vector_t<u32>				   evaluation_order	  = {};
		vector_t<skeleton_slot_def_t>  slots			  = {};
		vector_t<skeleton_mask_def_t>  masks			  = {};
		string_t					   name				  = {};
		mat4x3_t					   skinning_transform = mat4x3_t::identity;
		aabb_t						   local_bounds		  = {};
		resource_handle_t			   preview_mesh		  = NULL_RESOURCE_HANDLE;
		resource_handle_t			   preview_animation  = NULL_RESOURCE_HANDLE;
		u32							   root_joint_index	  = UINT32_MAX;
		u32							   motion_joint_index = SKELETON_JOINT_NO_PARENT;

		/// <summary>Computes a parent-before-child topological <see cref="evaluation_order"/> for all joints.</summary>
		/// <remarks>Requires an initialized frame allocator on the calling thread.</remarks>
		/// <returns><c>true</c> if the hierarchy is acyclic and a valid order was built.</returns>
		bool build_evaluation_order();

		/// <summary>Validates that <see cref="evaluation_order"/> visits every joint exactly once after its parent.</summary>
		/// <remarks>Requires an initialized frame allocator on the calling thread.</remarks>
		bool is_evaluation_order_valid() const;
	};

	SFG_DEFINE_TYPE_ID(skeleton_joint_def_t);
	SFG_DEFINE_TYPE_ID(skeleton_slot_def_t);
	SFG_DEFINE_TYPE_ID(skeleton_mask_def_t);
	SFG_DEFINE_TYPE_ID(skeleton_def_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="skeleton_joint_def_t"/>.</summary>
	struct skeleton_joint_def_reflection_t
	{
		skeleton_joint_def_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="skeleton_slot_def_t"/>.</summary>
	struct skeleton_slot_def_reflection_t
	{
		skeleton_slot_def_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="skeleton_mask_def_t"/>.</summary>
	struct skeleton_mask_def_reflection_t
	{
		skeleton_mask_def_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="skeleton_def_t"/>.</summary>
	struct skeleton_def_reflection_t
	{
		skeleton_def_reflection_t();
	};

}
