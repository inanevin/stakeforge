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

#include "sprite/sprite_common.hlsl"
#include "lighting/light.hlsl"
#include "lighting/clustered_lighting.hlsl"

SFG_MATERIAL_PARAM_VEC4("tint", sfg_color)
SFG_MATERIAL_PARAM_F32("alpha_cutoff", 0.5, 0.0, 1.0)

SamplerComparisonState smp_shadow : static_sampler_shadow_2d;
SamplerComparisonState smp_shadow_cube : static_sampler_shadow_cube;

#ifdef USE_SELECTION

float4 PSMain(vs_output IN) : SV_TARGET
{
    sample_sprite(IN);
    return float4(1.0, 1.0, 1.0, 1.0);
}

#elif defined(WRITE_ID)

uint PSMain(vs_output IN) : SV_TARGET
{
    sample_sprite(IN);
    return IN.entity_id;
}

#elif defined(USE_ZPREPASS)

void PSMain(vs_output IN)
{
    sample_sprite(IN);
}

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

ps_output PSMain(vs_output IN)
{
    material_data mat_data = sfg_get_cbv<material_data>(sfg_constant_mat0);
    float4 color = sample_sprite(IN);

    if (color.a < mat_data.alpha_cutoff)
        discard;

    ps_output OUT;
    OUT.rt0 = float4(color.rgb, 1.0);
    OUT.rt1 = float4(oct_encode(IN.world_normal), 0.0, 0.0);
    OUT.rt2 = float4(1.0, 1.0, 0.0, 0.0);
    OUT.rt3 = float4(0.0, 0.0, 0.0, 1.0);
#ifdef SFG_GI_FEEDBACK
    OUT.motion = get_motion_vector(IN.current_clip, IN.previous_clip);
#endif
    return OUT;
}

#else

float4 PSMain(vs_output IN) : SV_TARGET
{
    render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
    render_pass_data_lighting lighting_data = sfg_get_cbv<render_pass_data_lighting>(SFG_RENDER_PASS_LIGHTING);
    render_pass_data_fog fog_data = sfg_get_cbv<render_pass_data_fog>(SFG_RENDER_PASS_FOG);
    StructuredBuffer<gpu_light> light_buffer = sfg_get_ssbo<gpu_light>(lighting_data.light_buffer_index);
    StructuredBuffer<gpu_shadow_view> shadow_buffer = sfg_get_ssbo<gpu_shadow_view>(lighting_data.shadow_buffer_index);
    StructuredBuffer<gpu_reflection_probe> reflection_probe_buffer = sfg_get_ssbo<gpu_reflection_probe>(lighting_data.reflection_probe_buffer_index);
    StructuredBuffer<gpu_light_cluster> cluster_buffer = sfg_get_ssbo<gpu_light_cluster>(lighting_data.cluster_buffer_index);
    StructuredBuffer<uint> cluster_light_indices = sfg_get_ssbo<uint>(lighting_data.cluster_light_indices_buffer_index);
    float4 color = sample_sprite(IN);
    float view_depth = abs(mul(view_data.view, float4(IN.world_pos, 1.0)).z);
    uint cluster_index = view_data.cluster_buffer_offset + get_light_cluster_index((uint2)IN.pos.xy, view_depth, view_data.cluster_dims, view_data.cluster_depth);
    gpu_light_cluster cluster = cluster_buffer[cluster_index];

    surface_lighting_data surface;
    surface.world_pos = IN.world_pos;
    surface.view_direction = normalize(view_data.camera_pos.xyz - IN.world_pos);
    surface.normal = IN.world_normal;
    surface.albedo = color.rgb;
    surface.ambient_occlusion = 1.0;
    surface.roughness = 1.0;
    surface.metallic = 0.0;

    render_pass_data_view main_view_data = sfg_get_cbv<render_pass_data_view>(lighting_data.main_view_data_index);
    scene_lighting_data scene;
    scene.view = main_view_data.view;
    scene.light_counts = lighting_data.light_counts;

    float3 final_color = lighting_data.ambient_color.rgb * color.rgb;
    final_color += evaluate_clustered_scene_lighting(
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
        final_color += evaluate_reflection_probe_lighting(
            surface,
            reflection_probe_buffer,
            lighting_data.reflection_probe_count,
            lighting_data.brdf_lut_index,
            0.0.xx,
            false,
            smp_linear).color;
    }

    if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_FOG) != 0)
        final_color = apply_fog(final_color, IN.world_pos, view_data.camera_pos.xyz, fog_data);

    return float4(final_color, color.a);
}

#endif
