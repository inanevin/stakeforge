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

namespace sfg
{
	struct shader_desc_t;

	/// <summary>Factory helpers that append standard engine vertex input layouts onto a <see cref="shader_desc_t"/>.</summary>
	class SFG_API vertex_inputs_t
	{
	public:
		/// <summary>Appends static mesh inputs matching <c>vertex_static_gpu_t</c> (position, packed normal, packed tangent, UV).</summary>
		static void get_pos_normal_tangent_uv(shader_desc_t& out_desc);

		/// <summary>Appends skinned mesh inputs matching <c>vertex_skinned_gpu_t</c> (position, packed normal, packed tangent, UV, bone weights, bone indices).</summary>
		static void get_pos_normal_tangent_uv_skinned(shader_desc_t& out_desc);

		/// <summary>Appends depth-pass vertex inputs: position, optional UV when <paramref name="alpha_cutoff"/> is true, and optional bone weights/indices when <paramref name="skinned"/> is true.</summary>
		static void get_depth(shader_desc_t& out_desc, bool skinned, bool alpha_cutoff);

		/// <summary>Appends 3D debug line vertex inputs (start/end positions, RGBA color, and thickness/extra parameters).</summary>
		static void get_line_3d(shader_desc_t& out_desc);

		/// <summary>Appends 3D debug text vertex inputs (world position, quad offset, UV, RGBA color, and style parameter).</summary>
		static void get_debug_text(shader_desc_t& out_desc);

		/// <summary>Appends 3D debug triangle vertex inputs (position, RGBA color, and depth mode).</summary>
		static void get_debug_triangle(shader_desc_t& out_desc);

		/// <summary>Appends position + RGBA color vertex inputs.</summary>
		static void get_pos_color(shader_desc_t& out_desc);

		/// <summary>Appends 2D editor UI vertex inputs (2D position, UV, RGBA color, and texture/mode uint attribute).</summary>
		static void get_editor_ui(shader_desc_t& out_desc);
	};
}
