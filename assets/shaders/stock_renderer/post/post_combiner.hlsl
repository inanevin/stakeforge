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

#include "stock_renderer/post/post_common.hlsl"

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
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

float4 PSMain(vs_output input) : SV_TARGET
{
	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	Texture2D<float4> lighting_texture = sfg_get_texture<Texture2D<float4> >(scene.lighting_texture);
	float3 color = lighting_texture.SampleLevel(sfg_v2_smp_linear, input.uv, 0).rgb;

	if (SFG_V2_PASS0 != SFG_V2_INVALID_GPU_INDEX && scene.post_process.params0.x > 0.0)
	{
		Texture2D<float4> bloom_texture = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS0);
		color = lerp(color, bloom_texture.SampleLevel(sfg_v2_smp_linear, input.uv, 0).rgb, scene.post_process.params0.x);
	}

	color = sfg_v2_apply_post_process(color, scene);
	return float4(color, 1.0);
}
