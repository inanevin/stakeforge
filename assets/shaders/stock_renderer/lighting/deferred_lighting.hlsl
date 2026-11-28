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

#include "stock_renderer/definitions/definitions.hlsl"
#include "depth.hlsl"
#include "normal.hlsl"
#include "stock_renderer/lighting/light.hlsl"
#include "stock_renderer/lighting/clustered_lighting.hlsl"
#include "stock_renderer/lighting/fog.hlsl"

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
	output.uv = pos * float2(0.5, -0.5) + 0.5;
	return output;
}

ps_output PSMain(vs_output input)
{
	ps_output output = (ps_output)0;
	output.color.a = 1.0;

	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	const sfg_v2_gpu_view main_view_data = views[scene.main_view_index];

	Texture2D tex_gbuffer_color = sfg_get_texture<Texture2D>(scene.gbuffer_albedo_texture);
	Texture2D tex_gbuffer_normal = sfg_get_texture<Texture2D>(scene.gbuffer_normal_texture);
	Texture2D tex_gbuffer_orm = sfg_get_texture<Texture2D>(scene.gbuffer_orm_texture);
	Texture2D tex_gbuffer_emissive = sfg_get_texture<Texture2D>(scene.gbuffer_emissive_texture);
	Texture2D tex_gbuffer_depth = sfg_get_texture<Texture2D>(view_data.depth_texture_index);
	Texture2D tex_ao = sfg_get_texture<Texture2D>(scene.ambient_occlusion_texture);
	StructuredBuffer<sfg_v2_gpu_light> light_buffer = sfg_get_ssbo<sfg_v2_gpu_light>(scene.lights_buffer);
	StructuredBuffer<sfg_v2_gpu_shadow_view> shadow_buffer = sfg_get_ssbo<sfg_v2_gpu_shadow_view>(scene.shadow_views_buffer);
	StructuredBuffer<sfg_v2_gpu_reflection_probe> reflection_probe_buffer = sfg_get_ssbo<sfg_v2_gpu_reflection_probe>(scene.reflection_probes_buffer);
	StructuredBuffer<sfg_v2_gpu_light_cluster> cluster_buffer = sfg_get_ssbo<sfg_v2_gpu_light_cluster>(scene.cluster_buffer);
	StructuredBuffer<uint> cluster_light_indices = sfg_get_ssbo<uint>(scene.cluster_light_indices_buffer);

	const int2 pixel = int2(input.pos.xy);
	const float device_depth = tex_gbuffer_depth.Load(int3(pixel, 0)).r;
	if (is_background(device_depth))
		return output;

	const float3 world_pos = reconstruct_world_position(input.uv, device_depth, view_data.inv_view_proj);
	const float view_depth = abs(mul(view_data.view, float4(world_pos, 1.0)).z);
	const uint cluster_index = view_data.cluster_buffer_offset + sfg_v2_get_light_cluster_index((uint2)pixel, view_depth, view_data.cluster_dims, view_data.cluster_depth);
	const sfg_v2_gpu_light_cluster cluster = cluster_buffer[cluster_index];

	const float4 orm = tex_gbuffer_orm.Load(int3(pixel, 0));
	const float3 emissive = tex_gbuffer_emissive.Load(int3(pixel, 0)).xyz;
	if (orm.a >= 0.5)
	{
		float3 unlit_color = emissive;

		if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_FOG) != 0)
			unlit_color = sfg_v2_apply_fog(unlit_color, world_pos, view_data.camera_pos.xyz, scene.fog);

		output.color.rgb = unlit_color;
#ifdef SFG_GI_FEEDBACK
		output.feedback = float4(0.0, 0.0, 0.0, 1.0);
