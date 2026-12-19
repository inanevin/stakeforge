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

#include "core/data/fixed_vector.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/resources/vertex.hpp"

namespace sfg
{
	struct world_debug_draw_config_t;

	/// <summary>
	/// [Engine Internal] Bitmask flags controlling how a debug billboard texture is sampled and depth-tested.
	/// </summary>
	enum world_debug_texture_flags_e : u32
	{
		world_debug_texture_flag_none		   = 0,
		world_debug_texture_flag_depth_tested  = 1 << 0,
		world_debug_texture_flag_linear_sample = 1 << 1,
	};

	/// <summary>
	/// [Engine Internal] Render-thread entry for a single world-anchored debug billboard texture.
	/// </summary>
	struct world_debug_texture_t
	{
		vec4f_t					 color		   = vec4f_t::zero;
		vec3f_t					 position	   = vec3f_t::zero;
		render_resource_handle_t texture	   = {};
		vec2f_t					 size_px	   = vec2f_t::zero;
		vec2f_t					 screen_offset = vec2f_t::zero;
		u32						 flags		   = world_debug_texture_flag_none;
	};

	/// <summary>
	/// [Engine Internal] Render-thread snapshot of all debug lines, triangles, text, and billboard textures for a frame.
	/// </summary>
	struct world_debug_render_snapshot_t
	{
		fixed_vector_t<vertex_debug_line_t>		line_vertices	  = {};
		fixed_vector_t<primitive_index>			line_indices	  = {};
		fixed_vector_t<vertex_debug_triangle_t> triangle_vertices = {};
		fixed_vector_t<primitive_index>			triangle_indices  = {};
		fixed_vector_t<vertex_debug_text_t>		text_vertices	  = {};
		fixed_vector_t<primitive_index>			text_indices	  = {};
		fixed_vector_t<world_debug_texture_t>	textures		  = {};

		/// <summary>[Engine Internal] Allocates snapshot buffers according to <paramref name="config"/>.</summary>
		void init(const world_debug_draw_config_t& config);

		/// <summary>[Engine Internal] Releases all snapshot buffers.</summary>
		void uninit();
	};
}
