// -------------------------------------------------------------------------------------------------------------------------------------------------------------------------
//  This file is a part of: Stakeforge Engine
//  https://github.com/inanevin/StakeforgeEngine
//  
//  Author: Inan Evin
//  http://www.inanevin.com
//  
//  Copyright (c) [2025-] [Inan Evin]
//  
//  Stakeforge is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, version 3 of the License.
//
//  Stakeforge is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with Stakeforge. If not, see <https://www.gnu.org/licenses/>.
//
//  As an additional permission under section 7 of GPLv3, the copyright
//  holders grant the Stakeforge Game Linking Exception, version 1.0,
//  in GAME-LINKING-EXCEPTION.md.
// -------------------------------------------------------------------------------------------------------------------------------------------------------------------------

#include "layout_defines.hlsl"
#include "packing_utils.hlsl"
#include "entity.hlsl"
#include "normal.hlsl"
#include "bone.hlsl"
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
#include "motion.hlsl"
#endif
#include "render_pass_defines.hlsl"
#include "lighting/light.hlsl"
#include "lighting/clustered_lighting.hlsl"
#include "fog.hlsl"

SFG_MATERIAL_TEXTURE("albedo", sfg_texture2d)
SFG_MATERIAL_TEXTURE("normal", sfg_texture2d)
SFG_MATERIAL_TEXTURE("orm", sfg_texture2d)
SFG_MATERIAL_TEXTURE("emissive", sfg_texture2d)
SFG_MATERIAL_SAMPLER("albedo")
SFG_MATERIAL_SAMPLER("normal")
SFG_MATERIAL_SAMPLER("orm")
SFG_MATERIAL_SAMPLER("emissive")
SFG_MATERIAL_PARAM_VEC4("base_color_factor", sfg_color)
SFG_MATERIAL_PARAM_VEC4("emissive_factor", sfg_color_hdr)
SFG_MATERIAL_PARAM_F32("ao_multiplier", 1.0, 0.0, 1.0)
SFG_MATERIAL_PARAM_F32("roughness_multiplier", 1.0, 0.0, 1.0)
SFG_MATERIAL_PARAM_F32("metallic_multiplier", 1.0, 0.0, 1.0)
SFG_MATERIAL_PARAM_F32("normal_strength", 1.0, 0.0, 2.0)
SFG_MATERIAL_PARAM_F32("alpha_cutoff", 0.5, 0.0, 1.0)
SFG_MATERIAL_PARAM_VEC4("albedo_tiling_offset", sfg_pack_uint2)
SFG_MATERIAL_PARAM_VEC4("normal_tiling_offset", sfg_pack_uint2)
SFG_MATERIAL_PARAM_VEC4("orm_tiling_offset", sfg_pack_uint2)
SFG_MATERIAL_PARAM_VEC4("emissive_tiling_offset", sfg_pack_uint2)

SamplerComparisonState smp_shadow : static_sampler_shadow_2d;
SamplerComparisonState smp_shadow_cube : static_sampler_shadow_cube;
SamplerState smp_linear : static_sampler_linear;

#ifdef USE_SKINNING

struct vs_input
{
    float3 pos : POSITION;
#ifndef USE_ZPREPASS
    float3 normal : NORMAL0;
    float4 tangent : TANGENT0;
#endif
#if !defined(USE_ZPREPASS) || defined(USE_ALPHA_CUTOFF)
    float2 uv : TEXCOORD0;
#endif
    float4 bone_weights : BLENDWEIGHT0;
    uint4 bone_indices : BLENDINDICES0;
};

#else

struct vs_input
{
    float3 pos : POSITION;
#ifndef USE_ZPREPASS
    float3 normal : NORMAL0;
    float4 tangent : TANGENT0;
#endif
#if !defined(USE_ZPREPASS) || defined(USE_ALPHA_CUTOFF)
    float2 uv : TEXCOORD0;
#endif
};

#endif

#ifdef USE_ZPREPASS

struct vs_output
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

#else

struct vs_output
{
    float4 pos : SV_POSITION;
    float3 world_pos : TEXCOORD0;
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
    float4 current_clip : TEXCOORD6;
    float4 previous_clip : TEXCOORD7;
#endif
    float3 world_norm : TEXCOORD1;
    float3 world_tan : TEXCOORD2;
    float3 world_bit : TEXCOORD3;
    float2 uv : TEXCOORD4;
#ifdef WRITE_ID
    nointerpolation uint entity_id : TEXCOORD5;
#endif
};

