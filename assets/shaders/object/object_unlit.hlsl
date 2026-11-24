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
#include "render_pass_defines.hlsl"
#include "fog.hlsl"

SFG_MATERIAL_TEXTURE("albedo", sfg_texture2d)
SFG_MATERIAL_TEXTURE("emissive", sfg_texture2d)
SFG_MATERIAL_SAMPLER("albedo")
SFG_MATERIAL_SAMPLER("emissive")
SFG_MATERIAL_PARAM_VEC4("base_color_factor", sfg_color)
SFG_MATERIAL_PARAM_VEC4("emissive_factor", sfg_color_hdr)
SFG_MATERIAL_PARAM_F32("alpha_cutoff", 0.5, 0.0, 1.0)
SFG_MATERIAL_PARAM_VEC4("albedo_tiling_offset", sfg_pack_uint2)
SFG_MATERIAL_PARAM_VEC4("emissive_tiling_offset", sfg_pack_uint2)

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

struct vs_output
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 world_pos : TEXCOORD1;
#ifdef WRITE_ID
    nointerpolation uint entity_id : TEXCOORD2;
#endif
};

vs_output VSMain(vs_input IN, uint instance_id : SV_InstanceID)
{
    vs_output OUT;
    render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
    StructuredBuffer<gpu_entity> entity_buffer = sfg_get_ssbo<gpu_entity>(SFG_RENDER_PASS_ENTITIES);

    StructuredBuffer<mesh_instance_data> instances = sfg_get_ssbo<mesh_instance_data>(SFG_RENDER_PASS_MESH_INSTANCES);
    mesh_instance_data instance = instances[sfg_constant_obj0 + instance_id];
    gpu_entity entity = entity_buffer[instance.entity_index];
    float4 obj_pos;

#ifdef USE_SKINNING

    StructuredBuffer<gpu_bone> bone_buffer = sfg_get_ssbo<gpu_bone>(SFG_RENDER_PASS_BONES);

    float4 skinned_pos = float4(0, 0, 0, 0);

    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        uint bone_index = instance.skinning_index + IN.bone_indices[i];
        float weight = IN.bone_weights[i];
        float4x4 bone_mat = bone_buffer[bone_index].bone;
        skinned_pos += mul(bone_mat, float4(IN.pos, 1.0)) * weight;
    }

    obj_pos = skinned_pos;
#else
    obj_pos = float4(IN.pos, 1.0);
#endif

    float3 world_pos = mul(entity.model, obj_pos);
    OUT.pos = mul(view_data.view_proj, float4(world_pos, 1.0));
#if !defined(USE_ZPREPASS) || defined(USE_ALPHA_CUTOFF)
    OUT.uv = IN.uv;
#else
    OUT.uv = 0.0;
#endif
#ifdef WRITE_ID
    OUT.entity_id = instance.entity_id;
#endif
    OUT.world_pos = world_pos;

    return OUT;
}

struct material_data
{
    float4 base_color_factor;
    float4 emissive_factor;
    float alpha_cutoff;
    uint2 albedo_tiling_offset;
    uint2 emissive_tiling_offset;
};

float4 sample_albedo(vs_output IN, material_data mat_data)
{
    Texture2D tex_albedo = sfg_get_texture<Texture2D>(sfg_constant_mat1);
    SamplerState sampler_albedo = sfg_get_sampler_state(sfg_constant_mat3);
    float2 tiling = unpack_half2x16(mat_data.albedo_tiling_offset.x);
    float2 offset = unpack_half2x16(mat_data.albedo_tiling_offset.y);

    return tex_albedo.Sample(sampler_albedo, IN.uv * tiling + offset) * mat_data.base_color_factor;
}

float3 sample_emissive(vs_output IN, material_data mat_data)
{
    Texture2D tex_emissive = sfg_get_texture<Texture2D>(sfg_constant_mat2);
    SamplerState sampler_emissive = sfg_get_sampler_state(sfg_constant_mat4);
    float2 tiling = unpack_half2x16(mat_data.emissive_tiling_offset.x);
    float2 offset = unpack_half2x16(mat_data.emissive_tiling_offset.y);

    return tex_emissive.Sample(sampler_emissive, IN.uv * tiling + offset).rgb * mat_data.emissive_factor.rgb;
}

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
};

ps_output PSMain(vs_output IN)
{
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);
    float4 albedo = sample_albedo(IN, mat_data);

#ifdef USE_ALPHA_CUTOFF
    if (albedo.a < mat_data.alpha_cutoff)
        discard;
#endif

    ps_output OUT;
    OUT.rt0 = float4(albedo.rgb, 1.0);
    OUT.rt1 = float4(oct_encode(float3(0.0, 1.0, 0.0)), 0.0, 0.0);
    OUT.rt2 = float4(1.0, 1.0, 0.0, 1.0);
    OUT.rt3 = float4(albedo.rgb + sample_emissive(IN, mat_data), 1.0);

    return OUT;
}

#else

float4 PSMain(vs_output IN) : SV_TARGET
{
    render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
    render_pass_data_fog fog_data = sfg_get_cbv<render_pass_data_fog>(SFG_RENDER_PASS_FOG);
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);
    float4 albedo = sample_albedo(IN, mat_data);

#ifdef USE_ALPHA_CUTOFF
    if (albedo.a < mat_data.alpha_cutoff)
        discard;
#endif

    float3 final_color = albedo.rgb + sample_emissive(IN, mat_data);

    if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_FOG) != 0)
        final_color = apply_fog(final_color, IN.world_pos, view_data.camera_pos.xyz, fog_data);

    return float4(final_color, albedo.a);
}

#endif
