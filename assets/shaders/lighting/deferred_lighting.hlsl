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
#include "render_pass_defines.hlsl"
#include "depth.hlsl"
#include "lighting/light.hlsl"
#include "lighting/clustered_lighting.hlsl"
#include "normal.hlsl"
#include "fog.hlsl"

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
};

struct ps_output
{
    float4 color : SV_TARGET0;
#ifdef SFG_GI_FEEDBACK
    float4 feedback : SV_TARGET1;
#endif
};

SamplerState smp_nearest : static_sampler_nearest;
SamplerState smp_linear : static_sampler_linear;
SamplerComparisonState smp_shadow : static_sampler_shadow_2d;
SamplerComparisonState smp_shadow_cube : static_sampler_shadow_cube;

/*
static const float SFG_SKYBOX_PREFILTER_MAX_LOD = 7.0;

float3 get_sky_color(uint skybox_radiance, float2 uv, render_pass_data_lighting rp_data)
{
	if (skybox_radiance == SFG_INVALID_GPU_INDEX)
		return float3(0.0, 0.0, 0.0);

	TextureCube tex_skybox_radiance = sfg_get_texture<TextureCube>(skybox_radiance);
	const float3 far_world			 = reconstruct_world_position(uv, 0.0, rp_data.inv_view_proj);
	const float3 ray_dir			 = normalize(far_world - rp_data.camera_pos.xyz);
	return tex_skybox_radiance.SampleLevel(smp_linear, ray_dir, 0).rgb * rp_data.skybox_params.x * rp_data.skybox_params.y;
}

float3 fresnel_schlick_roughness(float cos_theta, float3 f0, float roughness)
{
	const float3 f90 = max(float3(1.0 - roughness, 1.0 - roughness, 1.0 - roughness), f0);
	return f0 + (f90 - f0) * pow(1.0 - saturate(cos_theta), 5.0);
}

float3 get_sky_lighting(uint skybox_irradiance, uint skybox_prefilter, uint skybox_brdf_lut, float3 N, float3 V, float3 albedo, float ao, float roughness, float metallic, render_pass_data_lighting rp_data)
{
	if (skybox_irradiance == SFG_INVALID_GPU_INDEX || skybox_prefilter == SFG_INVALID_GPU_INDEX || skybox_brdf_lut == SFG_INVALID_GPU_INDEX)
		return albedo * ao;

	TextureCube tex_skybox_irradiance = sfg_get_texture<TextureCube>(skybox_irradiance);
	TextureCube tex_skybox_prefilter	 = sfg_get_texture<TextureCube>(skybox_prefilter);
	Texture2D	tex_skybox_brdf_lut	 = sfg_get_texture<Texture2D>(skybox_brdf_lut);

	const float3 F0			 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
	const float	 NdotV		 = saturate(dot(N, V));
	const float3 F			 = fresnel_schlick_roughness(NdotV, F0, roughness);
	const float3 kD			 = (1.0 - F) * (1.0 - metallic);
	const float3 irradiance	 = tex_skybox_irradiance.SampleLevel(smp_linear, N, 0).rgb;
	const float3 diffuse	 = irradiance * albedo;
	const float3 R			 = reflect(-V, N);
	const float3 prefiltered = tex_skybox_prefilter.SampleLevel(smp_linear, R, roughness * SFG_SKYBOX_PREFILTER_MAX_LOD).rgb;
	const float2 brdf		 = tex_skybox_brdf_lut.SampleLevel(smp_linear, float2(NdotV, roughness), 0).rg;
	const float3 specular	 = prefiltered * (F * brdf.x + brdf.y);

	return (kD * diffuse * ao + specular) * rp_data.skybox_params.x * rp_data.skybox_params.y;
}
*/

vs_output VSMain(uint vertex_id : SV_VertexID)
{
	vs_output output;

	float2 pos;
	if (vertex_id == 0)
		pos = float2(-1.0, -1.0);
	else if (vertex_id == 1)
		pos = float2(-1.0, 3.0);
	else
		pos = float2(3.0, -1.0);

	output.pos = float4(pos, 0.0, 1.0);
	output.uv	= pos * float2(0.5, -0.5) + 0.5;
	return output;
}

