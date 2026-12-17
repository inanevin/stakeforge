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

#include "editor/editor_exports.hpp"

#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/math/vec3f.hpp>

namespace sfg
{
	enum class editor_align_reference_e : u8
	{
		anchor,
		min,
		center,
		max,
	};

	struct editor_align_desc_t
	{
		u8						 axis		= 0;
		editor_align_reference_e reference	= editor_align_reference_e::anchor;
		bool					 use_bounds = false;
	};

	struct editor_distribute_desc_t
	{
		u8	 axis		= 0;
		bool use_bounds = false;
	};

	enum class editor_mirror_pivot_e : u8
	{
		selection_center,
		anchor,
		world_origin,
	};

	struct editor_mirror_desc_t
	{
		u8					  axis			  = 0;
		editor_mirror_pivot_e pivot			  = editor_mirror_pivot_e::selection_center;
		bool				  duplicate		  = true;
		bool				  mirror_rotation = true;
	};

	struct editor_randomize_desc_t
	{
		vec3f_t pos_range		  = vec3f_t::zero;
		vec3f_t rot_range_degrees = vec3f_t::zero;
		vec3f_t scale_min		  = vec3f_t::one;
		vec3f_t scale_max		  = vec3f_t::one;
		u32		seed			  = 1;
		bool	uniform_scale	  = true;
		bool	local_space		  = true;
	};

	class SFG_EDITOR_API editor_commands_world_view_t final
	{
	public:
		editor_commands_world_view_t() = delete;

		static bool snap_selection_to_camera(editor_world_handle_t handle);
		static bool align_selection(editor_world_handle_t handle, const editor_align_desc_t& desc);
		static bool distribute_selection(editor_world_handle_t handle, const editor_distribute_desc_t& desc);
		static bool mirror_selection(editor_world_handle_t handle, const editor_mirror_desc_t& desc);
		static bool randomize_selection(editor_world_handle_t handle, const editor_randomize_desc_t& desc);
	};
}
