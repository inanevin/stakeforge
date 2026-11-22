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
#include "cubemap.hlsl"

SamplerState smp_linear : static_sampler_linear;

[numthreads(8, 8, 1)]
void CSMain(uint3 thread_id : SV_DispatchThreadID)
{
    const uint size = sfg_constant_rp14;
    if (any(thread_id.xy >= size) || thread_id.z >= 6)
        return;

    const float3 row0 = asfloat(uint3(sfg_constant_rp0, sfg_constant_rp1, sfg_constant_rp2));
    const float3 row1 = asfloat(uint3(sfg_constant_rp4, sfg_constant_rp5, sfg_constant_rp6));
    const float3 row2 = asfloat(uint3(sfg_constant_rp8, sfg_constant_rp9, sfg_constant_rp10));
    const float3 direction = cubemap_direction(thread_id.z, (float2(thread_id.xy) + 0.5) / float(size));
    const float3 source_direction = float3(dot(row0, direction), dot(row1, direction), dot(row2, direction));

    TextureCube<float4> source = sfg_get_texture<TextureCube<float4> >(sfg_constant_rp12);
    RWTexture2DArray<float4> destination = sfg_get_texture<RWTexture2DArray<float4> >(sfg_constant_rp13);
    destination[thread_id] = float4(source.SampleLevel(smp_linear, source_direction, asfloat(sfg_constant_rp15)).rgb, 1.0);
}
