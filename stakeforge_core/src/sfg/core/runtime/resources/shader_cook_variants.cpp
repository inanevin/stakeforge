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

#include "core/runtime/resources/shader_cook_variants.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/runtime/resources/shader_limits.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/blend_attachments.hpp"
#include "core/gfx/common/vertex_inputs.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"

namespace sfg
{
	namespace
	{
		bool compile_stage(u8 stage_u8, const string_t& source, const vector_t<string_t>& defines, const vector_t<string_t>& include_paths, const char* entry, cook_stage_blob_t& out)
		{
			gfx_backend_t& backend = gfx_backend_t::get();
			span_t<u8>	   blob	   = {};
			span_t<u8>	   dummy   = {};

			if (!backend.compile_shader_vertex_pixel(stage_u8, source, defines, include_paths, entry, blob, false, dummy))
			{
				SFG_ERR("failed to compile shader stage {0} entry {1}", stage_u8, entry);
				return false;
			}

			out.stage = stage_u8;
			out.bytes.resize(blob.size);
			SFG_MEMCPY(out.bytes.data(), blob.data, blob.size);
			delete[] blob.data;
			return true;
		}

		bool add_compile_variant_vs_ps(cook_compile_variant_t& cv, const string_t& source, const vector_t<string_t>& defines, const vector_t<string_t>& include_paths, bool compile_ps = true)
		{
			cv.stages.push_back({});
			if (!compile_stage(static_cast<u8>(shader_stage_e::vertex), source, defines, include_paths, "VSMain", cv.stages.back()))
				return false;

			if (compile_ps)
			{
				cv.stages.push_back({});
				if (!compile_stage(static_cast<u8>(shader_stage_e::fragment), source, defines, include_paths, "PSMain", cv.stages.back()))
					return false;
			}

			return true;
		}

		bool add_compile_variant_compute(cook_compile_variant_t& cv, const string_t& source, const vector_t<string_t>& include_paths)
		{
			gfx_backend_t& backend = gfx_backend_t::get();
			span_t<u8>	   blob	   = {};
			span_t<u8>	   dummy   = {};
			if (!backend.compile_shader_compute(source, include_paths, "CSMain", blob, false, dummy))
			{
				SFG_ERR("failed to compile compute shader entry CSMain");
				return false;
			}

			cook_stage_blob_t& stage = cv.stages.emplace_back();
			stage.stage				 = static_cast<u8>(shader_stage_e::compute);
			stage.bytes.resize(blob.size);
			SFG_MEMCPY(stage.bytes.data(), blob.data, blob.size);
			delete[] blob.data;
			return true;
		}

		void add_attachment(shader_desc_t& desc, format_e format, const color_blend_attachment_t& blend)
		{
			desc.add_attachment({
				.format			  = format,
				.blend_attachment = blend,
			});
		}

