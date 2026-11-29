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

#ifndef SFG_V2_DEFINITIONS_HLSL
#define SFG_V2_DEFINITIONS_HLSL

#include "layout_defines.hlsl"

static const uint SFG_V2_INVALID_GPU_INDEX = 0xffffffffu;

template<typename T>
ConstantBuffer<T> sfg_v2_get_cbv_non_uniform(uint index)
{
	ConstantBuffer<T> b = ResourceDescriptorHeap[NonUniformResourceIndex(index)];
	return b;
}

SamplerState sfg_v2_get_sampler_state_non_uniform(uint index)
{
	SamplerState ss = SamplerDescriptorHeap[NonUniformResourceIndex(index)];
	return ss;
}

SamplerState sfg_v2_smp_linear : static_sampler_linear;
SamplerState sfg_v2_smp_nearest : static_sampler_nearest;
SamplerComparisonState sfg_v2_smp_shadow : static_sampler_shadow_2d;
SamplerComparisonState sfg_v2_smp_shadow_cube : static_sampler_shadow_cube;

/* root constants */

#define SFG_V2_SCENE_CBV  sfg_constant_rp0
#define SFG_V2_VIEW_INDEX sfg_constant_rp1
#define SFG_V2_DRAW_ID    sfg_constant_rp2
#define SFG_V2_PASS0      sfg_constant_rp3
#define SFG_V2_PASS1      sfg_constant_rp4
#define SFG_V2_PASS2      sfg_constant_rp5
#define SFG_V2_PASS3      sfg_constant_rp6

/* views (srv) */

static const uint SFG_V2_VIEW_FLAG_NONE               = 0u;
static const uint SFG_V2_VIEW_FLAG_SAMPLE_REFLECTIONS = 1u << 0;
static const uint SFG_V2_VIEW_FLAG_SAMPLE_FOG         = 1u << 1;

struct sfg_v2_gpu_view
{
	float4x4 view_proj;
	float4x4 view;
	float4x4 inv_view;
	float4x4 inv_view_proj;
	float4 frustum_planes[6];
	float4 camera_pos;
	float4 cluster_depth;
	uint4 cluster_dims;
	float2 viewport_size;
	float2 inv_viewport_size;
	float near_plane;
	float far_plane;
	uint depth_texture_index;
	uint flags;
	uint cluster_buffer_offset;
	uint cluster_light_indices_buffer_offset;
	uint cluster_light_capacity;
	uint pad;
};

/* entities and skinning (srv) */

struct sfg_v2_gpu_entity
{
	column_major float3x4 model;
	column_major float3x3 normal_matrix;
	uint entity_id;
	uint render_id;
	uint flags;
};

struct sfg_v2_gpu_entity_previous
{
	column_major float3x4 model;
};

struct sfg_v2_gpu_bone
{
	column_major float3x4 model;
};

struct sfg_v2_gpu_bone_previous
{
	column_major float3x4 model;
};

/* mesh vertices (srv) */

struct sfg_v2_gpu_vertex
{
	float3 pos;
	uint normal;
	uint tangent;
	float2 uv;
};

struct sfg_v2_gpu_skinned_vertex
{
	float3 pos;
	uint normal;
	uint tangent;
	float2 uv;
	float4 bone_weights;
	uint4 bone_indices;
};

float4 sfg_v2_unpack_direction_10_10_10_2(uint packed)
{
	float3 dir = float3(
		float(packed & 0x3FFu),
		float((packed >> 10u) & 0x3FFu),
		float((packed >> 20u) & 0x3FFu)) * (2.0 / 1023.0) - 1.0;
	float sign = (packed >> 30u) == 0u ? -1.0 : 1.0;
	return float4(dir, sign);
}

/* materials (srv) */

static const uint SFG_V2_MATERIAL_MAX_TEXTURES      = 8u;
static const uint SFG_V2_MATERIAL_FLAG_NONE         = 0u;
static const uint SFG_V2_MATERIAL_FLAG_DOUBLE_SIDED = 1u << 0;
static const uint SFG_V2_MATERIAL_FLAG_ALPHA_CUTOFF = 1u << 1;

struct sfg_v2_gpu_material
{
	uint texture_indices[8];
	uint packed_sampler_indices[4];
	uint parameter_buffer_index;
	uint texture_count;
	uint flags;
	uint pad;
};

uint sfg_v2_get_material_sampler_index(sfg_v2_gpu_material mat, uint slot)
{
	return (mat.packed_sampler_indices[slot >> 1] >> ((slot & 1u) * 16u)) & 0xFFFFu;
}

