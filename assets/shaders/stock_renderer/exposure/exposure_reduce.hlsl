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

groupshared uint bins[256];

[numthreads(256, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex)
{
	Texture2D<uint> histogram = sfg_get_texture<Texture2D<uint> >(SFG_V2_PASS0);
	bins[lane] = histogram.Load(int3(lane, 0, 0));
	GroupMemoryBarrierWithGroupSync();
	if (lane != 0)
		return;

	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	ConstantBuffer<sfg_v2_gpu_exposure> data = sfg_get_cbv<sfg_v2_gpu_exposure>(scene.exposure_cbv);
	RWTexture2D<float> output = sfg_get_texture<RWTexture2D<float> >(SFG_V2_PASS1);

	float count = 0.0;
	for (uint i = 1; i < 256; ++i)
		count += float(bins[i]);

	float low = count * data.low_percentile;
	float high = count * data.high_percentile;
	float prefix = 0.0;
	float weight = 0.0;
	float sum = 0.0;

	for (uint bin = 1; bin < 256; ++bin)
	{
		float samples = float(bins[bin]);
		float kept = max(0.0, min(prefix + samples, high) - max(prefix, low));
		sum += kept * (-16.0 + (float(bin - 1) + 0.5) * (32.0 / 254.0));
		weight += kept;
		prefix += samples;
	}

	float target = weight > 0.0 ? log2(data.middle_gray) - sum / weight : data.max_ev;
	target = clamp(target, data.min_ev, data.max_ev);
	float adapted = target;

	if (data.reset_history == 0)
	{
		float previous = output[uint2(0, 0)];
		float speed = target > previous ? data.brighten_speed : data.darken_speed;
		ConstantBuffer<sfg_globals> globals = sfg_get_cbv<sfg_globals>(sfg_constant_global0);
		float blend = 1.0 - exp(-speed * max(globals.sfg_global_delta, 0.0));
		adapted = clamp(lerp(previous, target, blend), data.min_ev, data.max_ev);
	}

	output[uint2(0, 0)] = adapted;
}
