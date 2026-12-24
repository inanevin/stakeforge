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

#include "core/common/size_definitions.hpp"

namespace sfg
{
	/// <summary>
	/// Classifies a shader asset's pipeline role and determines which compile/PSO permutations are generated during cooking.
	/// </summary>
	enum class shader_type_e : u8
	{
		invalid,
		editor_ui,
		editor_ui_text,
		reserved_3,
		reserved_4,
		object_shader,
		reserved_6,
		reserved_7,
		canvas_ui_text,
		deferred_lighting,
		post_combiner,
		texture_blit,
		editor_gizmo,
		debug_line,
		debug_text,
		ssao,
		ssao_blur,
		bloom_downsample,
		bloom_upsample,
		debug_triangle,
		skybox_shader,
		clustered_light_culling,
		reflection_specular_prefilter,
		reflection_diffuse_sh,
		sprite_lit_shader,
		sprite_unlit_shader,
		particle_shader,
		debug_texture,
		canvas_ui,
		editor_icon,
		canvas_ui_texture,
		editor_ui_texture,
		custom_shader,
		line_shader,
		ssao_deinterleave,
		smaa,
		brixelizer_prepare,
		brixelizer_environment,
		exposure_histogram,
		exposure_reduce,
		decal_shader,
		screen_overlay,
		count,
	};

	/// <summary>
	/// Bitmask flags identifying a specific compiled pipeline state variant within a cooked shader resource.
	/// </summary>
	enum shader_variant_flags_e : u32
	{
		shader_variant_flags_none						  = 0,
		shader_variant_flags_skinned					  = 1u << 0,
		shader_variant_flags_alpha_cutoff				  = 1u << 1,
		shader_variant_flags_z_prepass					  = 1u << 2,
		shader_variant_flags_double_sided				  = 1u << 3,
		shader_variant_flags_shadow_rendering			  = 1u << 4,
		shader_variant_flags_selection_outline			  = 1u << 5,
		shader_variant_flags_id_write					  = 1u << 6,
		shader_variant_flags_gbuffer					  = 1u << 7,
		shader_variant_flags_particle_alpha				  = 1u << 8,
		shader_variant_flags_particle_premultiplied_alpha = 1u << 9,
		shader_variant_flags_particle_additive			  = 1u << 10,
		shader_variant_flags_canvas_hdr					  = 1u << 11,
		shader_variant_flags_canvas_ldr					  = 1u << 12,
		shader_variant_flags_text_lcd					  = 1u << 13,
		shader_variant_flags_text_sdf					  = 1u << 14,
		shader_variant_flags_canvas_3d					  = 1u << 15,
		shader_variant_flags_gi							  = 1u << 16,
		shader_variant_flags_wireframe					  = 1u << 17,
	};

	SFG_DEFINE_TYPE_ID(shader_type_e);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="shader_type_e"/>.</summary>
	struct shader_type_reflection_t
	{
		shader_type_reflection_t();
	};

}
