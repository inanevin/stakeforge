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

#ifndef SFG_MOTION_HLSL
#define SFG_MOTION_HLSL

struct gi_prepare_data
{
    float4x4 previous_view_proj;
    uint2 size;
    uint previous_entities;
    uint reset_history;
    uint previous_bones;
    uint3 padding;
};

float2 get_motion_vector(float4 current_clip, float4 previous_clip)
{
    if (current_clip.w <= 0.0 || previous_clip.w <= 0.0)
        return 0.0;

    return (previous_clip.xy / previous_clip.w - current_clip.xy / current_clip.w) * float2(0.5, -0.5);
}

#endif
