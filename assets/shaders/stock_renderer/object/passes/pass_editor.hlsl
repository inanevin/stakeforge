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

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	nointerpolation uint material_index : TEXCOORD1;
#ifdef WRITE_ID
	nointerpolation uint entity_id : TEXCOORD2;
#endif
};

vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
	sfg_v2_mesh_vertex_result v = sfg_v2_transform_mesh_vertex(vertex_id, instance_id, false);

	vs_output OUT;
	OUT.pos = v.clip_pos;
	OUT.uv = v.uv;
	OUT.material_index = v.material_index;
#ifdef WRITE_ID
	OUT.entity_id = v.entity_id;
#endif
	return OUT;
}

#ifdef USE_SELECTION

float4 PSMain(vs_output IN) : SV_TARGET
{
#ifdef USE_ALPHA_CUTOFF
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);
	sfg_v2_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_v2_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	if (sfg_eval_alpha_test(IN.uv, mat, mat_data) < 0.0)
		discard;
#endif

	return float4(1.0, 1.0, 1.0, 1.0);
}

#elif defined(WRITE_ID)

uint PSMain(vs_output IN) : SV_TARGET
{
#ifdef USE_ALPHA_CUTOFF
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);
	sfg_v2_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_v2_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	if (sfg_eval_alpha_test(IN.uv, mat, mat_data) < 0.0)
		discard;
#endif

	return IN.entity_id;
}

#endif
