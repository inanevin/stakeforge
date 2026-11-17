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
#include "lighting/ssao_common.hlsl"
#include "depth.hlsl"

[numthreads(8, 8, 1)]
void CSMain(uint3 dispatch_id : SV_DispatchThreadID)
{
    const ssao_params params = sfg_get_cbv<ssao_params>(sfg_constant_rp0);
    if (any(dispatch_id.xy >= params.quarter_size))
        return;

    Texture2D<float> source = sfg_get_texture<Texture2D<float> >(sfg_constant_rp1);
    RWTexture2DArray<float> destination = sfg_get_texture<RWTexture2DArray<float> >(sfg_constant_rp2);
    const uint2 layer_offset = uint2(dispatch_id.z & 3, dispatch_id.z >> 2);
    const uint2 full_pixel = dispatch_id.xy * 4 + layer_offset;
    float view_depth = 0.0f;
    if (all(full_pixel < params.full_size))
    {
        const float device_depth = source.Load(int3(full_pixel, 0));
        if (!is_background(device_depth))
            view_depth = params.depth_unpack.x / (device_depth + params.depth_unpack.y);
    }
    destination[dispatch_id] = view_depth;
}
