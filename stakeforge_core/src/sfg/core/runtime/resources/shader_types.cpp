// Copyright (c) 2025 Inan Evin

#include "core/runtime/resources/shader_types.hpp"
#include "core/reflection/reflection_registry.hpp"

namespace sfg
{
	shader_type_reflection_t g_reflect_shader_type = {};

}

namespace sfg
{
	shader_type_reflection_t::shader_type_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name = "shader_type_e",
			.fields =
				{
					{.name = "invalid", .display_name = "Invalid"},
					{.name = "editor_ui", .display_name = "Editor UI"},
					{.name = "editor_ui_text", .display_name = "Editor UI Text"},
					{.name = "reserved_3", .display_name = "Reserved", .flags = reflected_field_flag_no_ui},
					{.name = "reserved_4", .display_name = "Reserved", .flags = reflected_field_flag_no_ui},
					{.name = "object_shader", .display_name = "Object Shader"},
					{.name = "reserved_6", .display_name = "Reserved", .flags = reflected_field_flag_no_ui},
					{.name = "reserved_7", .display_name = "Reserved", .flags = reflected_field_flag_no_ui},
					{.name = "canvas_ui_text", .display_name = "UI Text Shader"},
					{.name = "deferred_lighting", .display_name = "Deferred Lighting"},
					{.name = "post_combiner", .display_name = "Post Combiner"},
					{.name = "texture_blit", .display_name = "Texture Blit"},
					{.name = "editor_gizmo", .display_name = "Editor Gizmo"},
					{.name = "debug_line", .display_name = "Debug Line"},
					{.name = "debug_text", .display_name = "Debug Text"},
					{.name = "ssao", .display_name = "SSAO"},
					{.name = "ssao_blur", .display_name = "SSAO Blur"},
					{.name = "bloom_downsample", .display_name = "Bloom Downsample"},
					{.name = "bloom_upsample", .display_name = "Bloom Upsample"},
					{.name = "debug_triangle", .display_name = "Debug Triangle"},
					{.name = "skybox_shader", .display_name = "Skybox Shader"},
					{.name = "clustered_light_culling", .display_name = "Clustered Light Culling"},
					{.name = "reflection_specular_prefilter", .display_name = "Reflection Specular Prefilter"},
					{.name = "reflection_diffuse_sh", .display_name = "Reflection Diffuse SH"},
					{.name = "sprite_lit_shader", .display_name = "Sprite Lit Shader"},
					{.name = "sprite_unlit_shader", .display_name = "Sprite Unlit Shader"},
					{.name = "particle_shader", .display_name = "Particle Shader"},
					{.name = "debug_texture", .display_name = "Debug Texture"},
					{.name = "canvas_ui", .display_name = "UI Shader"},
					{
						.name		  = "editor_icon",
						.display_name = "Editor Icon",
					},
					{.name = "canvas_ui_texture", .display_name = "UI Texture Shader"},
					{.name = "editor_ui_texture", .display_name = "Editor UI Texture"},
					{
						.name		  = "custom_shader",
						.display_name = "Custom Shader",
					},
					{.name = "line_shader", .display_name = "Line Shader"},
					{.name = "ssao_deinterleave", .display_name = "SSAO Deinterleave"},
					{.name = "smaa", .display_name = "SMAA"},
					{
						.name		  = "brixelizer_prepare",
						.display_name = "Brixelizer Prepare",
					},
					{
						.name		  = "brixelizer_environment",
						.display_name = "Brixelizer Environment",
					},
					{
						.name		  = "exposure_histogram",
						.display_name = "Exposure Histogram",
					},
					{
						.name		  = "exposure_reduce",
						.display_name = "Exposure Reduce",
					},
					{
						.name		  = "decal_shader",
						.display_name = "Decal Shader",
					},
				},
			.type_id   = type_id_t<shader_type_e>::value,
			.size	   = sizeof(shader_type_e),
			.alignment = alignof(shader_type_e),
			.flags	   = reflected_type_flag_enum,
		});
	}
}
