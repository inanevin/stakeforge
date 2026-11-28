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
#include "stock_renderer/lighting/fog.hlsl"

struct sfg_v2_skybox_vs_output
{
	float4 pos : SV_POSITION;
	float3 direction : TEXCOORD0;
};

static const float3 SFG_V2_SKYBOX_VERTICES[36] = {
	float3(-1.0, -1.0, -1.0), float3(-1.0, 1.0, -1.0), float3(1.0, 1.0, -1.0),
	float3(1.0, 1.0, -1.0), float3(1.0, -1.0, -1.0), float3(-1.0, -1.0, -1.0),
	float3(-1.0, -1.0, 1.0), float3(1.0, -1.0, 1.0), float3(1.0, 1.0, 1.0),
	float3(1.0, 1.0, 1.0), float3(-1.0, 1.0, 1.0), float3(-1.0, -1.0, 1.0),
	float3(-1.0, 1.0, -1.0), float3(-1.0, 1.0, 1.0), float3(1.0, 1.0, 1.0),
	float3(1.0, 1.0, 1.0), float3(1.0, 1.0, -1.0), float3(-1.0, 1.0, -1.0),
	float3(-1.0, -1.0, -1.0), float3(1.0, -1.0, -1.0), float3(1.0, -1.0, 1.0),
	float3(1.0, -1.0, 1.0), float3(-1.0, -1.0, 1.0), float3(-1.0, -1.0, -1.0),
	float3(-1.0, -1.0, 1.0), float3(-1.0, 1.0, 1.0), float3(-1.0, 1.0, -1.0),
	float3(-1.0, 1.0, -1.0), float3(-1.0, -1.0, -1.0), float3(-1.0, -1.0, 1.0),
	float3(1.0, -1.0, -1.0), float3(1.0, 1.0, -1.0), float3(1.0, 1.0, 1.0),
	float3(1.0, 1.0, 1.0), float3(1.0, -1.0, 1.0), float3(1.0, -1.0, -1.0)
};

sfg_v2_skybox_vs_output VSMain(uint vertex_id : SV_VertexID)
{
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];

	sfg_v2_skybox_vs_output OUT;
	OUT.direction = SFG_V2_SKYBOX_VERTICES[vertex_id];
	const float4 clip = mul(view_data.view_proj, float4(OUT.direction, 0.0));
	OUT.pos = float4(clip.xy, 0.0, clip.w);
	return OUT;
}

float4 PSMain(sfg_v2_skybox_vs_output IN) : SV_TARGET
{
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);

	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	sfg_v2_gpu_material mat = materials[SFG_V2_DRAW_ID];
	material_data mat_data = sfg_v2_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	const float3 direction = normalize(IN.direction);
	float3 color = sfg_eval_sky(direction, mat, mat_data) * scene.lighting.environment_intensity;

	if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_FOG) != 0)
		color = sfg_v2_apply_fog(color, view_data.camera_pos.xyz + direction * view_data.far_plane, view_data.camera_pos.xyz, scene.fog);

	return float4(color, 1.0);
}