ps_output PSMain(vs_output input)
{
    ps_output output = (ps_output)0;
    output.color.a = 1.0;
	render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
	render_pass_data_lighting lighting_data = sfg_get_cbv<render_pass_data_lighting>(SFG_RENDER_PASS_LIGHTING);
	render_pass_data_deferred_lighting deferred_data = sfg_get_cbv<render_pass_data_deferred_lighting>(SFG_RENDER_PASS_SPECIFIC);
	render_pass_data_fog fog_data = sfg_get_cbv<render_pass_data_fog>(SFG_RENDER_PASS_FOG);

	Texture2D tex_gbuffer_color	 = sfg_get_texture<Texture2D>(deferred_data.gbuffer_albedo_index);
	Texture2D tex_gbuffer_normal	 = sfg_get_texture<Texture2D>(deferred_data.gbuffer_normal_index);
	Texture2D tex_gbuffer_orm	 = sfg_get_texture<Texture2D>(deferred_data.gbuffer_orm_index);
	Texture2D tex_gbuffer_emissive = sfg_get_texture<Texture2D>(deferred_data.gbuffer_emissive_index);
	Texture2D tex_gbuffer_depth	 = sfg_get_texture<Texture2D>(view_data.depth_texture_index);
	Texture2D tex_ao				 = sfg_get_texture<Texture2D>(deferred_data.ambient_occlusion_index);
	StructuredBuffer<gpu_light> light_buffer = sfg_get_ssbo<gpu_light>(lighting_data.light_buffer_index);
	StructuredBuffer<gpu_shadow_view> shadow_buffer = sfg_get_ssbo<gpu_shadow_view>(lighting_data.shadow_buffer_index);
	StructuredBuffer<gpu_reflection_probe> reflection_probe_buffer = sfg_get_ssbo<gpu_reflection_probe>(lighting_data.reflection_probe_buffer_index);
	StructuredBuffer<gpu_light_cluster> cluster_buffer = sfg_get_ssbo<gpu_light_cluster>(lighting_data.cluster_buffer_index);
	StructuredBuffer<uint> cluster_light_indices = sfg_get_ssbo<uint>(lighting_data.cluster_light_indices_buffer_index);

	const int2	 pixel		  = int2(input.pos.xy);
	const float	 device_depth = tex_gbuffer_depth.Load(int3(pixel, 0)).r;
	if (is_background(device_depth))
		return output;

	const float3 world_pos = reconstruct_world_position(input.uv, device_depth, view_data.inv_view_proj);
	const float view_depth = abs(mul(view_data.view, float4(world_pos, 1.0)).z);
	const uint cluster_index = view_data.cluster_buffer_offset + get_light_cluster_index((uint2)pixel, view_depth, view_data.cluster_dims, view_data.cluster_depth);
	const gpu_light_cluster cluster = cluster_buffer[cluster_index];

	const float4 orm	   = tex_gbuffer_orm.Load(int3(pixel, 0));
	const float3 emissive = tex_gbuffer_emissive.Load(int3(pixel, 0)).xyz;
	if (orm.a >= 0.5)
	{
		float3 unlit_color = emissive;

		if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_FOG) != 0)
			unlit_color = apply_fog(unlit_color, world_pos, view_data.camera_pos.xyz, fog_data);

        output.color.rgb = unlit_color;
#ifdef SFG_GI_FEEDBACK
        output.feedback = float4(0.0, 0.0, 0.0, 1.0);
        // output.feedback.rgb = emissive;
