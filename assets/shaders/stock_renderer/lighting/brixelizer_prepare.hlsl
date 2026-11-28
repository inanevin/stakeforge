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
#include "normal.hlsl"

[numthreads(8, 8, 1)]
void CSMain(uint3 thread_id : SV_DispatchThreadID)
{
	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	if (any(thread_id.xy >= scene.gi.size))
		return;

	Texture2D<float4> packed_normal = sfg_get_texture<Texture2D<float4> >(scene.gbuffer_normal_texture);
	RWTexture2D<float4> normals = sfg_get_texture<RWTexture2D<float4> >(SFG_V2_PASS0);
	RWTexture2D<float4> history_light = sfg_get_texture<RWTexture2D<float4> >(SFG_V2_PASS1);
	const uint2 pixel = thread_id.xy;
	normals[pixel] = float4(oct_decode(packed_normal.Load(int3(pixel, 0)).xy), 1.0);
	if (scene.gi.reset_history != 0)
		history_light[pixel] = 0.0;
}
