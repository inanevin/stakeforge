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

#ifndef SFG_V2_POST_COMMON_HLSL
#define SFG_V2_POST_COMMON_HLSL

#include "stock_renderer/definitions/definitions.hlsl"
#include "stock_renderer/post/lpm.hlsl"
#include "stock_renderer/post/lut.hlsl"

float3 sfg_v2_white_balance(float3 color, float temperature, float tint)
{
	float3 gains = float3(1.0 + temperature * 0.1 - tint * 0.05, 1.0 + tint * 0.1, 1.0 - temperature * 0.1 - tint * 0.05);
	return max(color * gains, 0.0);
}

float3 sfg_v2_adjust_saturation(float3 color, float saturation)
{
	float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));
	return lerp(luminance.xxx, color, saturation);
}

// Erik Reinhard, Michael Stark, Peter Shirley, James Ferwerda - https://www-old.cs.utah.edu/docs/techreports/2002/pdf/UUCS-02-001.pdf
float3 sfg_v2_reinhard_extended(float3 color, float white_point)
{
	float white_squared = white_point * white_point;
	return saturate(color * (1.0 + color / white_squared) / (1.0 + color));
}

float3 sfg_v2_apply_post_process(float3 color, sfg_v2_gpu_scene scene)
{
	const sfg_v2_gpu_post_process pp = scene.post_process;
	ConstantBuffer<sfg_v2_gpu_tonemap> data = sfg_get_cbv<sfg_v2_gpu_tonemap>(scene.tonemap_cbv);

	float exposure = exp2(pp.params0.y);
	if (data.exposure_index != SFG_V2_INVALID_GPU_INDEX)
	{
		Texture2D<float> exposure_texture = sfg_get_texture<Texture2D<float> >(data.exposure_index);
		exposure *= exp2(exposure_texture.Load(int3(0, 0, 0)));
	}

	color *= exposure;
	color = sfg_v2_white_balance(max(color, 0.0), pp.params1.x, pp.params1.y);
	color = max(sfg_v2_adjust_saturation(color, pp.params0.z), 0.0);

	uint tonemap_mode = (uint)pp.params1.z;
	if (tonemap_mode == 1)
		color = sfg_v2_reinhard_extended(color, max(pp.params0.w, 0.001));
	else if (tonemap_mode == 2)
	{
		Texture2D<float4> aces_lut = sfg_get_texture<Texture2D<float4> >(data.aces_index);
		color = sfg_v2_sample_lut_strip(aces_lut, sfg_v2_smp_linear, log2(1.0 + color * 64.0) / 16.0);
	}
	else if (tonemap_mode == 3)
		LpmFilter(color.r, color.g, color.b, data.lpm_shoulder != 0, false, false, false, false, false);

	color = saturate(color);

	if (data.lut_index != SFG_V2_INVALID_GPU_INDEX && data.lut_strength > 0.0)
	{
		Texture2D<float4> lut = sfg_get_texture<Texture2D<float4> >(data.lut_index);
		float3 graded = sfg_v2_sample_lut_strip(lut, sfg_v2_smp_linear, sfg_v2_linear_to_srgb(color));
		color = lerp(color, graded, data.lut_strength);
	}

	return color;
}

#endif
