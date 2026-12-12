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
#include "stock_renderer/lighting/fog.hlsl"

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float3 world_pos : TEXCOORD1;
	nointerpolation uint material_index : TEXCOORD2;
#ifdef USE_GBUFFER
	float3 world_normal : TEXCOORD3;
#endif
};

vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
#ifdef USE_GBUFFER
	sfg_mesh_vertex_result v = sfg_transform_mesh_vertex(vertex_id, instance_id, true);
#else
	sfg_mesh_vertex_result v = sfg_transform_mesh_vertex(vertex_id, instance_id, false);
#endif

	vs_output OUT;
	OUT.pos = v.clip_pos;
	OUT.uv = v.uv;
	OUT.world_pos = v.world_pos;
	OUT.material_index = v.material_index;
#ifdef USE_GBUFFER
	OUT.world_normal = v.world_normal;
#endif
	return OUT;
}

#ifdef USE_GBUFFER

struct ps_output
{
	float4 rt0 : SV_Target0;
	float4 rt1 : SV_Target1;
	float4 rt2 : SV_Target2;
	float4 rt3 : SV_Target3;
};

ps_output PSMain(vs_output IN, bool is_front_face : SV_IsFrontFace)
{
	sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_material> materials = sfg_get_ssbo<sfg_gpu_material>(scene.materials_buffer);
	sfg_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_surface_input surface_in;
	surface_in.world_pos = IN.world_pos;
	surface_in.world_normal = float3(0.0, 1.0, 0.0);
	surface_in.world_tangent = float3(1.0, 0.0, 0.0);
	surface_in.world_bitangent = float3(0.0, 0.0, 1.0);
	surface_in.uv = IN.uv;
	surface_in.is_front_face = is_front_face;

	sfg_unlit_surface surface = sfg_eval_surface(surface_in, mat, mat_data);

#ifdef USE_ALPHA_CUTOFF
	if (surface.albedo.a < surface.alpha_cutoff)
		discard;
#endif

	ps_output OUT;
	OUT.rt0 = float4(surface.albedo.rgb, 1.0);
	OUT.rt1 = float4(oct_encode(normalize(IN.world_normal) * (is_front_face ? 1.0 : -1.0)), 0.0, 0.0);
	OUT.rt2 = float4(1.0, 1.0, 0.0, 1.0);
	OUT.rt3 = float4(surface.emissive, 1.0);
	return OUT;
}

#else

float4 PSMain(vs_output IN, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
	sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_gpu_material> materials = sfg_get_ssbo<sfg_gpu_material>(scene.materials_buffer);

	sfg_gpu_view view_data = views[SFG_VIEW_INDEX];
	sfg_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_surface_input surface_in;
	surface_in.world_pos = IN.world_pos;
	surface_in.world_normal = float3(0.0, 1.0, 0.0);
	surface_in.world_tangent = float3(1.0, 0.0, 0.0);
	surface_in.world_bitangent = float3(0.0, 0.0, 1.0);
	surface_in.uv = IN.uv;
	surface_in.is_front_face = is_front_face;

	sfg_unlit_surface surface = sfg_eval_surface(surface_in, mat, mat_data);

#ifdef USE_ALPHA_CUTOFF
	if (surface.albedo.a < surface.alpha_cutoff)
		discard;
#endif

	float3 final_color = surface.albedo.rgb + surface.emissive;

	if ((view_data.flags & SFG_VIEW_FLAG_SAMPLE_FOG) != 0)
		final_color = sfg_apply_fog(final_color, IN.world_pos, view_data.camera_pos.xyz, scene.fog);

	return float4(final_color, surface.albedo.a);
}

#endif
