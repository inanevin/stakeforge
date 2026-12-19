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

#include "vertex_inputs.hpp"
#include "shader_description.hpp"
#include "core/runtime/resources/vertex.hpp"

namespace sfg
{
	namespace
	{
		vertex_input_t make_input(const char* name, size_t offset, size_t size, format_e format, u8 index = 0, u8 location = 0)
		{
			vertex_input_t input = {};
			input.set_name(name);
			input.offset   = offset;
			input.size	   = size;
			input.format   = format;
			input.index	   = index;
			input.location = location;
			return input;
		}
	}

	void vertex_inputs_t::get_pos_normal_tangent_uv(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", offsetof(vertex_static_gpu_t, pos), sizeof(vec3f_t), format_e::r32g32b32_sfloat));
		out_desc.add_input(make_input("NORMAL", offsetof(vertex_static_gpu_t, normal), sizeof(u32), format_e::r10g10b10a2_unorm));
		out_desc.add_input(make_input("TANGENT", offsetof(vertex_static_gpu_t, tangent), sizeof(u32), format_e::r10g10b10a2_unorm));
		out_desc.add_input(make_input("TEXCOORD", offsetof(vertex_static_gpu_t, uv), sizeof(vec2f_t), format_e::r32g32_sfloat));
	}

	void vertex_inputs_t::get_pos_normal_tangent_uv_skinned(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", offsetof(vertex_skinned_gpu_t, pos), sizeof(vec3f_t), format_e::r32g32b32_sfloat));
		out_desc.add_input(make_input("NORMAL", offsetof(vertex_skinned_gpu_t, normal), sizeof(u32), format_e::r10g10b10a2_unorm));
		out_desc.add_input(make_input("TANGENT", offsetof(vertex_skinned_gpu_t, tangent), sizeof(u32), format_e::r10g10b10a2_unorm));
		out_desc.add_input(make_input("TEXCOORD", offsetof(vertex_skinned_gpu_t, uv), sizeof(vec2f_t), format_e::r32g32_sfloat));
		out_desc.add_input(make_input("BLENDWEIGHT", offsetof(vertex_skinned_gpu_t, bone_weights), sizeof(vec4f_t), format_e::r32g32b32a32_sfloat));
		out_desc.add_input(make_input("BLENDINDICES", offsetof(vertex_skinned_gpu_t, bone_indices), sizeof(vec4u_t), format_e::r32g32b32a32_uint));
	}

	void vertex_inputs_t::get_depth(shader_desc_t& out_desc, bool skinned, bool alpha_cutoff)
	{
		out_desc.add_input(make_input("POSITION", 0, sizeof(f32) * 3, format_e::r32g32b32_sfloat));
		size_t offset = sizeof(f32) * 3;

		if (alpha_cutoff)
		{
			out_desc.add_input(make_input("TEXCOORD", offset, sizeof(f32) * 2, format_e::r32g32_sfloat));
			offset += sizeof(f32) * 2;
		}

		if (skinned)
		{
			out_desc.add_input(make_input("BLENDWEIGHT", offset, sizeof(f32) * 4, format_e::r32g32b32a32_sfloat));
			out_desc.add_input(make_input("BLENDINDICES", offset + sizeof(f32) * 4, sizeof(u32) * 4, format_e::r32g32b32a32_uint));
		}
	}

	void vertex_inputs_t::get_line_3d(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", sizeof(f32) * 4, sizeof(f32) * 3, format_e::r32g32b32_sfloat));
		out_desc.add_input(make_input("POSITION", sizeof(f32) * 7, sizeof(f32) * 3, format_e::r32g32b32_sfloat, 1));
		out_desc.add_input(make_input("COLOR", 0, sizeof(f32) * 4, format_e::r32g32b32a32_sfloat));
		out_desc.add_input(make_input("TEXCOORD", sizeof(f32) * 10, sizeof(f32), format_e::r32_sfloat));
		out_desc.add_input(make_input("TEXCOORD", sizeof(f32) * 11, sizeof(f32), format_e::r32_sfloat, 1));
	}

	void vertex_inputs_t::get_debug_text(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", sizeof(f32) * 4, sizeof(f32) * 3, format_e::r32g32b32_sfloat));
		out_desc.add_input(make_input("POSITION", sizeof(f32) * 7, sizeof(f32) * 2, format_e::r32g32_sfloat, 1));
		out_desc.add_input(make_input("TEXCOORD", sizeof(f32) * 9, sizeof(f32) * 2, format_e::r32g32_sfloat));
		out_desc.add_input(make_input("COLOR", 0, sizeof(f32) * 4, format_e::r32g32b32a32_sfloat));
		out_desc.add_input(make_input("TEXCOORD", sizeof(f32) * 11, sizeof(f32), format_e::r32_sfloat, 1));
	}

	void vertex_inputs_t::get_debug_triangle(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", offsetof(vertex_debug_triangle_t, position), sizeof(vec3f_t), format_e::r32g32b32_sfloat));
		out_desc.add_input(make_input("COLOR", offsetof(vertex_debug_triangle_t, color), sizeof(vec4f_t), format_e::r32g32b32a32_sfloat));
		out_desc.add_input(make_input("TEXCOORD", offsetof(vertex_debug_triangle_t, depth_mode), sizeof(f32), format_e::r32_sfloat));
	}

	void vertex_inputs_t::get_pos_color(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", 0, sizeof(f32) * 3, format_e::r32g32b32_sfloat));
		out_desc.add_input(make_input("COLOR", sizeof(f32) * 3, sizeof(f32) * 4, format_e::r32g32b32a32_sfloat));
	}

	void vertex_inputs_t::get_editor_ui(shader_desc_t& out_desc)
	{
		out_desc.add_input(make_input("POSITION", 0, sizeof(f32) * 2, format_e::r32g32_sfloat));
		out_desc.add_input(make_input("TEXCOORD", sizeof(f32) * 2, sizeof(f32) * 2, format_e::r32g32_sfloat));
		out_desc.add_input(make_input("COLOR", sizeof(f32) * 4, sizeof(f32) * 4, format_e::r32g32b32a32_sfloat));
		out_desc.add_input(make_input("TEXCOORD", sizeof(f32) * 8, sizeof(u32), format_e::r32_uint, 1));
	}
}
