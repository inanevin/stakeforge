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
#include "stock_renderer/lighting/clustered_lighting.hlsl"

float3 get_cluster_view_ray(float2 uv, sfg_v2_gpu_view view_data)
{
	const float3 world_far = reconstruct_world_position(uv, 0.0, view_data.inv_view_proj);
	const float3 view_far = mul(view_data.view, float4(world_far, 1.0)).xyz;
	return view_far / abs(view_far.z);
}

void get_cluster_aabb(uint3 cluster_id, sfg_v2_gpu_view view_data, out float3 aabb_min, out float3 aabb_max)
{
	const float2 pixel_min = float2(cluster_id.xy * view_data.cluster_dims.w);
	const float2 pixel_max = min(pixel_min + view_data.cluster_dims.w, view_data.viewport_size.xy);
	const float2 uv_min = pixel_min / view_data.viewport_size.xy;
	const float2 uv_max = pixel_max / view_data.viewport_size.xy;
	const float slice_near = view_data.cluster_depth.x * pow(view_data.cluster_depth.y / view_data.cluster_depth.x, cluster_id.z / (float)view_data.cluster_dims.z);
	const float slice_far = view_data.cluster_depth.x * pow(view_data.cluster_depth.y / view_data.cluster_depth.x, (cluster_id.z + 1.0) / view_data.cluster_dims.z);
	const float3 rays[4] = {
		get_cluster_view_ray(float2(uv_min.x, uv_min.y), view_data),
		get_cluster_view_ray(float2(uv_max.x, uv_min.y), view_data),
		get_cluster_view_ray(float2(uv_min.x, uv_max.y), view_data),
		get_cluster_view_ray(float2(uv_max.x, uv_max.y), view_data),
	};

	aabb_min = 3.402823466e+38.xxx;
	aabb_max = -3.402823466e+38.xxx;

	[unroll]
	for (uint i = 0; i < 4; ++i)
	{
		const float3 near_point = rays[i] * slice_near;
		const float3 far_point = rays[i] * slice_far;

		aabb_min = min(aabb_min, min(near_point, far_point));
		aabb_max = max(aabb_max, max(near_point, far_point));
	}
}

bool sphere_intersects_aabb(float3 center, float radius, float3 aabb_min, float3 aabb_max)
{
	const float3 closest = clamp(center, aabb_min, aabb_max);
	const float3 delta = center - closest;
	return dot(delta, delta) <= radius * radius;
}

[numthreads(4, 4, 1)]
void CSMain(uint3 dispatch_id : SV_DispatchThreadID)
{
	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];

	if (any(dispatch_id >= view_data.cluster_dims.xyz))
		return;

	StructuredBuffer<sfg_v2_gpu_light> light_buffer = sfg_get_ssbo<sfg_v2_gpu_light>(scene.lights_buffer);
	RWStructuredBuffer<sfg_v2_gpu_light_cluster> cluster_buffer = sfg_get_rws_buffer<sfg_v2_gpu_light_cluster>(scene.cluster_buffer_uav);
	RWStructuredBuffer<uint> cluster_light_indices = sfg_get_rws_buffer<uint>(scene.cluster_light_indices_buffer_uav);

	float3 cluster_min = 0.0.xxx;
	float3 cluster_max = 0.0.xxx;
	get_cluster_aabb(dispatch_id, view_data, cluster_min, cluster_max);

	const uint local_cluster_index = dispatch_id.x + view_data.cluster_dims.x * (dispatch_id.y + view_data.cluster_dims.y * dispatch_id.z);
	const uint cluster_index = view_data.cluster_buffer_offset + local_cluster_index;
	const uint light_offset = view_data.cluster_light_indices_buffer_offset + local_cluster_index * view_data.cluster_light_capacity;
	const uint local_light_offset = scene.lighting.light_counts.x;
	const uint local_light_count = scene.lighting.light_counts.y + scene.lighting.light_counts.z + scene.lighting.light_counts.w;
	const uint spot_light_end = scene.lighting.light_counts.x + scene.lighting.light_counts.y + scene.lighting.light_counts.z;
	uint matching_light_count = 0;

	[loop]
	for (uint i = 0; i < local_light_count; ++i)
	{
		const uint light_index = local_light_offset + i;
		const sfg_v2_gpu_light light = light_buffer[light_index];
		const float3 center = mul(view_data.view, float4(light.position_range.xyz, 1.0)).xyz;
		float radius = light.position_range.w;

		if (light_index >= spot_light_end && radius > 0.0)
			radius += length(float2(abs(light.direction_param0.w), abs(light.right_param1.w)));

		if (radius > 0.0 && !sphere_intersects_aabb(center, radius, cluster_min, cluster_max))
			continue;

		if (matching_light_count < view_data.cluster_light_capacity)
			cluster_light_indices[light_offset + matching_light_count] = light_index;

		++matching_light_count;
	}

	sfg_v2_gpu_light_cluster cluster;
	cluster.light_offset = light_offset;
	cluster.light_count = min(matching_light_count, view_data.cluster_light_capacity);
	cluster.overflow = matching_light_count > view_data.cluster_light_capacity ? 1 : 0;
	cluster.pad = 0;
	cluster_buffer[cluster_index] = cluster;
}
