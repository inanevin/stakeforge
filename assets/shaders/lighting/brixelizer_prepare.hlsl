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
#include "render_pass_defines.hlsl"
#include "normal.hlsl"
#include "depth.hlsl"

struct gi_prepare_data
{
    float4x4 previous_view_proj;
    uint2 size;
    uint frame;
    uint reset_history;
};

[numthreads(8, 8, 1)]
void CSMain(uint3 thread_id : SV_DispatchThreadID)
{
    const gi_prepare_data data = sfg_get_cbv<gi_prepare_data>(sfg_constant_rp0);
    if (any(thread_id.xy >= data.size))
        return;

    const render_pass_data_view view = sfg_get_cbv<render_pass_data_view>(sfg_constant_rp1);
    Texture2D<float4> packed_normal = sfg_get_texture<Texture2D<float4> >(sfg_constant_rp2);
    Texture2D<float> depth = sfg_get_texture<Texture2D<float> >(view.depth_texture_index);
    RWTexture2D<float4> normals = sfg_get_texture<RWTexture2D<float4> >(sfg_constant_rp3);
    RWTexture2D<float2> motion = sfg_get_texture<RWTexture2D<float2> >(sfg_constant_rp4);
    RWTexture2D<float4> history_light = sfg_get_texture<RWTexture2D<float4> >(sfg_constant_rp5);
    const uint2 pixel = thread_id.xy;
    const float2 uv = (float2(pixel) + 0.5) / float2(data.size);
    const float device_depth = depth.Load(int3(pixel, 0));
    normals[pixel] = float4(oct_decode(packed_normal.Load(int3(pixel, 0)).xy), 1.0);
    float2 velocity = 0.0;
    if (device_depth > 0.0)
    {
        const float3 position = reconstruct_world_position(uv, device_depth, view.inv_view_proj);
        const float4 previous_clip = mul(data.previous_view_proj, float4(position, 1.0));
        if (previous_clip.w > 0.0)
            velocity = previous_clip.xy / previous_clip.w * float2(0.5, -0.5) + 0.5 - uv;
    }
    motion[pixel] = velocity;
    if (data.reset_history != 0)
        history_light[pixel] = 0.0;
}