float4 sfg_v2_sample_material_tex2d(sfg_v2_gpu_material mat, uint slot, float2 uv)
{
	Texture2D tex = sfg_get_texture_non_uniform<Texture2D>(mat.texture_indices[slot]);
	SamplerState smp = sfg_v2_get_sampler_state_non_uniform(sfg_v2_get_material_sampler_index(mat, slot));
	return tex.Sample(smp, uv);
}

/* draws, instances, and gpu culling (srv / uav / indirect) */

static const uint SFG_V2_CULL_OBJECT_FLAG_NONE             = 0u;
static const uint SFG_V2_CULL_OBJECT_FLAG_WORLD_SPACE_AABB = 1u << 0;
static const uint SFG_V2_CULL_OBJECT_FLAG_VIEW_MODEL       = 1u << 1;
static const uint SFG_V2_CULL_OBJECT_FLAG_SKINNED          = 1u << 2;
static const uint SFG_V2_CULL_OBJECT_FLAG_SKIP_CULLING     = 1u << 3;

struct sfg_v2_gpu_cull_object
{
	float3 bounds_center;
	uint entity_index;
	float3 bounds_extents;
	uint material_index;
	uint skinning_index;
	uint vertex_offset;
	uint pass_mask;
	uint flags;
	uint index_count;
	uint start_index;
	int base_vertex;
	uint pso_bucket;
};

struct sfg_v2_gpu_indirect_draw_indexed
{
	uint draw_id;
	uint index_count_per_instance;
	uint instance_count;
	uint start_index_location;
	int base_vertex_location;
	uint start_instance_location;
};

struct sfg_v2_gpu_mesh_instance
{
	uint entity_index;
	uint material_index;
	uint vertex_offset;
	uint skinning_index;
};

struct sfg_v2_gpu_sprite_instance
{
	float2 uv_start;
	float2 uv_size;
	float2 size;
	uint texture_index;
	uint entity_index;
	uint material_index;
	uint entity_id;
	uint is_linear_sample;
	uint pad;
};

struct sfg_v2_gpu_line
{
	float4 points[16];
	float4 start_color;
	float4 end_color;
	float start_width;
	float end_width;
	float texture_tiling;
	float total_length;
	uint point_count;
	uint closed;
	uint entity_id;
	uint entity_index;
};

struct sfg_v2_gpu_line_instance
{
	uint line_index;
	uint material_index;
};

struct sfg_v2_gpu_particle_emitter
{
	float2 uv_start;
	float2 uv_size;
	float aspect;
	float velocity_stretch;
	uint particle_offset;
	uint alignment;
	uint entity_id;
	uint material_index;
	uint pad0;
	uint pad1;
};

struct sfg_v2_gpu_particle_instance
{
	float3 position;
	float rotation;
	float3 velocity;
	float size;
	float4 color;
};

struct sfg_v2_gpu_debug_texture
{
	float4 color;
	float3 position;
	uint texture_index;
	float2 size_px;
	float2 screen_offset;
	uint flags;
	uint3 pad;
};

/* lighting, shadows, and reflections (srv) */

struct sfg_v2_gpu_light
{
	float4 position_range;
	float4 direction_param0;
	float4 right_param1;
	float4 color_intensity;
	uint2 shadow;
	uint cookie_texture_index;
	float cookie_projection_scale;
};

struct sfg_v2_gpu_light_cluster
{
	uint light_offset;
	uint light_count;
	uint overflow;
	uint pad;
};

struct sfg_v2_gpu_shadow_view
{
	float4x4 view_proj;
	float4 params0;
	float4 params1;
	float4 params2;
	uint texture_index;
	uint slice;
	uint filter_radius;
	float cascade_blend_fraction;
};

static const uint SFG_V2_REFLECTION_PROBE_FLAG_NONE   = 0u;
static const uint SFG_V2_REFLECTION_PROBE_FLAG_GLOBAL = 1u << 0;

struct sfg_v2_gpu_reflection_probe
{
	float4 position;
	float4 rotation;
	float4 extents_diffuse_intensity;
	float specular_intensity;
	uint flags;
	uint radiance_texture_index;
	uint specular_texture_index;
	uint diffuse_sh_buffer_index;
	uint diffuse_sh_coefficient_offset;
	uint specular_mip_count;
	uint pad;
};

/* frame sub-blocks (embedded in scene cbv) */

struct sfg_v2_gpu_lighting
{
	float4 ambient_color;
	uint4 light_counts;
	float environment_intensity;
	uint reflection_probe_count;
	uint pad0;
	uint pad1;
};