#endif

vs_output VSMain(vs_input IN, uint instance_id : SV_InstanceID)
{
    vs_output OUT;
    render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
    StructuredBuffer<gpu_entity> entity_buffer = sfg_get_ssbo<gpu_entity>(SFG_RENDER_PASS_ENTITIES);

    StructuredBuffer<mesh_instance_data> instances = sfg_get_ssbo<mesh_instance_data>(SFG_RENDER_PASS_MESH_INSTANCES);
    mesh_instance_data instance = instances[sfg_constant_obj0 + instance_id];
    gpu_entity entity = entity_buffer[instance.entity_index];

#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
    gi_prepare_data gi_data = sfg_get_cbv<gi_prepare_data>(SFG_RENDER_PASS_GI);
    StructuredBuffer<gpu_entity_previous> previous_entities = sfg_get_ssbo<gpu_entity_previous>(gi_data.previous_entities);
    float4 previous_obj_pos = float4(IN.pos, 1.0);
#endif

    float4 obj_pos;
#ifndef USE_ZPREPASS
    float3 obj_norm;
    float3 obj_tan;
#endif

#ifdef USE_SKINNING

    StructuredBuffer<gpu_bone> bone_buffer = sfg_get_ssbo<gpu_bone>(SFG_RENDER_PASS_BONES);

    float4 skinned_pos = float4(0, 0, 0, 0);
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
    StructuredBuffer<gpu_bone_previous> previous_bones = sfg_get_ssbo<gpu_bone_previous>(gi_data.previous_bones);
    previous_obj_pos = 0.0;
#endif
#ifndef USE_ZPREPASS
    float3 skinned_normal = float3(0, 0, 0);
    float3 skinned_tangent = float3(0, 0, 0);
#endif

    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        uint bone_index = instance.skinning_index + IN.bone_indices[i];
        float weight = IN.bone_weights[i];
        float4x4 bone_mat = bone_buffer[bone_index].bone;

        skinned_pos += mul(bone_mat, float4(IN.pos, 1.0)) * weight;
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
        previous_obj_pos.xyz += mul(previous_bones[bone_index].bone, float4(IN.pos, 1.0)) * weight;
        previous_obj_pos.w += weight;
#endif
#ifndef USE_ZPREPASS
        skinned_normal += mul((float3x3)bone_mat, IN.normal * 2.0 - 1.0) * weight;
        skinned_tangent += mul((float3x3)bone_mat, IN.tangent.xyz * 2.0 - 1.0) * weight;
#endif
    }

    obj_pos = skinned_pos;
#ifndef USE_ZPREPASS
    obj_norm = skinned_normal;
    obj_tan = skinned_tangent;
#endif
#else
    obj_pos = float4(IN.pos, 1.0);
#ifndef USE_ZPREPASS
    obj_norm = IN.normal * 2.0 - 1.0;
    obj_tan = IN.tangent.xyz * 2.0 - 1.0;
#endif
#endif

    float3 world_pos = mul(entity.model, obj_pos);
    OUT.pos = mul(view_data.view_proj, float4(world_pos, 1.0));
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
    float3 previous_world_pos = mul(previous_entities[instance.entity_index].model, previous_obj_pos);
    OUT.current_clip = OUT.pos;
    OUT.previous_clip = gi_data.reset_history != 0 ? OUT.pos : mul(gi_data.previous_view_proj, float4(previous_world_pos, 1.0));
#endif
#if !defined(USE_ZPREPASS) || defined(USE_ALPHA_CUTOFF)
    OUT.uv = IN.uv;
#else
    OUT.uv = 0.0;
#endif
#ifdef WRITE_ID
    OUT.entity_id = instance.entity_id;
#endif

#ifndef USE_ZPREPASS
    float3 world_normal = normalize(mul(entity.normal_matrix, obj_norm));
    float3 world_tangent = normalize(mul(entity.normal_matrix, obj_tan));
    world_tangent = normalize(world_tangent - world_normal * dot(world_normal, world_tangent));

    OUT.world_pos = world_pos;
    OUT.world_norm = world_normal;
    OUT.world_tan = world_tangent;
    OUT.world_bit = normalize(cross(world_normal, world_tangent)) * (IN.tangent.w * 2.0 - 1.0);
#endif

    return OUT;
}

