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

#ifndef SFG_V2_LUT_HLSL
#define SFG_V2_LUT_HLSL

float3 sfg_v2_sample_lut_strip(Texture2D<float4> lut, SamplerState lut_sampler, float3 coordinate)
{
	uint width = 0;
	uint height = 0;
	lut.GetDimensions(width, height);
	float edge = float(height);
	float3 p = saturate(coordinate) * (edge - 1.0);
	float slice = floor(p.b);
	float2 uv0 = float2((slice * edge + p.r + 0.5) / float(width), (p.g + 0.5) / edge);
	float2 uv1 = float2((min(slice + 1.0, edge - 1.0) * edge + p.r + 0.5) / float(width), uv0.y);
	return lerp(lut.SampleLevel(lut_sampler, uv0, 0).rgb, lut.SampleLevel(lut_sampler, uv1, 0).rgb, frac(p.b));
}

float3 sfg_v2_linear_to_srgb(float3 color)
{
	return select(color <= 0.0031308, color * 12.92, 1.055 * pow(max(color, 0.0), 1.0 / 2.4) - 0.055);
}

#endif
