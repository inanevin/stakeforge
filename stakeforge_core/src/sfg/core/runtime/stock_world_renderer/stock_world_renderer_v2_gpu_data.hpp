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

#include "core/common/size_definitions.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/math/mat3x3.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/math/vec4u.hpp"
#include "core/runtime/resources/material_limits.hpp"
#include "core/runtime/world/post_process_settings.hpp"

namespace sfg
{
	/* root constants */

	enum stock_world_renderer_v2_gpu_constant_e : u8
	{
		stock_world_renderer_v2_constant_scene_cbv = constant_rp0,
		stock_world_renderer_v2_constant_view_index,
		stock_world_renderer_v2_constant_draw_id,
		stock_world_renderer_v2_constant_pass0,
		stock_world_renderer_v2_constant_pass1,
		stock_world_renderer_v2_constant_pass2,
		stock_world_renderer_v2_constant_pass3,
	};

	/* views (srv) */

	enum stock_world_renderer_v2_gpu_view_flags_e : u32
	{
		stock_world_renderer_v2_gpu_view_flag_none				 = 0,
		stock_world_renderer_v2_gpu_view_flag_sample_reflections = 1 << 0,
		stock_world_renderer_v2_gpu_view_flag_sample_fog		 = 1 << 1,
	};

	struct stock_world_renderer_v2_gpu_view_t
	{
		mat4x4_t	view_proj							= mat4x4_t::identity;
		mat4x4_t	view								= mat4x4_t::identity;
		mat4x4_t	inv_view							= mat4x4_t::identity;
		mat4x4_t	inv_view_proj						= mat4x4_t::identity;
		vec4f_t		frustum_planes[6]					= {vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero};
		vec4f_t		camera_pos							= vec4f_t::zero;
		vec4f_t		cluster_depth						= vec4f_t::zero;
		u32			cluster_dims[4]						= {};
		vec2f_t		viewport_size						= vec2f_t::zero;
		vec2f_t		inv_viewport_size					= vec2f_t::zero;
		f32			near_plane							= 0.0f;
		f32			far_plane							= 0.0f;
		gpu_index_t depth_texture_index					= NULL_GPU_INDEX;
		u32			flags								= stock_world_renderer_v2_gpu_view_flag_none;
		u32			cluster_buffer_offset				= 0;
		u32			cluster_light_indices_buffer_offset = 0;
		u32			cluster_light_capacity				= 0;
		u32			pad									= 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_view_t) == 448);
	static_assert(offsetof(stock_world_renderer_v2_gpu_view_t, view_proj) == 0);
	static_assert(offsetof(stock_world_renderer_v2_gpu_view_t, view) == 64);

	/* entities and skinning (srv) */

	struct stock_world_renderer_v2_gpu_entity_t
	{
		mat4x3_t model		   = mat4x3_t::identity;
		mat3x3_t normal_matrix = mat3x3_t::identity;
		u32		 entity_id	   = UINT32_MAX;
		u32		 render_id	   = UINT32_MAX;
		u32		 flags		   = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_entity_t) == 96);
	static_assert(offsetof(stock_world_renderer_v2_gpu_entity_t, model) == 0);
	static_assert(offsetof(stock_world_renderer_v2_gpu_entity_t, normal_matrix) == 48);
	static_assert(offsetof(stock_world_renderer_v2_gpu_entity_t, entity_id) == 84);
	static_assert(offsetof(stock_world_renderer_v2_gpu_entity_t, render_id) == 88);
	static_assert(offsetof(stock_world_renderer_v2_gpu_entity_t, flags) == 92);

	struct stock_world_renderer_v2_gpu_entity_previous_t
	{
		mat4x3_t model = mat4x3_t::identity;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_entity_previous_t) == 48);

	struct stock_world_renderer_v2_gpu_bone_t
	{
		mat4x3_t model = mat4x3_t::identity;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_bone_t) == 48);

	struct stock_world_renderer_v2_gpu_bone_previous_t
	{
		mat4x3_t model = mat4x3_t::identity;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_bone_previous_t) == 48);

	/* mesh vertices (srv) */

	struct stock_world_renderer_v2_gpu_vertex_t
	{
		vec3f_t pos		= vec3f_t::zero;
		u32		normal	= 0;
		u32		tangent = 0;
		vec2f_t uv		= vec2f_t::zero;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_vertex_t) == 28);

	struct stock_world_renderer_v2_gpu_skinned_vertex_t
	{
		vec3f_t pos			 = vec3f_t::zero;
		u32		normal		 = 0;
		u32		tangent		 = 0;
		vec2f_t uv			 = vec2f_t::zero;
		vec4f_t bone_weights = vec4f_t::zero;
		vec4u_t bone_indices = vec4u_t::zero;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_skinned_vertex_t) == 60);

	/* materials (srv) */

	enum stock_world_renderer_v2_gpu_material_flags_e : u32
	{
		stock_world_renderer_v2_gpu_material_flag_none		   = 0,
		stock_world_renderer_v2_gpu_material_flag_double_sided = 1 << 0,
		stock_world_renderer_v2_gpu_material_flag_alpha_cutoff = 1 << 1,
	};

	struct stock_world_renderer_v2_gpu_material_t
	{
		gpu_index_t texture_indices[SFG_MATERIAL_MAX_TEXTURES]			  = {NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX};
		u32			packed_sampler_indices[SFG_MATERIAL_MAX_TEXTURES / 2] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
		gpu_index_t parameter_buffer_index								  = NULL_GPU_INDEX;
		u32			texture_count										  = 0;
		u32			flags												  = stock_world_renderer_v2_gpu_material_flag_none;
		u32			pad													  = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_material_t) == 64);

	/* draws, instances, and gpu culling (srv / uav / indirect) */

	enum stock_world_renderer_v2_gpu_cull_object_flags_e : u32
	{
		stock_world_renderer_v2_gpu_cull_object_flag_none			  = 0,
		stock_world_renderer_v2_gpu_cull_object_flag_world_space_aabb = 1 << 0,
		stock_world_renderer_v2_gpu_cull_object_flag_view_model		  = 1 << 1,
		stock_world_renderer_v2_gpu_cull_object_flag_skinned		  = 1 << 2,
		stock_world_renderer_v2_gpu_cull_object_flag_skip_culling	  = 1 << 3,
	};

	struct stock_world_renderer_v2_gpu_cull_object_t
	{
		vec3f_t bounds_center  = vec3f_t::zero;
		u32		entity_index   = UINT32_MAX;
		vec3f_t bounds_extents = vec3f_t::zero;
		u32		material_index = UINT32_MAX;
		u32		skinning_index = UINT32_MAX;
		u32		vertex_offset  = 0;
		u32		pass_mask	   = 0;
		u32		flags		   = stock_world_renderer_v2_gpu_cull_object_flag_none;
		u32		index_count	   = 0;
		u32		start_index	   = 0;
		i32		base_vertex	   = 0;
		u32		pso_bucket	   = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_cull_object_t) == 64);

	struct stock_world_renderer_v2_gpu_indirect_draw_indexed_t
	{
		u32 draw_id					 = 0;
		u32 index_count_per_instance = 0;
		u32 instance_count			 = 0;
		u32 start_index_location	 = 0;
		i32 base_vertex_location	 = 0;
		u32 start_instance_location	 = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_indirect_draw_indexed_t) == 24);

	struct stock_world_renderer_v2_gpu_mesh_instance_t
	{
		u32 entity_index   = UINT32_MAX;
		u32 material_index = UINT32_MAX;
		u32 vertex_offset  = 0;
		u32 skinning_index = UINT32_MAX;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_mesh_instance_t) == 16);

	struct stock_world_renderer_v2_gpu_sprite_instance_t
	{
		vec2f_t		uv_start		 = vec2f_t::zero;
		vec2f_t		uv_size			 = vec2f_t::zero;
		vec2f_t		size			 = vec2f_t::zero;
		gpu_index_t texture_index	 = NULL_GPU_INDEX;
		u32			entity_index	 = UINT32_MAX;
		u32			material_index	 = UINT32_MAX;
		u32			entity_id		 = UINT32_MAX;
		u32			is_linear_sample = 0;
		u32			pad				 = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_sprite_instance_t) == 48);

	struct stock_world_renderer_v2_gpu_line_t
	{
		vec4f_t points[16] = {
			vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero, vec4f_t::zero};
		vec4f_t start_color	   = vec4f_t::zero;
		vec4f_t end_color	   = vec4f_t::zero;
		f32		start_width	   = 0.0f;
		f32		end_width	   = 0.0f;
		f32		texture_tiling = 1.0f;
		f32		total_length   = 0.0f;
		u32		point_count	   = 0;
		u32		closed		   = 0;
		u32		entity_id	   = UINT32_MAX;
		u32		entity_index   = UINT32_MAX;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_line_t) == 320);

	struct stock_world_renderer_v2_gpu_line_instance_t
	{
		u32 line_index	   = UINT32_MAX;
		u32 material_index = UINT32_MAX;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_line_instance_t) == 8);

	struct stock_world_renderer_v2_gpu_particle_emitter_t
	{
		vec2f_t uv_start		 = vec2f_t::zero;
		vec2f_t uv_size			 = vec2f_t::zero;
		f32		aspect			 = 1.0f;
		f32		velocity_stretch = 0.0f;
		u32		particle_offset	 = 0;
		u32		alignment		 = 0;
		u32		entity_id		 = UINT32_MAX;
		u32		material_index	 = UINT32_MAX;
		u32		pad0			 = 0;
		u32		pad1			 = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_particle_emitter_t) == 48);

	struct stock_world_renderer_v2_gpu_particle_instance_t
	{
		vec3f_t position = vec3f_t::zero;
		f32		rotation = 0.0f;
		vec3f_t velocity = vec3f_t::zero;
		f32		size	 = 0.0f;
		vec4f_t color	 = vec4f_t::zero;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_particle_instance_t) == 48);

	struct stock_world_renderer_v2_gpu_debug_texture_t
	{
		vec4f_t		color		  = vec4f_t::zero;
		vec3f_t		position	  = vec3f_t::zero;
		gpu_index_t texture_index = NULL_GPU_INDEX;
		vec2f_t		size_px		  = vec2f_t::zero;
		vec2f_t		screen_offset = vec2f_t::zero;
		u32			flags		  = 0;
		u32			pad[3]		  = {};
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_debug_texture_t) == 64);

	/* lighting, shadows, and reflections (srv) */

	struct stock_world_renderer_v2_gpu_light_t
	{
		vec4f_t		position_range			= vec4f_t::zero;
		vec4f_t		direction_param0		= vec4f_t::zero;
		vec4f_t		right_param1			= vec4f_t::zero;
		vec4f_t		color_intensity			= vec4f_t::zero;
		u32			shadow[2]				= {UINT32_MAX, 0};
		gpu_index_t cookie_texture_index	= NULL_GPU_INDEX;
		f32			cookie_projection_scale = 0.0f;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_light_t) == 80);

	struct stock_world_renderer_v2_gpu_light_cluster_t
	{
		u32 light_offset = 0;
		u32 light_count	 = 0;
		u32 overflow	 = 0;
		u32 pad			 = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_light_cluster_t) == 16);

	struct stock_world_renderer_v2_gpu_shadow_view_t
	{
		mat4x4_t	view_proj			   = mat4x4_t::identity;
		vec4f_t		params0				   = vec4f_t::zero;
		vec4f_t		params1				   = vec4f_t::zero;
		vec4f_t		params2				   = vec4f_t::zero;
		gpu_index_t texture_index		   = NULL_GPU_INDEX;
		u32			slice				   = 0;
		u32			filter_radius		   = 1;
		f32			cascade_blend_fraction = 0.1f;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_shadow_view_t) == 128);

	enum stock_world_renderer_v2_gpu_reflection_probe_flags_e : u32
	{
		stock_world_renderer_v2_gpu_reflection_probe_flag_none	 = 0,
		stock_world_renderer_v2_gpu_reflection_probe_flag_global = 1 << 0,
	};

	struct stock_world_renderer_v2_gpu_reflection_probe_t
	{
		vec4f_t		position					  = vec4f_t::zero;
		vec4f_t		rotation					  = {0.0f, 0.0f, 0.0f, 1.0f};
		vec4f_t		extents_diffuse_intensity	  = vec4f_t::zero;
		f32			specular_intensity			  = 0.0f;
		u32			flags						  = stock_world_renderer_v2_gpu_reflection_probe_flag_none;
		gpu_index_t radiance_texture_index		  = NULL_GPU_INDEX;
		gpu_index_t specular_texture_index		  = NULL_GPU_INDEX;
		gpu_index_t diffuse_sh_buffer_index		  = NULL_GPU_INDEX;
		u32			diffuse_sh_coefficient_offset = UINT32_MAX;
		u32			specular_mip_count			  = 0;
		u32			pad							  = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_reflection_probe_t) == 80);

	/* frame sub-blocks (embedded in scene cbv) */

	struct stock_world_renderer_v2_gpu_lighting_t
	{
		vec4f_t ambient_color		   = vec4f_t::zero;
		u32		light_counts[4]		   = {};
		f32		environment_intensity  = 1.0f;
		u32		reflection_probe_count = 0;
		u32		pad0				   = 0;
		u32		pad1				   = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_lighting_t) == 48);

	struct stock_world_renderer_v2_gpu_deferred_lighting_t
	{
		vec4f_t gi_ambient_color	  = vec4f_t::zero;
		u32		debug_view			  = 0;
		f32		gi_diffuse_intensity  = 1.0f;
		f32		gi_specular_intensity = 1.0f;
		f32		gi_probe_contribution = 1.0f;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_deferred_lighting_t) == 32);

	struct stock_world_renderer_v2_gpu_fog_t
	{
		vec4f_t color_intensity = vec4f_t::zero;
		vec4f_t distance_height = vec4f_t::zero;
		f32		height_falloff	= 0.0f;
		f32		max_opacity		= 0.0f;
		u32		type			= 0;
		u32		pad				= 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_fog_t) == 48);

	struct stock_world_renderer_v2_gpu_gi_t
	{
		mat4x4_t previous_view_proj = mat4x4_t::identity;
		u32		 size[2]			= {};
		u32		 reset_history		= 0;
		u32		 pad				= 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_gi_t) == 80);

	struct stock_world_renderer_v2_gpu_post_process_t
	{
		vec4f_t params0 = vec4f_t::zero;
		vec4f_t params1 = vec4f_t::zero;
		vec4f_t params2 = vec4f_t::zero;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_post_process_t) == 48);

	struct stock_world_renderer_v2_gpu_bloom_t
	{
		f32 filter_radius = 0.01f;
		f32 pad[3]		  = {};
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_bloom_t) == 16);

	struct stock_world_renderer_v2_gpu_debug_draw_t
	{
		vec4f_t params = vec4f_t::zero;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_debug_draw_t) == 16);

	/* dedicated pass cbvs (optional / heavy passes) */

	struct stock_world_renderer_v2_gpu_ssao_t
	{
		mat4x4_t view_matrix				 = mat4x4_t::identity;
		vec4f_t	 uv_to_view					 = vec4f_t::zero;
		u32		 full_size[2]				 = {};
		u32		 quarter_size[2]			 = {};
		f32		 inv_full[2]				 = {};
		f32		 depth_unpack[2]			 = {};
		f32		 radius_to_screen			 = 0.0f;
		f32		 negative_inv_radius_squared = 0.0f;
		f32		 bias						 = 0.0f;
		f32		 intensity					 = 0.0f;
		f32		 power						 = 0.0f;
		f32		 blur_sharpness				 = 0.0f;
		f32		 small_scale				 = 0.0f;
		f32		 large_scale				 = 0.0f;
		u32		 num_dirs					 = 0;
		u32		 num_steps					 = 0;
		f32		 random_rot_strength		 = 0.0f;
		f32		 pad						 = 0.0f;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_ssao_t) == 160);

	struct stock_world_renderer_v2_gpu_exposure_t
	{
		post_process_auto_exposure_t settings	   = {};
		u32							 reset_history = 0;
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_exposure_t) == 32);

	struct stock_world_renderer_v2_gpu_tonemap_t
	{
		u32			lpm_control[24][4] = {};
		gpu_index_t exposure_index	   = NULL_GPU_INDEX;
		gpu_index_t lut_index		   = NULL_GPU_INDEX;
		gpu_index_t aces_index		   = NULL_GPU_INDEX;
		u32			lpm_shoulder	   = 0;
		f32			lut_strength	   = 0.0f;
		f32			pad[3]			   = {};
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_tonemap_t) == 416);

	/* scene cbv (master per-frame descriptor table + frame params) */

	struct stock_world_renderer_v2_gpu_scene_t
	{
		gpu_index_t views_buffer		  = NULL_GPU_INDEX;
		gpu_index_t entities_buffer		  = NULL_GPU_INDEX;
		gpu_index_t materials_buffer	  = NULL_GPU_INDEX;
		gpu_index_t mesh_instances_buffer = NULL_GPU_INDEX;

		gpu_index_t static_vertices_buffer	 = NULL_GPU_INDEX;
		gpu_index_t skinned_vertices_buffer	 = NULL_GPU_INDEX;
		gpu_index_t bones_buffer			 = NULL_GPU_INDEX;
		gpu_index_t previous_entities_buffer = NULL_GPU_INDEX;

		gpu_index_t previous_bones_buffer	= NULL_GPU_INDEX;
		gpu_index_t cull_objects_buffer		= NULL_GPU_INDEX;
		gpu_index_t sprite_instances_buffer = NULL_GPU_INDEX;
		gpu_index_t line_buffer				= NULL_GPU_INDEX;

		gpu_index_t line_instances_buffer	  = NULL_GPU_INDEX;
		gpu_index_t particle_emitters_buffer  = NULL_GPU_INDEX;
		gpu_index_t particle_instances_buffer = NULL_GPU_INDEX;
		u32			main_view_index			  = 0;

		u32			view_count			= 0;
		u32			entity_count		= 0;
		gpu_index_t lights_buffer		= NULL_GPU_INDEX;
		gpu_index_t shadow_views_buffer = NULL_GPU_INDEX;

		gpu_index_t reflection_probes_buffer = NULL_GPU_INDEX;
		gpu_index_t diffuse_sh_buffer		 = NULL_GPU_INDEX;
		gpu_index_t cluster_buffer			 = NULL_GPU_INDEX;
		gpu_index_t cluster_buffer_uav		 = NULL_GPU_INDEX;

		gpu_index_t cluster_light_indices_buffer	 = NULL_GPU_INDEX;
		gpu_index_t cluster_light_indices_buffer_uav = NULL_GPU_INDEX;
		gpu_index_t depth_texture					 = NULL_GPU_INDEX;
		gpu_index_t gbuffer_albedo_texture			 = NULL_GPU_INDEX;

		gpu_index_t gbuffer_normal_texture	  = NULL_GPU_INDEX;
		gpu_index_t gbuffer_orm_texture		  = NULL_GPU_INDEX;
		gpu_index_t gbuffer_emissive_texture  = NULL_GPU_INDEX;
		gpu_index_t ambient_occlusion_texture = NULL_GPU_INDEX;

		gpu_index_t lighting_texture	= NULL_GPU_INDEX;
		gpu_index_t brdf_lut_texture	= NULL_GPU_INDEX;
		gpu_index_t gi_diffuse_texture	= NULL_GPU_INDEX;
		gpu_index_t gi_specular_texture = NULL_GPU_INDEX;

		gpu_index_t gi_motion_texture	  = NULL_GPU_INDEX;
		gpu_index_t debug_textures_buffer = NULL_GPU_INDEX;
		gpu_index_t ssao_cbv			  = NULL_GPU_INDEX;
		gpu_index_t exposure_cbv		  = NULL_GPU_INDEX;

		gpu_index_t tonemap_cbv		  = NULL_GPU_INDEX;
		u32			cull_object_count = 0;
		u32			material_count	  = 0;
		u32			flags			  = 0;

		stock_world_renderer_v2_gpu_lighting_t			lighting		  = {};
		stock_world_renderer_v2_gpu_deferred_lighting_t deferred_lighting = {};
		stock_world_renderer_v2_gpu_fog_t				fog				  = {};
		stock_world_renderer_v2_gpu_gi_t				gi				  = {};
		stock_world_renderer_v2_gpu_post_process_t		post_process	  = {};
		stock_world_renderer_v2_gpu_bloom_t				bloom			  = {};
		stock_world_renderer_v2_gpu_debug_draw_t		debug_draw		  = {};
	};

	static_assert(sizeof(stock_world_renderer_v2_gpu_scene_t) == 464);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, view_count) == 64);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, lighting_texture) == 128);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, lighting) == 176);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, deferred_lighting) == 224);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, fog) == 256);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, gi) == 304);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, post_process) == 384);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, bloom) == 432);
	static_assert(offsetof(stock_world_renderer_v2_gpu_scene_t, debug_draw) == 448);
}
