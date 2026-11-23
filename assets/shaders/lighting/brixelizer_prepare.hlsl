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

#include "layout_defines.hlsl"
#include "normal.hlsl"
#include "motion.hlsl"

[numthreads(8, 8, 1)]
void CSMain(uint3 thread_id : SV_DispatchThreadID)
{
    const gi_prepare_data data = sfg_get_cbv<gi_prepare_data>(sfg_constant_rp0);
    if (any(thread_id.xy >= data.size))
        return;

    Texture2D<float4> packed_normal = sfg_get_texture<Texture2D<float4> >(sfg_constant_rp1);
    RWTexture2D<float4> normals = sfg_get_texture<RWTexture2D<float4> >(sfg_constant_rp2);
    RWTexture2D<float4> history_light = sfg_get_texture<RWTexture2D<float4> >(sfg_constant_rp3);
    const uint2 pixel = thread_id.xy;
    normals[pixel] = float4(oct_decode(packed_normal.Load(int3(pixel, 0)).xy), 1.0);
    if (data.reset_history != 0)
        history_light[pixel] = 0.0;
}
