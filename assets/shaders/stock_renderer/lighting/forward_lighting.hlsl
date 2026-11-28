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

#ifndef SFG_V2_FORWARD_LIGHTING_HLSL
#define SFG_V2_FORWARD_LIGHTING_HLSL

#include "stock_renderer/definitions/definitions.hlsl"
#include "stock_renderer/lighting/light.hlsl"
#include "stock_renderer/lighting/clustered_lighting.hlsl"
#include "stock_renderer/lighting/fog.hlsl"

float3 sfg_v2_evaluate_forward_lit(
	sfg_v2_gpu_scene scene,
	sfg_v2_gpu_view view_data,
	sfg_v2_gpu_view main_view_data,
	float2 screen_pos,
	float3 world_pos,
	float3 world_normal,
	float3 albedo,
	float ambient_occlusion,
	float roughness,
	float metallic,
	float3 emissive)
{
	StructuredBuffer<sfg_v2_gpu_light> light_buffer = sfg_get_ssbo<sfg_v2_gpu_light>(scene.lights_buffer);
	StructuredBuffer<sfg_v2_gpu_shadow_view> shadow_buffer = sfg_get_ssbo<sfg_v2_gpu_shadow_view>(scene.shadow_views_buffer);
	StructuredBuffer<sfg_v2_gpu_reflection_probe> reflection_probe_buffer = sfg_get_ssbo<sfg_v2_gpu_reflection_probe>(scene.reflection_probes_buffer);
	StructuredBuffer<sfg_v2_gpu_light_cluster> cluster_buffer = sfg_get_ssbo<sfg_v2_gpu_light_cluster>(scene.cluster_buffer);
	StructuredBuffer<uint> cluster_light_indices = sfg_get_ssbo<uint>(scene.cluster_light_indices_buffer);

	float view_depth = abs(mul(view_data.view, float4(world_pos, 1.0)).z);
	uint cluster_index = view_data.cluster_buffer_offset + sfg_v2_get_light_cluster_index((uint2)screen_pos, view_depth, view_data.cluster_dims, view_data.cluster_depth);
	sfg_v2_gpu_light_cluster cluster = cluster_buffer[cluster_index];

	surface_lighting_data surface;
	surface.world_pos = world_pos;
	surface.view_direction = normalize(view_data.camera_pos.xyz - world_pos);
	surface.normal = world_normal;
	surface.albedo = albedo;
	surface.ambient_occlusion = ambient_occlusion;
	surface.roughness = roughness;
	surface.metallic = metallic;

	scene_lighting_data scene_lighting;
	scene_lighting.view = main_view_data.view;
	scene_lighting.light_counts = scene.lighting.light_counts;

	float3 lighting = scene.lighting.ambient_color.rgb * albedo * ambient_occlusion;
	lighting += evaluate_clustered_scene_lighting(
		surface,
		scene_lighting,
		light_buffer,
		shadow_buffer,
		cluster_light_indices,
		cluster.light_offset,
		cluster.light_count,
		sfg_v2_smp_shadow,
		sfg_v2_smp_shadow_cube,
		sfg_v2_smp_linear).color;

	if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_REFLECTIONS) != 0)
	{
		lighting += evaluate_reflection_probe_lighting(
			surface,
			reflection_probe_buffer,
			scene.lighting.reflection_probe_count,
			scene.brdf_lut_texture,
			0.0.xx,
			false,
			sfg_v2_smp_linear).color;
	}

	float3 final_color = lighting + emissive;

	if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_FOG) != 0)
		final_color = sfg_v2_apply_fog(final_color, world_pos, view_data.camera_pos.xyz, scene.fog);

	return final_color;
}

#endif
