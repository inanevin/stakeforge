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

// Upsample mip L -> L-1 with a 3x3 tent filter (COD/SIGGRAPH 2014)
// Jorge Jimenez - https://learnopengl.com/Guest-Articles/2022/Phys.-Based-Bloom

#include "stock_renderer/definitions/definitions.hlsl"

[numthreads(8, 8, 1)]
void CSMain(uint3 dtid : SV_DispatchThreadID)
{
	Texture2D<float4> src = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS0);
	RWTexture2D<float4> dst = sfg_get_texture<RWTexture2D<float4> >(SFG_V2_PASS2);

	uint dst_w = 0;
	uint dst_h = 0;
	dst.GetDimensions(dst_w, dst_h);

	uint2 p = dtid.xy;
	if (p.x >= dst_w || p.y >= dst_h)
		return;

	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	const float2 uv = (float2(p) + 0.5) / float2(dst_w, dst_h);
	const float x = scene.bloom.filter_radius;
	const float y = scene.bloom.filter_radius;

	float3 a = src.SampleLevel(sfg_v2_smp_linear, uv + float2(-x, +y), 0).rgb;
	float3 b = src.SampleLevel(sfg_v2_smp_linear, uv + float2(0, +y), 0).rgb;
	float3 c = src.SampleLevel(sfg_v2_smp_linear, uv + float2(+x, +y), 0).rgb;

	float3 d = src.SampleLevel(sfg_v2_smp_linear, uv + float2(-x, 0), 0).rgb;
	float3 e = src.SampleLevel(sfg_v2_smp_linear, uv, 0).rgb;
	float3 f = src.SampleLevel(sfg_v2_smp_linear, uv + float2(+x, 0), 0).rgb;

	float3 g = src.SampleLevel(sfg_v2_smp_linear, uv + float2(-x, -y), 0).rgb;
	float3 h = src.SampleLevel(sfg_v2_smp_linear, uv + float2(0, -y), 0).rgb;
	float3 i = src.SampleLevel(sfg_v2_smp_linear, uv + float2(+x, -y), 0).rgb;

	float3 up = (e * 4.0 + (b + d + f + h) * 2.0 + (a + c + g + i)) * (1.0 / 16.0);

	if (SFG_V2_PASS1 != SFG_V2_INVALID_GPU_INDEX)
	{
		Texture2D<float4> downsample = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS1);
		up += downsample.SampleLevel(sfg_v2_smp_linear, uv, 0).rgb;
	}

	dst[p] = float4(up, 1.0);
}
