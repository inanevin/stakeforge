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

// Jorge Jimenez, Call of Duty bloom; Brian Karis, Karis averaging.
// reference: https://learnopengl.com/Guest-Articles/2022/Phys.-Based-Bloom

#include "stock_renderer/definitions/definitions.hlsl"

static const float SFG_V2_BLOOM_INV_GAMMA = 1.0 / 2.2;

float3 sfg_v2_bloom_pow3(float3 v, float p)
{
	return float3(pow(v.x, p), pow(v.y, p), pow(v.z, p));
}

float3 sfg_v2_bloom_to_srgb(float3 v)
{
	v = max(v, 0.0);
	return sfg_v2_bloom_pow3(v, SFG_V2_BLOOM_INV_GAMMA);
}

float sfg_v2_bloom_luma(float3 col_srgb)
{
	return dot(col_srgb, float3(0.2126, 0.7152, 0.0722));
}

float sfg_v2_karis_average(float3 linear_rgb)
{
	float luma = sfg_v2_bloom_luma(sfg_v2_bloom_to_srgb(linear_rgb)) * 0.25;
	return rcp(1.0 + luma);
}

[numthreads(8, 8, 1)]
void CSMain(uint3 dtid : SV_DispatchThreadID)
{
	Texture2D<float4> src = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS0);
	RWTexture2D<float4> dst = sfg_get_texture<RWTexture2D<float4> >(SFG_V2_PASS1);
	const uint dst_mip = SFG_V2_PASS2;

	uint dst_w = 0;
	uint dst_h = 0;
	dst.GetDimensions(dst_w, dst_h);

	uint2 p = dtid.xy;
	if (p.x >= dst_w || p.y >= dst_h)
		return;

	uint src_w = 0;
	uint src_h = 0;
	src.GetDimensions(src_w, src_h);
	float2 texel = 1.0 / float2(src_w, src_h);
	float2 base_uv = (float2(p) + 0.5) / float2(dst_w, dst_h);

	float x = texel.x;
	float y = texel.y;

	float3 a = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(-2 * x, +2 * y), 0).rgb;
	float3 b = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(0 * x, +2 * y), 0).rgb;
	float3 c = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(+2 * x, +2 * y), 0).rgb;

	float3 d = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(-2 * x, 0 * y), 0).rgb;
	float3 e = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(0 * x, 0 * y), 0).rgb;
	float3 f = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(+2 * x, 0 * y), 0).rgb;

	float3 g = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(-2 * x, -2 * y), 0).rgb;
	float3 h = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(0 * x, -2 * y), 0).rgb;
	float3 i = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(+2 * x, -2 * y), 0).rgb;

	float3 j = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(-1 * x, +1 * y), 0).rgb;
	float3 k = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(+1 * x, +1 * y), 0).rgb;
	float3 l = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(-1 * x, -1 * y), 0).rgb;
	float3 m = src.SampleLevel(sfg_v2_smp_linear, base_uv + float2(+1 * x, -1 * y), 0).rgb;

	float3 out_rgb = 0.0;

	if (dst_mip == 0)
	{
		float3 g0 = (a + b + d + e) * (0.125 / 4.0);
		float3 g1 = (b + c + e + f) * (0.125 / 4.0);
		float3 g2 = (d + e + g + h) * (0.125 / 4.0);
		float3 g3 = (e + f + h + i) * (0.125 / 4.0);
		float3 g4 = (j + k + l + m) * (0.5 / 4.0);

		g0 *= sfg_v2_karis_average(g0);
		g1 *= sfg_v2_karis_average(g1);
		g2 *= sfg_v2_karis_average(g2);
		g3 *= sfg_v2_karis_average(g3);
		g4 *= sfg_v2_karis_average(g4);

		out_rgb = max(g0 + g1 + g2 + g3 + g4, 1e-4);
	}
	else
	{
		out_rgb = e * 0.125;
		out_rgb += (a + c + g + i) * 0.03125;
		out_rgb += (b + d + f + h) * 0.0625;
		out_rgb += (j + k + l + m) * 0.125;
	}

	dst[p] = float4(out_rgb, 1.0);
}