static const uint SFG_V2_DEBUG_VIEW_NONE            = 0u;
static const uint SFG_V2_DEBUG_VIEW_GI_DIFFUSE      = 1u;
static const uint SFG_V2_DEBUG_VIEW_GI_SPECULAR     = 2u;
static const uint SFG_V2_DEBUG_VIEW_CLUSTER_HEATMAP = 3u;
static const uint SFG_V2_DEBUG_VIEW_ALBEDO          = 4u;
static const uint SFG_V2_DEBUG_VIEW_ORM             = 5u;
static const uint SFG_V2_DEBUG_VIEW_OCCLUSION       = 6u;
static const uint SFG_V2_DEBUG_VIEW_ROUGHNESS       = 7u;
static const uint SFG_V2_DEBUG_VIEW_METALLIC        = 8u;
static const uint SFG_V2_DEBUG_VIEW_DEPTH           = 9u;
static const uint SFG_V2_DEBUG_VIEW_NORMALS_WORLD   = 10u;
static const uint SFG_V2_DEBUG_VIEW_EMISSIVE        = 11u;
static const uint SFG_V2_DEBUG_VIEW_MOTION_VECTORS  = 12u;

struct sfg_v2_gpu_deferred_lighting
{
	float4 gi_ambient_color;
	uint debug_view;
	float gi_diffuse_intensity;
	float gi_specular_intensity;
	float gi_probe_contribution;
};

struct sfg_v2_gpu_fog
{
	float4 color_intensity;
	float4 distance_height;
	float height_falloff;
	float max_opacity;
	uint type;
	uint pad;
};

struct sfg_v2_gpu_gi
{
	float4x4 previous_view_proj;
	uint2 size;
	uint reset_history;
	uint pad;
};

struct sfg_v2_gpu_post_process
{
	float4 params0;
	float4 params1;
	float4 params2;
};

struct sfg_v2_gpu_bloom
{
	float filter_radius;
	float3 pad;
};

struct sfg_v2_gpu_debug_draw
{
	float4 params;
};

/* dedicated pass cbvs (optional / heavy passes) */

struct sfg_v2_gpu_ssao
{
	float4x4 view_matrix;
	float4 uv_to_view;
	uint2 full_size;
	uint2 quarter_size;
	float2 inv_full;
	float2 depth_unpack;
	float radius_to_screen;
	float negative_inv_radius_squared;
	float bias;
	float intensity;
	float power;
	float blur_sharpness;
	float small_scale;
	float large_scale;
	uint num_dirs;
	uint num_steps;
	float random_rot_strength;
	float pad;
};

struct sfg_v2_gpu_exposure
{
	float min_ev;
	float max_ev;
	float low_percentile;
	float high_percentile;
	float brighten_speed;
	float darken_speed;
	float middle_gray;
	uint reset_history;
};

struct sfg_v2_gpu_tonemap
{
	uint4 lpm_control[24];
	uint exposure_index;
	uint lut_index;
	uint aces_index;
	uint lpm_shoulder;
	float lut_strength;
	float3 pad;
};

/* scene cbv (master per-frame descriptor table + frame params) */

struct sfg_v2_gpu_scene
{
	uint views_buffer;
	uint entities_buffer;
	uint materials_buffer;
	uint mesh_instances_buffer;

	uint static_vertices_buffer;
	uint skinned_vertices_buffer;
	uint bones_buffer;
	uint previous_entities_buffer;

	uint previous_bones_buffer;
	uint cull_objects_buffer;
	uint sprite_instances_buffer;
	uint line_buffer;

	uint line_instances_buffer;
	uint particle_emitters_buffer;
	uint particle_instances_buffer;
	uint main_view_index;

	uint view_count;
	uint entity_count;
	uint lights_buffer;
	uint shadow_views_buffer;

	uint reflection_probes_buffer;
	uint diffuse_sh_buffer;
	uint cluster_buffer;
	uint cluster_buffer_uav;

	uint cluster_light_indices_buffer;
	uint cluster_light_indices_buffer_uav;
	uint depth_texture;
	uint gbuffer_albedo_texture;

	uint gbuffer_normal_texture;
	uint gbuffer_orm_texture;
	uint gbuffer_emissive_texture;
	uint ambient_occlusion_texture;

	uint lighting_texture;
	uint brdf_lut_texture;
	uint gi_diffuse_texture;
	uint gi_specular_texture;

	uint gi_motion_texture;
	uint debug_textures_buffer;
	uint ssao_cbv;
	uint exposure_cbv;

	uint tonemap_cbv;
	uint cull_object_count;
	uint material_count;
	uint flags;

	sfg_v2_gpu_lighting lighting;
	sfg_v2_gpu_deferred_lighting deferred_lighting;
	sfg_v2_gpu_fog fog;
	sfg_v2_gpu_gi gi;
	sfg_v2_gpu_post_process post_process;
	sfg_v2_gpu_bloom bloom;
	sfg_v2_gpu_debug_draw debug_draw;
};

#endif