struct material_data
{
    float4 base_color_factor;
    float4 emissive_factor;
    float ao_multiplier;
    float roughness_multiplier;
    float metallic_multiplier;
    float normal_strength;
    float alpha_cutoff;
    uint2 albedo_tiling_offset;
    uint2 normal_tiling_offset;
    uint2 orm_tiling_offset;
    uint2 emissive_tiling_offset;
};

float4 sample_albedo(vs_output IN, material_data mat_data)
{
    Texture2D tex_albedo = sfg_get_texture<Texture2D>(sfg_constant_mat1);
    SamplerState sampler_albedo = sfg_get_sampler_state(sfg_constant_mat5);
    float2 tiling = unpack_half2x16(mat_data.albedo_tiling_offset.x);
    float2 offset = unpack_half2x16(mat_data.albedo_tiling_offset.y);

    return tex_albedo.Sample(sampler_albedo, IN.uv * tiling + offset) * mat_data.base_color_factor;
}

#ifndef USE_ZPREPASS

struct material_surface
{
    float4 albedo;
    float3 normal;
    float3 emissive;
    float ambient_occlusion;
    float roughness;
    float metallic;
};

material_surface sample_material_surface(vs_output IN, material_data mat_data, bool is_front_face)
{
    Texture2D tex_normal = sfg_get_texture<Texture2D>(sfg_constant_mat2);
    Texture2D tex_orm = sfg_get_texture<Texture2D>(sfg_constant_mat3);
    Texture2D tex_emissive = sfg_get_texture<Texture2D>(sfg_constant_mat4);
    SamplerState sampler_normal = sfg_get_sampler_state(sfg_constant_mat6);
    SamplerState sampler_orm = sfg_get_sampler_state(sfg_constant_mat7);
    SamplerState sampler_emissive = sfg_get_sampler_state(sfg_constant_mat8);

    float2 normal_tiling = unpack_half2x16(mat_data.normal_tiling_offset.x);
    float2 normal_offset = unpack_half2x16(mat_data.normal_tiling_offset.y);
    float2 orm_tiling = unpack_half2x16(mat_data.orm_tiling_offset.x);
    float2 orm_offset = unpack_half2x16(mat_data.orm_tiling_offset.y);
    float2 emissive_tiling = unpack_half2x16(mat_data.emissive_tiling_offset.x);
    float2 emissive_offset = unpack_half2x16(mat_data.emissive_tiling_offset.y);

    float3 tangent_normal = tex_normal.Sample(sampler_normal, IN.uv * normal_tiling + normal_offset).xyz * 2.0 - 1.0;
    float2 normal_xy = tangent_normal.xy * mat_data.normal_strength;
    tangent_normal = float3(normal_xy, sqrt(saturate(1.0 - dot(normal_xy, normal_xy))));

    float3x3 tbn = float3x3(IN.world_tan, IN.world_bit, IN.world_norm);
    float3 orm = tex_orm.Sample(sampler_orm, IN.uv * orm_tiling + orm_offset).rgb;

    material_surface surface;
    surface.albedo = sample_albedo(IN, mat_data);
    surface.normal = normalize(mul(tangent_normal, tbn));
    surface.normal = is_front_face ? surface.normal : -surface.normal;
    surface.emissive = tex_emissive.Sample(sampler_emissive, IN.uv * emissive_tiling + emissive_offset).rgb * mat_data.emissive_factor.rgb;
    surface.ambient_occlusion = saturate(orm.r * mat_data.ao_multiplier);
    surface.roughness = saturate(orm.g * mat_data.roughness_multiplier);
    surface.metallic = saturate(orm.b * mat_data.metallic_multiplier);

    return surface;
}

#endif

#ifdef USE_SELECTION

float4 PSMain(vs_output IN) : SV_TARGET
{
#ifdef USE_ALPHA_CUTOFF
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);

    if (sample_albedo(IN, mat_data).a < mat_data.alpha_cutoff)
        discard;
#endif

    return float4(1.0, 1.0, 1.0, 1.0);
}

#elif defined(WRITE_ID)

uint PSMain(vs_output IN) : SV_TARGET
{
#ifdef USE_ALPHA_CUTOFF
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);

    if (sample_albedo(IN, mat_data).a < mat_data.alpha_cutoff)
        discard;
#endif

    return IN.entity_id;
}

#elif defined(USE_ZPREPASS)

#ifdef USE_ALPHA_CUTOFF
void PSMain(vs_output IN)
{
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);

    if (sample_albedo(IN, mat_data).a < mat_data.alpha_cutoff)
        discard;
}
#endif

#elif defined(USE_GBUFFER)

