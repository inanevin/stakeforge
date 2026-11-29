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
#ifdef SFG_GI_FEEDBACK
#include "stock_renderer/motion.hlsl"
#endif

struct vs_output
{
	float4 pos : SV_POSITION;
	float3 world_pos : TEXCOORD0;
	float3 world_norm : TEXCOORD1;
	float3 world_tan : TEXCOORD2;
	float3 world_bit : TEXCOORD3;
	float2 uv : TEXCOORD4;
	nointerpolation uint material_index : TEXCOORD5;
#ifdef SFG_GI_FEEDBACK
	float4 current_clip : TEXCOORD6;
	float4 previous_clip : TEXCOORD7;
#endif
};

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
#ifdef SFG_GI_FEEDBACK
	OUT.current_clip = v.clip_pos;
	OUT.previous_clip = v.previous_clip_pos;
#endif
	return OUT;
}

ps_output PSMain(vs_output IN, bool is_front_face : SV_IsFrontFace)
{
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);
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

	ps_output OUT;
	OUT.rt0 = float4(surface.albedo.rgb, 1.0);
	OUT.rt1 = float4(oct_encode(surface.normal), 0.0, 0.0);
	OUT.rt2 = float4(surface.ambient_occlusion, surface.roughness, surface.metallic, 0.0);
	OUT.rt3 = float4(surface.emissive, 1.0);
#ifdef SFG_GI_FEEDBACK
	OUT.motion = sfg_v2_get_motion_vector(IN.current_clip, IN.previous_clip);
#endif
	return OUT;
}
