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

float4 sfg_v2_smaa_rt_metrics()
{
	const float2 inv_size = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV).post_process.params2.xy;
	return float4(inv_size, 1.0 / inv_size);
}

float sfg_v2_smaa_threshold()
{
	return sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV).post_process.params2.z;
}

#if defined(SFG_SMAA_EDGES)
float4 smaa_sample_color(Texture2D<float4> tex, float2 uv)
{
	const float4 color = tex.SampleLevel(sfg_v2_smp_nearest, uv, 0);
	const float3 low = color.rgb * 12.92;
	const float3 high = 1.055 * pow(max(color.rgb, 0.0), 1.0 / 2.4) - 0.055;
	return float4(select(color.rgb <= 0.0031308, low, high), color.a);
}
#define SMAASamplePoint(tex, coord) smaa_sample_color(tex, coord)
#else
#define SMAASamplePoint(tex, coord) tex.SampleLevel(sfg_v2_smp_nearest, coord, 0)
#endif

#define SMAA_CUSTOM_SL
#define SMAA_RT_METRICS sfg_v2_smaa_rt_metrics()
#define SMAA_THRESHOLD sfg_v2_smaa_threshold()
#define SMAA_MAX_SEARCH_STEPS 16
#define SMAA_MAX_SEARCH_STEPS_DIAG 8
#define SMAA_CORNER_ROUNDING 25
#define SMAATexture2D(tex) Texture2D<float4> tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) tex.SampleLevel(sfg_v2_smp_linear, coord, 0)
#define SMAASampleLevelZeroPoint(tex, coord) tex.SampleLevel(sfg_v2_smp_nearest, coord, 0)
#define SMAASampleLevelZeroOffset(tex, coord, offset) tex.SampleLevel(sfg_v2_smp_linear, coord, 0, offset)
#define SMAASample(tex, coord) tex.SampleLevel(sfg_v2_smp_linear, coord, 0)
#define SMAASampleOffset(tex, coord, offset) tex.SampleLevel(sfg_v2_smp_linear, coord, 0, offset)
#define SMAA_FLATTEN [flatten]
#define SMAA_BRANCH [branch]
#define SMAATexture2DMS2(tex) Texture2DMS<float4, 2> tex
#define SMAALoad(tex, pos, sample) tex.Load(pos, sample)
#include "vendor/smaa/smaa.hlsl"

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float2 pixel_coord : TEXCOORD1;
	float4 offset[3] : TEXCOORD2;
};

vs_output VSMain(uint vertex_id : SV_VertexID)
{
	vs_output output = (vs_output)0;
	const float2 uv = float2((vertex_id << 1) & 2, vertex_id & 2);
	output.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
	output.uv = uv;
#if defined(SFG_SMAA_EDGES)
	SMAAEdgeDetectionVS(output.uv, output.offset);
#elif defined(SFG_SMAA_WEIGHTS)
	SMAABlendingWeightCalculationVS(output.uv, output.pixel_coord, output.offset);
#else
	SMAANeighborhoodBlendingVS(output.uv, output.offset[0]);
#endif
	return output;
}

float4 PSMain(vs_output input) : SV_TARGET
{
#if defined(SFG_SMAA_EDGES)
	Texture2D<float4> color = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS0);
	return float4(SMAAColorEdgeDetectionPS(input.uv, input.offset, color), 0.0, 0.0);
#elif defined(SFG_SMAA_WEIGHTS)
	Texture2D<float4> edges = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS0);
	Texture2D<float4> area = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS1);
	Texture2D<float4> search = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS2);
	return SMAABlendingWeightCalculationPS(input.uv, input.pixel_coord, input.offset, edges, area, search, float4(0.0, 0.0, 0.0, 0.0));
#else
	Texture2D<float4> color = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS0);
	Texture2D<float4> weights = sfg_get_texture<Texture2D<float4> >(SFG_V2_PASS1);
	return SMAANeighborhoodBlendingPS(input.uv, input.offset[0], color, weights);
#endif
}