		bool cook_shader_with_blend(
			const string_t& source, const vector_t<string_t>& include_paths, const color_blend_attachment_t& blend, u8 depth_flags, bool add_vertex_inputs, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
		{
			out_compiles.push_back({});
			if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
				return false;

			shader_desc_t desc						  = {};
			desc.topo								  = topology_e::triangle_list;
			desc.cull								  = cull_mode_e::back;
			desc.front								  = front_face_e::cw;
			desc.fill								  = fill_mode_e::solid;
			desc.poly_mode							  = polygon_mode_e::fill;
			desc.samples							  = 1;
			desc.depth_stencil_desc.attachment_format = depth_flags == 0 ? format_e::undefined : format_e::d32_sfloat;
			desc.depth_stencil_desc.flags			  = depth_flags;

			if (add_vertex_inputs)
				vertex_inputs_t::get_pos_normal_tangent_uv(desc);

			shader_color_attachment_t att = {
				.format			  = format_e::b8g8r8a8_srgb,
				.blend_attachment = blend,
			};
			desc.add_attachment(att);

			out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
			return true;
		}

		bool add_compile_variant(vector_t<cook_compile_variant_t>& out_compiles, const string_t& source, const vector_t<string_t>& defines, const vector_t<string_t>& include_paths, bool compile_ps)
		{
			out_compiles.push_back({});
			if (!add_compile_variant_vs_ps(out_compiles.back(), source, defines, include_paths, compile_ps))
				return false;
			return true;
		}

		void add_object_pso(vector_t<cook_pso_variant_t>& out_psos, u8 compile_variant_index, u32 variant_flags)
		{
			const bitmask_t<u32> flags = variant_flags;
			shader_desc_t		 desc  = {};
			desc.topo				   = topology_e::triangle_list;
			desc.cull				   = flags.is_set(shader_variant_flags_double_sided) ? cull_mode_e::none : cull_mode_e::back;
			desc.front				   = front_face_e::ccw;
			desc.fill				   = flags.is_set(shader_variant_flags_wireframe) ? fill_mode_e::wireframe : fill_mode_e::solid;
			desc.poly_mode			   = polygon_mode_e::fill;
			desc.samples			   = 1;

			if (flags.is_set(shader_variant_flags_selection_outline))
			{
				add_attachment(desc, format_e::r8g8b8a8_unorm, blend_attachments_t::get_none());
			}
			else if (flags.is_set(shader_variant_flags_id_write))
			{
				add_attachment(desc, format_e::r32_uint, blend_attachments_t::get_none());
			}
			else if (flags.is_set(shader_variant_flags_gbuffer))
			{
				add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_none());
				add_attachment(desc, format_e::r10g10b10a2_unorm, blend_attachments_t::get_none());
				add_attachment(desc, format_e::r8g8b8a8_unorm, blend_attachments_t::get_none());
				add_attachment(desc, format_e::r11g11b10_sfloat, blend_attachments_t::get_none());

				if (flags.is_set(shader_variant_flags_gi))
					add_attachment(desc, format_e::r16g16_sfloat, blend_attachments_t::get_none());
			}
			else if (!flags.is_set(shader_variant_flags_z_prepass))
			{
				add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_alpha_blend());
			}

			bitmask_t<u8> depth_flags = flags.is_set(shader_variant_flags_selection_outline) ? 0 : dsf_depth_test;
			depth_flags.set(dsf_depth_write, flags.is_set(shader_variant_flags_z_prepass));

			desc.depth_stencil_desc = {
				.attachment_format = flags.is_set(shader_variant_flags_selection_outline) ? format_e::undefined : format_e::d32_sfloat,
				.depth_compare	   = flags.is_set(shader_variant_flags_shadow_rendering) ? compare_op_e::lequal : compare_op_e::gequal,
				.flags			   = depth_flags,
			};

			if (flags.is_set(shader_variant_flags_shadow_rendering))
			{
				desc.depth_bias_slope	 = 2.0f;
				desc.depth_bias_constant = 0.0f;
				desc.depth_bias_clamp	 = 0.0f;
			}

			out_psos.push_back({.desc = desc, .variant_flags = variant_flags, .compile_variant_index = compile_variant_index});
		}

