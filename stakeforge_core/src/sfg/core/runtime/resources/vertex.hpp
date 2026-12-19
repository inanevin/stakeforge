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

#include "core/common/type_id.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/math/vec4u.hpp"

namespace sfg
{
	/// <summary>
	/// Unpacked CPU static mesh vertex used in <see cref="primitive_static_def_t"/> prior to cooking (48 bytes).
	/// </summary>
	struct vertex_static_t
	{
		vec3f_t pos	   = vec3f_t::zero;
		vec3f_t normal = vec3f_t::zero;

		/// <summary>Tangent direction in <c>xyz</c> and bitangent handedness sign (<c>+1</c> or <c>-1</c>) in <c>w</c>.</summary>
		vec4f_t tangent = vec4f_t::zero;

		vec2f_t uv = vec2f_t::zero;
	};

	/// <summary>
	/// Unpacked CPU skinned mesh vertex with up to four bone influences used in <see cref="primitive_skinned_def_t"/> (80 bytes).
	/// </summary>
	struct vertex_skinned_t
	{
		vec3f_t pos	   = vec3f_t::zero;
		vec3f_t normal = vec3f_t::zero;

		/// <summary>Tangent direction in <c>xyz</c> and bitangent handedness sign (<c>+1</c> or <c>-1</c>) in <c>w</c>.</summary>
		vec4f_t tangent = vec4f_t::zero;

		vec2f_t uv			 = vec2f_t::zero;
		vec4f_t bone_weights = vec4f_t::zero;
		vec4u_t bone_indices = vec4u_t::zero;
	};

	/// <summary>
	/// Packed GPU static mesh vertex with quantized normal and tangent (28 bytes).
	/// </summary>
	struct vertex_static_gpu_t
	{
		vec3f_t pos		= vec3f_t::zero;
		u32		normal	= 0;
		u32		tangent = 0;
		vec2f_t uv		= vec2f_t::zero;
	};

	/// <summary>
	/// Packed GPU skinned mesh vertex with quantized normal/tangent and four bone influences (60 bytes).
	/// </summary>
	struct vertex_skinned_gpu_t
	{
		vec3f_t pos			 = vec3f_t::zero;
		u32		normal		 = 0;
		u32		tangent		 = 0;
		vec2f_t uv			 = vec2f_t::zero;
		vec4f_t bone_weights = vec4f_t::zero;
		vec4u_t bone_indices = vec4u_t::zero;
	};

	static_assert(sizeof(vertex_static_t) == 48);
	static_assert(sizeof(vertex_skinned_t) == 80);
	static_assert(sizeof(vertex_static_gpu_t) == 28);
	static_assert(sizeof(vertex_skinned_gpu_t) == 60);

	/// <summary>
	/// Position-only GPU vertex stream used by opaque depth and shadow passes (12 bytes).
	/// </summary>
	struct vertex_depth_t
	{
		vec3f_t pos = vec3f_t::zero;
	};

	/// <summary>
	/// Position + UV GPU vertex stream used by alpha-tested depth and shadow passes (20 bytes).
	/// </summary>
	struct vertex_depth_alpha_t
	{
		vec3f_t pos = vec3f_t::zero;
		vec2f_t uv	= vec2f_t::zero;
	};

	/// <summary>
	/// Skinned position-only GPU vertex stream used by opaque skinned depth and shadow passes (44 bytes).
	/// </summary>
	struct vertex_depth_skinned_t
	{
		vec3f_t pos			 = vec3f_t::zero;
		vec4f_t bone_weights = vec4f_t::zero;
		vec4u_t bone_indices = vec4u_t::zero;
	};

	/// <summary>
	/// Skinned position + UV GPU vertex stream used by alpha-tested skinned depth and shadow passes (52 bytes).
	/// </summary>
	struct vertex_depth_alpha_skinned_t
	{
		vec3f_t pos			 = vec3f_t::zero;
		vec2f_t uv			 = vec2f_t::zero;
		vec4f_t bone_weights = vec4f_t::zero;
		vec4u_t bone_indices = vec4u_t::zero;
	};

	static_assert(sizeof(vertex_depth_t) == 12);
	static_assert(sizeof(vertex_depth_alpha_t) == 20);
	static_assert(sizeof(vertex_depth_skinned_t) == 44);
	static_assert(sizeof(vertex_depth_alpha_skinned_t) == 52);

	SFG_DEFINE_TYPE_ID(vertex_static_t);
	SFG_DEFINE_TYPE_ID(vertex_skinned_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="vertex_static_t"/>.</summary>
	struct vertex_static_reflection_t
	{
		vertex_static_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="vertex_skinned_t"/>.</summary>
	struct vertex_skinned_reflection_t
	{
		vertex_skinned_reflection_t();
	};

	/// <summary>
	/// [Engine Internal] GPU vertex layout for screen-space extruded debug lines.
	/// </summary>
	struct vertex_debug_line_t
	{
		vec4f_t color				= vec4f_t::zero;
		vec3f_t position			= vec3f_t::zero;
		vec3f_t other_position		= vec3f_t::zero;
		f32		corner				= 0.0f;
		f32		signed_thickness_px = 1.0f;
	};

	/// <summary>
	/// [Engine Internal] GPU vertex layout for filled 3D debug triangles.
	/// </summary>
	struct vertex_debug_triangle_t
	{
		vec3f_t position   = vec3f_t::zero;
		vec4f_t color	   = vec4f_t::zero;
		f32		depth_mode = 0.0f;
	};

	/// <summary>
	/// [Engine Internal] GPU vertex layout for 2D/3D debug text glyph quads.
	/// </summary>
	struct vertex_debug_text_t
	{
		vec4f_t color  = vec4f_t::zero;
		vec3f_t anchor = vec3f_t::zero;
		vec2f_t offset = vec2f_t::zero;
		vec2f_t uv	   = vec2f_t::zero;
		f32		mode   = 0.0f;
	};
}
