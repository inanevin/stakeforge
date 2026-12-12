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

#include "depth.hlsl"
#include "normal.hlsl"

struct vs_output
{
	float4 pos : SV_POSITION;
	nointerpolation uint decal_index : TEXCOORD0;
};

vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
	const sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_gpu_decal> decals = sfg_get_ssbo<sfg_gpu_decal>(SFG_PASS0);
	const uint decal_index = SFG_DRAW_ID + instance_id;
	const sfg_gpu_decal decal = decals[decal_index];
	const uint indices[36] = {
		0, 2, 1, 1, 2, 3,
		4, 5, 6, 5, 7, 6,
		0, 4, 2, 2, 4, 6,
		1, 3, 5, 3, 7, 5,
		0, 1, 4, 1, 5, 4,
		2, 6, 3, 3, 6, 7
	};
	uint index = vertex_id;
	if (determinant((float3x3)decal.model) < 0.0)
		index = (vertex_id / 3) * 3 + (2 - vertex_id % 3);
	const uint corner = indices[index];
	const float3 local = float3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1) * 2.0 - 1.0;
	const float3 world_pos = mul(decal.model, float4(local, 1.0));

	vs_output output;
	output.pos = mul(views[SFG_VIEW_INDEX].view_proj, float4(world_pos, 1.0));
	output.pos.z = clamp(output.pos.z, 0.0, max(output.pos.w, 0.0));
	output.decal_index = decal_index;
	return output;
}

struct ps_output
{
	float4 albedo : SV_Target0;
	float4 orm : SV_Target1;
	float4 emissive : SV_Target2;
};

ps_output PSMain(vs_output IN)
{
	const sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_gpu_decal> decals = sfg_get_ssbo<sfg_gpu_decal>(SFG_PASS0);
	const sfg_gpu_view view_data = views[SFG_VIEW_INDEX];
	const sfg_gpu_decal decal = decals[IN.decal_index];
	Texture2D<float> depth_texture = sfg_get_texture<Texture2D<float> >(view_data.depth_texture_index);
	Texture2D<float4> normal_texture = sfg_get_texture<Texture2D<float4> >(scene.gbuffer_normal_texture);
	const int2 pixel = int2(IN.pos.xy);
	const float depth = depth_texture.Load(int3(pixel, 0));
	const float2 screen_uv = IN.pos.xy / view_data.viewport_size;
	const float3 world_pos = reconstruct_world_position(screen_uv, depth, view_data.inv_view_proj);
	const float3 local_pos = mul(decal.inverse_model, float4(world_pos, 1.0));
	const float2 local_uv = local_pos.xy * float2(0.5, -0.5) + 0.5;
	const float2 uv = decal.uv_rect.xy + local_uv * decal.uv_rect.zw;
	const float2 uv_dx = ddx(uv);
	const float2 uv_dy = ddy(uv);
	const float4 packed_normal = normal_texture.Load(int3(pixel, 0));

	if (is_background(depth) || any(abs(local_pos) > 1.0))
		discard;

	const float3 normal = oct_decode(packed_normal.xy);
	const float3 projection_normal = normalize(mul((float3x3)decal.model, float3(0.0, 0.0, 1.0)));
	const float angle = dot(normal, projection_normal);
	const float angle_fade = saturate((angle - decal.angle_fade_cos) / max(1.0 - decal.angle_fade_cos, 0.0001));
	const float2 edge = min(local_uv, 1.0 - local_uv);
	const float edge_fade = saturate(min(edge.x, edge.y) * 50.0);
	const float opacity = decal.opacity * decal.tint.a * angle_fade * edge_fade;

	clip(opacity - 0.0001);

	StructuredBuffer<sfg_gpu_material> materials = sfg_get_ssbo<sfg_gpu_material>(scene.materials_buffer);
	const sfg_gpu_material mat = materials[decal.material_index];
	const material_data data = sfg_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);
	sfg_decal_input input;
	input.uv = uv;
	input.uv_dx = uv_dx;
	input.uv_dy = uv_dy;
	input.world_pos = world_pos;
	input.normal = normal;
	input.texture_index = decal.texture_index;
	const sfg_decal_surface surface = sfg_eval_decal(input, mat, data);

	ps_output output;
	output.albedo = float4(surface.albedo.rgb * decal.tint.rgb, saturate(surface.albedo.a * opacity));
	output.orm = float4(saturate(surface.orm.rgb), saturate(surface.orm.a * opacity));
	output.emissive = float4(surface.emissive.rgb, saturate(surface.emissive.a * opacity));
	return output;
}