		void add_sprite_pso(vector_t<cook_pso_variant_t>& out_psos, u8 compile_variant_index, u32 variant_flags)
		{
			const bitmask_t<u32> flags = variant_flags;
			shader_desc_t		 desc  = {};
			desc.topo				   = topology_e::triangle_list;
			desc.cull				   = cull_mode_e::none;
			desc.front				   = front_face_e::ccw;
			desc.fill				   = fill_mode_e::solid;
			desc.poly_mode			   = polygon_mode_e::fill;
			desc.samples			   = 1;

			if (flags.is_set(shader_variant_flags_selection_outline))
			{
				add_attachment(desc, format_e::r8g8b8a8_unorm, blend_attachments_t::get_none());
			}
			else if (flags.is_set(shader_variant_flags_id_write))
			{
				add_attachment(desc, format_e::r32_uint, blend_attachments_t::get_none());
			}
			else if (flags.is_set(shader_variant_flags_gbuffer))
			{
				add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_none());
				add_attachment(desc, format_e::r10g10b10a2_unorm, blend_attachments_t::get_none());
				add_attachment(desc, format_e::r8g8b8a8_unorm, blend_attachments_t::get_none());
				add_attachment(desc, format_e::r11g11b10_sfloat, blend_attachments_t::get_none());

				if (flags.is_set(shader_variant_flags_gi))
					add_attachment(desc, format_e::r16g16_sfloat, blend_attachments_t::get_none());
			}
			else if (!flags.is_set(shader_variant_flags_z_prepass))
			{
				add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_alpha_blend());
			}

			bitmask_t<u8> depth_flags = flags.is_set(shader_variant_flags_selection_outline) ? 0 : dsf_depth_test;
			depth_flags.set(dsf_depth_write, flags.is_set(shader_variant_flags_z_prepass));

			desc.depth_stencil_desc = {
				.attachment_format = flags.is_set(shader_variant_flags_selection_outline) ? format_e::undefined : format_e::d32_sfloat,
				.depth_compare	   = flags.is_set(shader_variant_flags_shadow_rendering) ? compare_op_e::lequal : compare_op_e::gequal,
				.flags			   = depth_flags,
			};

			out_psos.push_back({.desc = desc, .variant_flags = variant_flags, .compile_variant_index = compile_variant_index});
		}

		void add_particle_pso(vector_t<cook_pso_variant_t>& out_psos, u8 compile_variant_index, u32 variant_flags)
		{
			const bitmask_t<u32> flags = variant_flags;
			shader_desc_t		 desc  = {};
			desc.topo				   = topology_e::triangle_list;
			desc.cull				   = cull_mode_e::none;
			desc.front				   = front_face_e::ccw;
			desc.fill				   = fill_mode_e::solid;
			desc.poly_mode			   = polygon_mode_e::fill;
			desc.samples			   = 1;

			if (flags.is_set(shader_variant_flags_selection_outline))
				add_attachment(desc, format_e::r8g8b8a8_unorm, blend_attachments_t::get_none());
			else if (flags.is_set(shader_variant_flags_id_write))
				add_attachment(desc, format_e::r32_uint, blend_attachments_t::get_none());
			else if (flags.is_set(shader_variant_flags_particle_premultiplied_alpha))
				add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_premultiplied_alpha());
			else if (flags.is_set(shader_variant_flags_particle_additive))
				add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_additive());
			else
				add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_alpha_blend());

			desc.depth_stencil_desc = {
				.attachment_format = flags.is_set(shader_variant_flags_selection_outline) ? format_e::undefined : format_e::d32_sfloat,
				.depth_compare	   = compare_op_e::gequal,
				.flags			   = static_cast<u8>(flags.is_set(shader_variant_flags_selection_outline) ? 0 : dsf_depth_test),
			};

			out_psos.push_back({.desc = desc, .variant_flags = variant_flags, .compile_variant_index = compile_variant_index});
		}
	}

	bool shader_cook_variants_t::cook_object_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.reserve(24);
		out_psos.reserve(88);

		if (!add_compile_variant(out_compiles, source, {}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SKINNING"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SKINNING", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "USE_SKINNING"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "USE_SKINNING", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_ZPREPASS"}, include_paths, false))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_ZPREPASS", "USE_SKINNING"}, include_paths, false))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_ZPREPASS", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_ZPREPASS", "USE_SKINNING", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"WRITE_ID"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"WRITE_ID", "USE_SKINNING"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"WRITE_ID", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"WRITE_ID", "USE_SKINNING", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SELECTION"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SELECTION", "USE_SKINNING"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SELECTION", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SELECTION", "USE_SKINNING", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "SFG_GI_FEEDBACK"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "SFG_GI_FEEDBACK", "USE_SKINNING"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "SFG_GI_FEEDBACK", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "SFG_GI_FEEDBACK", "USE_SKINNING", "USE_ALPHA_CUTOFF"}, include_paths, true))
			return false;

		const u32 surface_flags[4] = {
			0,
			shader_variant_flags_skinned,
			shader_variant_flags_alpha_cutoff,
			shader_variant_flags_skinned | shader_variant_flags_alpha_cutoff,
		};

		for (u8 i = 0; i < std::size(surface_flags); ++i)
		{
			const u32 flags = surface_flags[i];

			add_object_pso(out_psos, i, flags);
			add_object_pso(out_psos, i, flags | shader_variant_flags_double_sided);
			add_object_pso(out_psos, i, flags | shader_variant_flags_wireframe);
			add_object_pso(out_psos, i, flags | shader_variant_flags_double_sided | shader_variant_flags_wireframe);
			add_object_pso(out_psos, static_cast<u8>(4 + i), flags | shader_variant_flags_gbuffer);
			add_object_pso(out_psos, static_cast<u8>(4 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_double_sided);
			add_object_pso(out_psos, static_cast<u8>(4 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_wireframe);
			add_object_pso(out_psos, static_cast<u8>(4 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_double_sided | shader_variant_flags_wireframe);
			add_object_pso(out_psos, static_cast<u8>(20 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_gi);
			add_object_pso(out_psos, static_cast<u8>(20 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_gi | shader_variant_flags_double_sided);
			add_object_pso(out_psos, static_cast<u8>(20 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_gi | shader_variant_flags_wireframe);
			add_object_pso(out_psos, static_cast<u8>(20 + i), flags | shader_variant_flags_gbuffer | shader_variant_flags_gi | shader_variant_flags_double_sided | shader_variant_flags_wireframe);
		}

		for (u8 i = 0; i < std::size(surface_flags); ++i)
		{
			const u32 flags			  = surface_flags[i] | shader_variant_flags_z_prepass;
			const u8  compile_variant = static_cast<u8>(8 + i);

			add_object_pso(out_psos, compile_variant, flags);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_double_sided);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_wireframe);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_double_sided | shader_variant_flags_wireframe);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_shadow_rendering);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_shadow_rendering | shader_variant_flags_double_sided);
		}

		for (u8 i = 0; i < std::size(surface_flags); ++i)
		{
			const u32 flags			  = surface_flags[i] | shader_variant_flags_id_write;
			const u8  compile_variant = static_cast<u8>(12 + i);

			add_object_pso(out_psos, compile_variant, flags);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_double_sided);
		}

		for (u8 i = 0; i < std::size(surface_flags); ++i)
		{
			const u32 flags			  = surface_flags[i] | shader_variant_flags_selection_outline;
			const u8  compile_variant = static_cast<u8>(16 + i);

			add_object_pso(out_psos, compile_variant, flags);
			add_object_pso(out_psos, compile_variant, flags | shader_variant_flags_double_sided);
		}

		return true;
	}

	bool shader_cook_variants_t::cook_sprite_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.reserve(6);
		out_psos.reserve(7);

		if (!add_compile_variant(out_compiles, source, {}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_ZPREPASS"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"WRITE_ID"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_SELECTION"}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "SFG_GI_FEEDBACK"}, include_paths, true))
			return false;

		add_sprite_pso(out_psos, 0, 0);
		add_sprite_pso(out_psos, 1, shader_variant_flags_gbuffer);
		add_sprite_pso(out_psos, 2, shader_variant_flags_z_prepass);
		add_sprite_pso(out_psos, 2, shader_variant_flags_z_prepass | shader_variant_flags_shadow_rendering);
		add_sprite_pso(out_psos, 3, shader_variant_flags_id_write);
		add_sprite_pso(out_psos, 4, shader_variant_flags_selection_outline);
		add_sprite_pso(out_psos, 5, shader_variant_flags_gbuffer | shader_variant_flags_gi);
		return true;
	}

	bool shader_cook_variants_t::cook_decal_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});

		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.cull								  = cull_mode_e::front;
		desc.front								  = front_face_e::ccw;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;

		color_blend_attachment_t blend = blend_attachments_t::get_alpha_blend();
		blend.color_comp_flags		   = ccf_rgb;
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend);
		add_attachment(desc, format_e::r8g8b8a8_unorm, blend);
		add_attachment(desc, format_e::r11g11b10_sfloat, blend);
		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_line_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.reserve(9);
		out_psos.reserve(9);
		const char* defines[] = {"LINE_ALPHA", "LINE_PREMULTIPLIED_ALPHA", "LINE_ADDITIVE", "WRITE_ID", "USE_SELECTION", "USE_GBUFFER", "USE_ZPREPASS", "LINE_OPAQUE"};

		const u32 flags[] = {shader_variant_flags_particle_alpha,
							 shader_variant_flags_particle_premultiplied_alpha,
							 shader_variant_flags_particle_additive,
							 shader_variant_flags_id_write,
							 shader_variant_flags_selection_outline,
							 shader_variant_flags_gbuffer,
							 shader_variant_flags_z_prepass,
							 0};

		for (u8 i = 0; i < std::size(defines); ++i)
		{
			if (!add_compile_variant(out_compiles, source, {defines[i]}, include_paths, true))
				return false;

			if (i < 5)
				add_particle_pso(out_psos, i, flags[i]);
			else
				add_sprite_pso(out_psos, i, flags[i]);

			if (i == 7)
			{
				out_psos.back().desc.attachments[0].blend_attachment = blend_attachments_t::get_none();
				out_psos.back().desc.depth_stencil_desc.flags		 = dsf_depth_test | dsf_depth_write;
			}
		}

		if (!add_compile_variant(out_compiles, source, {"USE_GBUFFER", "SFG_GI_FEEDBACK"}, include_paths, true))
			return false;

		add_sprite_pso(out_psos, 8, shader_variant_flags_gbuffer | shader_variant_flags_gi);
		return true;
	}

	bool shader_cook_variants_t::cook_particle_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.reserve(5);
		out_psos.reserve(5);

		if (!add_compile_variant(out_compiles, source, {"PARTICLE_ALPHA"}, include_paths, true))
			return false;
		if (!add_compile_variant(out_compiles, source, {"PARTICLE_PREMULTIPLIED_ALPHA"}, include_paths, true))
			return false;
		if (!add_compile_variant(out_compiles, source, {"PARTICLE_ADDITIVE"}, include_paths, true))
			return false;
		if (!add_compile_variant(out_compiles, source, {"WRITE_ID"}, include_paths, true))
			return false;
		if (!add_compile_variant(out_compiles, source, {"USE_SELECTION"}, include_paths, true))
			return false;

		add_particle_pso(out_psos, 0, shader_variant_flags_particle_alpha);
		add_particle_pso(out_psos, 1, shader_variant_flags_particle_premultiplied_alpha);
		add_particle_pso(out_psos, 2, shader_variant_flags_particle_additive);
		add_particle_pso(out_psos, 3, shader_variant_flags_id_write);
		add_particle_pso(out_psos, 4, shader_variant_flags_selection_outline);
		return true;
	}

	bool shader_cook_variants_t::cook_ui_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos, shader_type_e type)
	{
		const bool canvas		= type == shader_type_e::canvas_ui || type == shader_type_e::canvas_ui_text || type == shader_type_e::canvas_ui_texture;
		const bool text			= type == shader_type_e::canvas_ui_text || type == shader_type_e::editor_ui_text;
		const u8   text_count	= text ? 3 : 1;
		const u8   space_count	= canvas ? 2 : 1;
		const u32  text_flags[] = {0, shader_variant_flags_text_lcd, shader_variant_flags_text_sdf};

		out_compiles.reserve(text_count * space_count);
		out_psos.reserve(text_count * space_count * (canvas ? 2 : 1));

		for (u8 space = 0; space < space_count; ++space)
		{
			for (u8 variant = 0; variant < text_count; ++variant)
			{
				vector_t<string_t> defines = {};

				if (variant == 1)
					defines.push_back("UI_TEXT_LCD");
				else if (variant == 2)
					defines.push_back("UI_TEXT_SDF");

				if (space != 0)
					defines.push_back("UI_WORLD_SPACE");

				const u8 compile_index = static_cast<u8>(out_compiles.size());
				out_compiles.push_back({});

				if (!add_compile_variant_vs_ps(out_compiles.back(), source, defines, include_paths))
					return false;

				shader_desc_t desc{
					.depth_stencil_desc = {.attachment_format = space != 0 ? format_e::d32_sfloat : format_e::undefined, .depth_compare = compare_op_e::gequal, .flags = space != 0 ? dsf_depth_test | dsf_depth_write : 0u},
					.topo				= topology_e::triangle_list,
					.fill				= fill_mode_e::solid,
					.cull				= cull_mode_e::back,
					.front				= front_face_e::cw,
					.poly_mode			= polygon_mode_e::fill,
					.samples			= 1,
				};
				const color_blend_attachment_t blend = variant == 1 ? blend_attachments_t::get_lcd_text() : blend_attachments_t::get_alpha_blend();
				const u32					   flags = text_flags[variant] | (space != 0 ? shader_variant_flags_canvas_3d : 0u);

				vertex_inputs_t::get_editor_ui(desc);
				add_attachment(desc, canvas ? format_e::r8g8b8a8_srgb : format_e::b8g8r8a8_srgb, blend);
				out_psos.push_back({.desc = desc, .variant_flags = flags | (canvas ? shader_variant_flags_canvas_ldr : 0u), .compile_variant_index = compile_index});

				if (canvas)
				{
					desc.attachments[0].format = format_e::r16g16b16a16_sfloat;
					out_psos.push_back({.desc = desc, .variant_flags = flags | shader_variant_flags_canvas_hdr, .compile_variant_index = compile_index});
				}
			}
		}

		return true;
	}

	bool shader_cook_variants_t::cook_skybox_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});

		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.depth_stencil_desc.attachment_format = format_e::d32_sfloat;
		desc.depth_stencil_desc.depth_compare	  = compare_op_e::gequal;
		desc.depth_stencil_desc.flags			  = dsf_depth_test;
		desc.topo								  = topology_e::triangle_list;
		desc.fill								  = fill_mode_e::solid;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_none());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_deferred_lighting_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		out_compiles.push_back({});
		const bool gi_compiled = add_compile_variant_vs_ps(out_compiles.back(), source, {"SFG_GI_FEEDBACK"}, include_paths);
		if (!gi_compiled)
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_none());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		add_attachment(desc, format_e::r16g16b16a16_sfloat, blend_attachments_t::get_none());
		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 1});
		return true;
	}

	bool shader_cook_variants_t::cook_post_combiner_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_none());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_screen_overlay_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});

		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_alpha_blend());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_smaa_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		const char*	   defines[] = {"SFG_SMAA_EDGES", "SFG_SMAA_WEIGHTS", "SFG_SMAA_BLEND"};
		const format_e formats[] = {format_e::r8g8_unorm, format_e::r8g8b8a8_unorm, format_e::r8g8b8a8_srgb};
		for (u8 i = 0; i < 3; ++i)
		{
			out_compiles.push_back({});
			const bool compiled = add_compile_variant_vs_ps(out_compiles.back(), source, {defines[i]}, include_paths);
			if (!compiled)
				return false;

			shader_desc_t desc						  = {};
			desc.topo								  = topology_e::triangle_list;
			desc.cull								  = cull_mode_e::none;
			desc.front								  = front_face_e::ccw;
			desc.fill								  = fill_mode_e::solid;
			desc.poly_mode							  = polygon_mode_e::fill;
			desc.samples							  = 1;
			desc.depth_stencil_desc.attachment_format = format_e::undefined;
			desc.depth_stencil_desc.flags			  = 0;
			add_attachment(desc, formats[i], blend_attachments_t::get_none());
			out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = i});
		}
		return true;
	}

	bool shader_cook_variants_t::cook_texture_blit_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_none());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_editor_gizmo_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::back;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		vertex_inputs_t::get_pos_normal_tangent_uv(desc);
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_alpha_blend());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_debug_line_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		vertex_inputs_t::get_line_3d(desc);
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_alpha_blend());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_debug_text_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::none;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::solid;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		vertex_inputs_t::get_debug_text(desc);
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_alpha_blend());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_debug_triangle_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_vs_ps(out_compiles.back(), source, {}, include_paths))
			return false;

		shader_desc_t desc						  = {};
		desc.topo								  = topology_e::triangle_list;
		desc.cull								  = cull_mode_e::back;
		desc.front								  = front_face_e::ccw;
		desc.fill								  = fill_mode_e::wireframe;
		desc.poly_mode							  = polygon_mode_e::fill;
		desc.depth_bias_constant				  = 0.01f;
		desc.depth_bias_slope					  = 1.0f;
		desc.samples							  = 1;
		desc.depth_stencil_desc.attachment_format = format_e::undefined;
		desc.depth_stencil_desc.flags			  = 0;
		vertex_inputs_t::get_debug_triangle(desc);
		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_none());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

	bool shader_cook_variants_t::cook_debug_texture_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.reserve(1);
		out_psos.reserve(1);

		if (!add_compile_variant(out_compiles, source, {}, include_paths, true))
			return false;

		shader_desc_t desc{
			.depth_stencil_desc = {.attachment_format = format_e::undefined, .flags = 0},
			.topo				= topology_e::triangle_list,
			.fill				= fill_mode_e::solid,
			.cull				= cull_mode_e::none,
			.front				= front_face_e::ccw,
			.poly_mode			= polygon_mode_e::fill,
			.samples			= 1,
		};

		add_attachment(desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_alpha_blend());

		out_psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});

		return true;
	}

	bool shader_cook_variants_t::cook_editor_icon_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.reserve(2);
		out_psos.reserve(2);

		if (!add_compile_variant(out_compiles, source, {}, include_paths, true))
			return false;

		if (!add_compile_variant(out_compiles, source, {"WRITE_ID"}, include_paths, true))
			return false;

		shader_desc_t color_desc{
			.depth_stencil_desc = {.attachment_format = format_e::undefined, .flags = 0},
			.topo				= topology_e::triangle_list,
			.fill				= fill_mode_e::solid,
			.cull				= cull_mode_e::none,
			.front				= front_face_e::ccw,
			.poly_mode			= polygon_mode_e::fill,
			.samples			= 1,
		};

		add_attachment(color_desc, format_e::r8g8b8a8_srgb, blend_attachments_t::get_alpha_blend());

		shader_desc_t id_desc{
			.depth_stencil_desc = {.attachment_format = format_e::d32_sfloat, .flags = 0},
			.topo				= topology_e::triangle_list,
			.fill				= fill_mode_e::solid,
			.cull				= cull_mode_e::none,
			.front				= front_face_e::ccw,
			.poly_mode			= polygon_mode_e::fill,
			.samples			= 1,
		};

		add_attachment(id_desc, format_e::r32_uint, blend_attachments_t::get_none());

		out_psos.push_back({.desc = color_desc, .variant_flags = 0, .compile_variant_index = 0});
		out_psos.push_back({.desc = id_desc, .variant_flags = shader_variant_flags_id_write, .compile_variant_index = 1});

		return true;
	}

	bool shader_custom_cook_result_t::is_valid() const
	{
		if (compiles.empty() || compiles.size() > SFG_SHADER_MAX_COMPILE_VARIANTS)
			return false;

		if (psos.empty() || psos.size() > SFG_SHADER_MAX_PSO_VARIANTS)
			return false;

		for (const cook_compile_variant_t& variant : compiles)
		{
			if (variant.stages.empty() || variant.stages.size() > SFG_SHADER_MAX_STAGE_PER_VARIANT)
				return false;

			u8 stage_mask = 0;

			for (const cook_stage_blob_t& stage : variant.stages)
			{
				if (stage.bytes.empty() || stage.stage > shader_stage_e::compute)
					return false;

				const u8 stage_bit = static_cast<u8>(1u << stage.stage);

				if ((stage_mask & stage_bit) != 0)
					return false;

				stage_mask |= stage_bit;
			}

			if ((stage_mask & (1u << shader_stage_e::compute)) != 0)
			{
				if (variant.stages.size() != 1)
					return false;
			}
			else if ((stage_mask & (1u << shader_stage_e::vertex)) == 0)
				return false;
		}

		for (size_t i = 0; i < psos.size(); ++i)
		{
			const cook_pso_variant_t& pso = psos[i];

			if (pso.compile_variant_index >= compiles.size())
				return false;

			if (pso.desc.attachment_count > shader_desc_t::MAX_ATTACHMENTS || pso.desc.input_count > shader_desc_t::MAX_VERTEX_INPUTS)
				return false;

			for (size_t j = 0; j < i; ++j)
			{
				if (psos[j].variant_flags == pso.variant_flags)
					return false;
			}
		}

		return true;
	}

	bool shader_cook_variants_t::cook_custom_fallback(vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		const string_t source = "float4 VSMain(uint id : SV_VertexID) : SV_Position { return float4(0, 0, 0, 1); }\n"
								"float4 PSMain() : SV_Target0 { return float4(1, 0, 1, 1); }\n";

		return cook_shader_with_blend(source, {}, blend_attachments_t::get_none(), 0, false, out_compiles, out_psos);
	}

	bool shader_cook_variants_t::cook_compute_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos)
	{
		out_compiles.push_back({});
		if (!add_compile_variant_compute(out_compiles.back(), source, include_paths))
			return false;

		out_psos.push_back({.desc = {}, .variant_flags = 0, .compile_variant_index = 0});
		return true;
	}

}