struct ps_output
{
    float4 rt0 : SV_Target0;
    float4 rt1 : SV_Target1;
    float4 rt2 : SV_Target2;
    float4 rt3 : SV_Target3;
#ifdef SFG_GI_FEEDBACK
    float2 motion : SV_Target4;
#endif
};

ps_output PSMain(vs_output IN, bool is_front_face : SV_IsFrontFace)
{
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);
    material_surface surface = sample_material_surface(IN, mat_data, is_front_face);

#ifdef USE_ALPHA_CUTOFF
    if (surface.albedo.a < mat_data.alpha_cutoff)
        discard;
#endif

    ps_output OUT;
    OUT.rt0 = float4(surface.albedo.rgb, 1.0);
    OUT.rt1 = float4(oct_encode(surface.normal), 0.0, 0.0);
    OUT.rt2 = float4(surface.ambient_occlusion, surface.roughness, surface.metallic, 0.0);
    OUT.rt3 = float4(surface.emissive, 1.0);

#ifdef SFG_GI_FEEDBACK
    OUT.motion = get_motion_vector(IN.current_clip, IN.previous_clip);
#endif
    return OUT;
}

#else

float4 PSMain(vs_output IN, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
    render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
    render_pass_data_lighting lighting_data = sfg_get_cbv<render_pass_data_lighting>(SFG_RENDER_PASS_LIGHTING);
    render_pass_data_fog fog_data = sfg_get_cbv<render_pass_data_fog>(SFG_RENDER_PASS_FOG);
    StructuredBuffer<gpu_light> light_buffer = sfg_get_ssbo<gpu_light>(lighting_data.light_buffer_index);
    StructuredBuffer<gpu_shadow_view> shadow_buffer = sfg_get_ssbo<gpu_shadow_view>(lighting_data.shadow_buffer_index);
    StructuredBuffer<gpu_reflection_probe> reflection_probe_buffer = sfg_get_ssbo<gpu_reflection_probe>(lighting_data.reflection_probe_buffer_index);
    StructuredBuffer<gpu_light_cluster> cluster_buffer = sfg_get_ssbo<gpu_light_cluster>(lighting_data.cluster_buffer_index);
    StructuredBuffer<uint> cluster_light_indices = sfg_get_ssbo<uint>(lighting_data.cluster_light_indices_buffer_index);
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);
    material_surface material = sample_material_surface(IN, mat_data, is_front_face);

#ifdef USE_ALPHA_CUTOFF
    if (material.albedo.a < mat_data.alpha_cutoff)
        discard;
#endif

    float view_depth = abs(mul(view_data.view, float4(IN.world_pos, 1.0)).z);
    uint cluster_index = view_data.cluster_buffer_offset + get_light_cluster_index((uint2)IN.pos.xy, view_depth, view_data.cluster_dims, view_data.cluster_depth);
    gpu_light_cluster cluster = cluster_buffer[cluster_index];

    surface_lighting_data surface;
    surface.world_pos = IN.world_pos;
    surface.view_direction = normalize(view_data.camera_pos.xyz - IN.world_pos);
    surface.normal = material.normal;
    surface.albedo = material.albedo.rgb;
    surface.ambient_occlusion = material.ambient_occlusion;
    surface.roughness = material.roughness;
    surface.metallic = material.metallic;

    render_pass_data_view main_view_data = sfg_get_cbv<render_pass_data_view>(lighting_data.main_view_data_index);
    scene_lighting_data scene;
    scene.view = main_view_data.view;
    scene.light_counts = lighting_data.light_counts;

    float3 lighting = lighting_data.ambient_color.rgb * material.albedo.rgb * material.ambient_occlusion;
    lighting += evaluate_clustered_scene_lighting(
        surface,
        scene,
        light_buffer,
        shadow_buffer,
        cluster_light_indices,
        cluster.light_offset,
        cluster.light_count,
        smp_shadow,
        smp_shadow_cube,
        smp_linear).color;

    if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_REFLECTIONS) != 0)
    {
        lighting += evaluate_reflection_probe_lighting(
            surface,
            reflection_probe_buffer,
            lighting_data.reflection_probe_count,
            lighting_data.brdf_lut_index,
            0.0.xx,
            false,
            smp_linear).color;
    }

    float3 final_color = lighting + material.emissive;

    if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_FOG) != 0)
        final_color = apply_fog(final_color, IN.world_pos, view_data.camera_pos.xyz, fog_data);

    return float4(final_color, material.albedo.a);
}

#endif
