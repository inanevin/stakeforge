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

#include "stock_renderer/object/passes/vertex_transform.hlsl"
#include "stock_renderer/lighting/forward_lighting.hlsl"

struct vs_output
{
	float4 pos : SV_POSITION;
	float3 world_pos : TEXCOORD0;
	float3 world_norm : TEXCOORD1;
	float3 world_tan : TEXCOORD2;
	float3 world_bit : TEXCOORD3;
	float2 uv : TEXCOORD4;
	nointerpolation uint material_index : TEXCOORD5;
};

vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
	sfg_v2_mesh_vertex_result v = sfg_v2_transform_mesh_vertex(vertex_id, instance_id, true);

	vs_output OUT;
	OUT.pos = v.clip_pos;
	OUT.world_pos = v.world_pos;
	OUT.world_norm = v.world_normal;
	OUT.world_tan = v.world_tangent;
	OUT.world_bit = v.world_bitangent;
	OUT.uv = v.uv;
	OUT.material_index = v.material_index;
	return OUT;
}

float4 PSMain(vs_output IN, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);

	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	sfg_v2_gpu_view main_view_data = views[scene.main_view_index];
	sfg_v2_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_v2_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_v2_surface_input surface_in;
	surface_in.world_pos = IN.world_pos;
	surface_in.world_normal = IN.world_norm;
	surface_in.world_tangent = IN.world_tan;
	surface_in.world_bitangent = IN.world_bit;
	surface_in.uv = IN.uv;
	surface_in.is_front_face = is_front_face;

	sfg_v2_lit_surface surface = sfg_eval_surface(surface_in, mat, mat_data);

#ifdef USE_ALPHA_CUTOFF
	if (surface.albedo.a < surface.alpha_cutoff)
		discard;
#endif

	float3 final_color = sfg_v2_evaluate_forward_lit(
		scene,
		view_data,
		main_view_data,
		IN.pos.xy,
		IN.world_pos,
		surface.normal,
		surface.albedo.rgb,
		surface.ambient_occlusion,
		surface.roughness,
		surface.metallic,
		surface.emissive);

	return float4(final_color, surface.albedo.a);
}
