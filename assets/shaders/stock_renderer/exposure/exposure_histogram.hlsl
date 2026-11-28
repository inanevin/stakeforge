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

groupshared uint histogram[256];

[numthreads(16, 16, 1)]
void CSMain(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex)
{
	RWTexture2D<uint> output = sfg_get_texture<RWTexture2D<uint> >(SFG_V2_PASS0);
	if (SFG_V2_PASS1 != 0)
	{
		output[uint2(lane, 0)] = 0;
		return;
	}

	histogram[lane] = 0;
	GroupMemoryBarrierWithGroupSync();

	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	Texture2D<float4> input = sfg_get_texture<Texture2D<float4> >(scene.lighting_texture);
	uint width = 0;
	uint height = 0;
	input.GetDimensions(width, height);

	uint2 pixel = id.xy * 2;
	if (pixel.x < width && pixel.y < height)
	{
		float luminance = dot(max(input.Load(int3(pixel, 0)).rgb, 0.0), float3(0.2126, 0.7152, 0.0722));
		uint bin = luminance <= 1e-6 ? 0 : 1 + uint(saturate((log2(luminance) + 16.0) / 32.0) * 254.0);
		InterlockedAdd(histogram[bin], 1);
	}

	GroupMemoryBarrierWithGroupSync();
	InterlockedAdd(output[uint2(lane, 0)], histogram[lane]);
}