#endif
	}
	else
	{
		const float3 V = normalize(view_data.camera_pos.xyz - world_pos);
		const float3 albedo = tex_gbuffer_color.Load(int3(pixel, 0)).xyz;
		const float4 normal = tex_gbuffer_normal.Load(int3(pixel, 0));
		const float ao = saturate(orm.r) * tex_ao.SampleLevel(sfg_v2_smp_nearest, input.uv, 0).r;
		const float roughness = saturate(orm.g);
		const float metallic = saturate(orm.b);
		const float3 N = oct_decode(normal.xy);

		surface_lighting_data surface;
		surface.world_pos = world_pos;
		surface.view_direction = V;
		surface.normal = N;
		surface.albedo = albedo;
		surface.ambient_occlusion = ao;
		surface.roughness = roughness;
		surface.metallic = metallic;

		scene_lighting_data scene_lighting;
		scene_lighting.view = main_view_data.view;
		scene_lighting.light_counts = scene.lighting.light_counts;

		float3 lighting = scene.lighting.ambient_color.rgb * albedo * ao;
		const lighting_result direct_lighting = evaluate_clustered_scene_lighting(
			surface,
			scene_lighting,
			light_buffer,
			shadow_buffer,
			cluster_light_indices,
			cluster.light_offset,
			cluster.light_count,
			sfg_v2_smp_shadow,
			sfg_v2_smp_shadow_cube,
			sfg_v2_smp_linear);
		lighting += direct_lighting.color;

		float2 environment_brdf = 0.0.xx;
#ifdef SFG_GI_FEEDBACK
		environment_brdf = sample_environment_brdf(surface, scene.brdf_lut_texture, sfg_v2_smp_linear);
		const bool has_environment_brdf = true;
#else
		const bool has_environment_brdf = false;
#endif

#ifdef SFG_GI_FEEDBACK
		float3 feedback = scene.deferred_lighting.gi_ambient_color.rgb * albedo * ao + direct_lighting.diffuse + emissive;
		{
			Texture2D<float4> gi_diffuse = sfg_get_texture<Texture2D<float4> >(scene.gi_diffuse_texture);
			Texture2D<float4> gi_specular = sfg_get_texture<Texture2D<float4> >(scene.gi_specular_texture);
			const float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
			const float n_dot_v = saturate(dot(N, V));
			const float3 fresnel = fresnel_schlick_roughness(n_dot_v, f0, roughness);
			const float2 brdf = environment_brdf;
			const float3 diffuse_gi = gi_diffuse.Load(int3(pixel, 0)).rgb;
			const float3 specular_gi = gi_specular.Load(int3(pixel, 0)).rgb;
			const float3 diffuse_contribution = diffuse_gi * albedo * (1.0 - metallic) * scene.deferred_lighting.gi_diffuse_intensity;
			const float3 diffuse_wfresnel = diffuse_contribution * (1.0 - fresnel);
			feedback += diffuse_wfresnel;
			lighting += diffuse_wfresnel;
			lighting += specular_gi * (f0 * brdf.x + brdf.y) * scene.deferred_lighting.gi_specular_intensity;
		}
#endif

		if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_REFLECTIONS) != 0)
		{
			const lighting_result probe_lighting = evaluate_reflection_probe_lighting(
				surface,
				reflection_probe_buffer,
				scene.lighting.reflection_probe_count,
				scene.brdf_lut_texture,
				environment_brdf,
				has_environment_brdf,
				sfg_v2_smp_linear);
			lighting += probe_lighting.color;
#ifdef SFG_GI_FEEDBACK
			feedback += probe_lighting.diffuse * scene.deferred_lighting.gi_probe_contribution;
#endif
		}

		float3 final_color = lighting + emissive;

		if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_FOG) != 0)
			final_color = sfg_v2_apply_fog(final_color, world_pos, view_data.camera_pos.xyz, scene.fog);

		output.color.rgb = final_color;
#ifdef SFG_GI_FEEDBACK
		output.feedback = float4(feedback, 1.0);
#endif
	}

	switch (scene.deferred_lighting.debug_view)
	{
	case SFG_V2_DEBUG_VIEW_GI_DIFFUSE:
	case SFG_V2_DEBUG_VIEW_GI_SPECULAR:
#ifdef SFG_GI_FEEDBACK
	{
		const uint gi_index = scene.deferred_lighting.debug_view == SFG_V2_DEBUG_VIEW_GI_DIFFUSE ? scene.gi_diffuse_texture : scene.gi_specular_texture;
		Texture2D<float4> gi_texture = sfg_get_texture<Texture2D<float4> >(gi_index);
		output.color.rgb = gi_texture.Load(int3(pixel, 0)).rgb;
		break;
	}
#else
		output.color.rgb = 0.0;
		break;
#endif
	case SFG_V2_DEBUG_VIEW_CLUSTER_HEATMAP:
		output.color.rgb = sfg_v2_get_light_cluster_heatmap(cluster.light_count, cluster.overflow);
		break;
	case SFG_V2_DEBUG_VIEW_ALBEDO:
		output.color.rgb = tex_gbuffer_color.Load(int3(pixel, 0)).rgb;
		break;
	case SFG_V2_DEBUG_VIEW_ORM:
		output.color.rgb = orm.rgb;
		break;
	case SFG_V2_DEBUG_VIEW_OCCLUSION:
		output.color.rgb = (saturate(orm.r) * tex_ao.SampleLevel(sfg_v2_smp_nearest, input.uv, 0).r).xxx;
		break;
	case SFG_V2_DEBUG_VIEW_ROUGHNESS:
		output.color.rgb = saturate(orm.g).xxx;
		break;
	case SFG_V2_DEBUG_VIEW_METALLIC:
		output.color.rgb = saturate(orm.b).xxx;
		break;
	case SFG_V2_DEBUG_VIEW_DEPTH:
		output.color.rgb = device_depth.xxx;
		break;
	case SFG_V2_DEBUG_VIEW_NORMALS_WORLD:
		output.color.rgb = oct_decode(tex_gbuffer_normal.Load(int3(pixel, 0)).xy) * 0.5 + 0.5;
		break;
	case SFG_V2_DEBUG_VIEW_EMISSIVE:
		output.color.rgb = emissive;
		break;
	case SFG_V2_DEBUG_VIEW_MOTION_VECTORS:
#ifdef SFG_GI_FEEDBACK
	{
		Texture2D<float2> motion_texture = sfg_get_texture<Texture2D<float2> >(scene.gi_motion_texture);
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