#endif
    }
    else
    {
        const float3 V		   = normalize(view_data.camera_pos.xyz - world_pos);
        const float3 albedo   = tex_gbuffer_color.Load(int3(pixel, 0)).xyz;
        const float4 normal   = tex_gbuffer_normal.Load(int3(pixel, 0));
        const float	 ao	   = saturate(orm.r) * tex_ao.SampleLevel(smp_nearest, input.uv, 0).r;
        const float	 roughness = saturate(orm.g);
        const float	 metallic  = saturate(orm.b);
        const float3 N		   = oct_decode(normal.xy);

        /*
        lighting += get_sky_lighting(skybox_irradiance, skybox_prefilter, skybox_brdf_lut, N, V, albedo, ao, roughness, metallic, rp_data);
        */

        // pack the surface once for the shared light path
        surface_lighting_data surface;
        surface.world_pos = world_pos;
        surface.view_direction = V;
        surface.normal = N;
        surface.albedo = albedo;
        surface.ambient_occlusion = ao;
        surface.roughness = roughness;
        surface.metallic = metallic;

        render_pass_data_view main_view_data = sfg_get_cbv<render_pass_data_view>(lighting_data.main_view_data_index);
        scene_lighting_data scene;
        scene.view = main_view_data.view;
        scene.light_counts = lighting_data.light_counts;

        // let the world lights do their thing
        float3 lighting = lighting_data.ambient_color.rgb * albedo * ao;
        const lighting_result direct_lighting = evaluate_clustered_scene_lighting(
            surface,
            scene,
            light_buffer,
            shadow_buffer,
            cluster_light_indices,
            cluster.light_offset,
            cluster.light_count,
            smp_shadow,
            smp_shadow_cube,
            smp_linear);
        lighting += direct_lighting.color;

        float2 environment_brdf = 0.0.xx;
#ifdef SFG_GI_FEEDBACK
        environment_brdf = sample_environment_brdf(surface, lighting_data.brdf_lut_index, smp_linear);
        const bool has_environment_brdf = true;
#else
        const bool has_environment_brdf = false;
#endif

#ifdef SFG_GI_FEEDBACK
        float3 feedback = deferred_data.gi_ambient_color.rgb * albedo * ao + direct_lighting.diffuse + emissive;

        {
            Texture2D<float4> gi_diffuse = sfg_get_texture<Texture2D<float4> >(deferred_data.gi_diffuse_index);
            Texture2D<float4> gi_specular = sfg_get_texture<Texture2D<float4> >(deferred_data.gi_specular_index);
            const float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
            const float n_dot_v = saturate(dot(N, V));
            const float3 fresnel = fresnel_schlick_roughness(n_dot_v, f0, roughness);
            const float2 brdf = environment_brdf;
            const float3 diffuse_gi = gi_diffuse.Load(int3(pixel, 0)).rgb;
            const float3 specular_gi = gi_specular.Load(int3(pixel, 0)).rgb;
            const float3 diffuse_contribution = diffuse_gi * albedo * (1.0 - metallic) * deferred_data.gi_diffuse_intensity;
            float3 diffuse_wfresnel = diffuse_contribution * (1.0 - fresnel);
            feedback += diffuse_wfresnel;
            lighting += diffuse_wfresnel;
            lighting += specular_gi * (f0 * brdf.x + brdf.y) * deferred_data.gi_specular_intensity;
        }
#endif

        if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_REFLECTIONS) != 0)
        {
            const lighting_result probe_lighting = evaluate_reflection_probe_lighting(
                surface,
                reflection_probe_buffer,
                lighting_data.reflection_probe_count,
                lighting_data.brdf_lut_index,
                environment_brdf,
                has_environment_brdf,
                smp_linear);
            lighting += probe_lighting.color;
#ifdef SFG_GI_FEEDBACK
            feedback += probe_lighting.diffuse * deferred_data.gi_probe_contribution;
#endif
        }

        float3 final_color = lighting + emissive;

        if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_FOG) != 0)
            final_color = apply_fog(final_color, world_pos, view_data.camera_pos.xyz, fog_data);

        output.color.rgb = final_color;
#ifdef SFG_GI_FEEDBACK
        output.feedback = float4(feedback, 1.0);
#endif
    }

    switch (deferred_data.debug_view)
    {
    case SFG_ENVIRONMENT_DEBUG_VIEW_GI_DIFFUSE:
    case SFG_ENVIRONMENT_DEBUG_VIEW_GI_SPECULAR:
#ifdef SFG_GI_FEEDBACK
    {
        const uint gi_index = deferred_data.debug_view == SFG_ENVIRONMENT_DEBUG_VIEW_GI_DIFFUSE ? deferred_data.gi_diffuse_index : deferred_data.gi_specular_index;
        Texture2D<float4> gi_texture = sfg_get_texture<Texture2D<float4> >(gi_index);
        output.color.rgb = gi_texture.Load(int3(pixel, 0)).rgb;
        break;
    }
#else
        output.color.rgb = 0.0;
        break;
#endif
    case SFG_ENVIRONMENT_DEBUG_VIEW_CLUSTER_HEATMAP:
        output.color.rgb = get_light_cluster_heatmap(cluster.light_count, cluster.overflow);
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_ALBEDO:
        output.color.rgb = tex_gbuffer_color.Load(int3(pixel, 0)).rgb;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_ORM:
        output.color.rgb = orm.rgb;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_OCCLUSION:
        output.color.rgb = (saturate(orm.r) * tex_ao.SampleLevel(smp_nearest, input.uv, 0).r).xxx;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_ROUGHNESS:
        output.color.rgb = saturate(orm.g).xxx;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_METALLIC:
        output.color.rgb = saturate(orm.b).xxx;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_DEPTH:
        output.color.rgb = device_depth.xxx;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_NORMALS_WORLD:
        output.color.rgb = oct_decode(tex_gbuffer_normal.Load(int3(pixel, 0)).xy) * 0.5 + 0.5;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_EMISSIVE:
        output.color.rgb = emissive;
        break;
    case SFG_ENVIRONMENT_DEBUG_VIEW_MOTION_VECTORS:
#ifdef SFG_GI_FEEDBACK
    {
        Texture2D<float2> motion_texture = sfg_get_texture<Texture2D<float2> >(deferred_data.gi_motion_index);
        const float2 motion_pixels = motion_texture.Load(int3(pixel, 0)) * view_data.viewport_size;
        output.color.rgb = float3(saturate(0.5 + motion_pixels / 32.0), 0.5);
        break;
    }
#else
        output.color.rgb = 0.0;
        break;
#endif
    default:
        break;
    }
    return output;
}
