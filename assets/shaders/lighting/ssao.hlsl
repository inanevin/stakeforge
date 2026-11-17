// -------------------------------------------------------------------------------------------------------------------------------------------------------------------------
//  This file is a part of: Stakeforge Engine
//  https://github.com/inanevin/StakeforgeEngine
//  
//  Author: Inan Evin
//  http://www.inanevin.com
//  
//  Copyright (c) [2025-] [Inan Evin]
//  
//  Stakeforge is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, version 3 of the License.
//
//  Stakeforge is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with Stakeforge. If not, see <https://www.gnu.org/licenses/>.
//
//  As an additional permission under section 7 of GPLv3, the copyright
//  holders grant the Stakeforge Game Linking Exception, version 1.0,
//  in GAME-LINKING-EXCEPTION.md.
// -------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// This code contains NVIDIA Confidential Information and is disclosed to you
// under a form of NVIDIA software license agreement provided separately to you.
//
// Notice
// NVIDIA Corporation and its licensors retain all intellectual property and
// proprietary rights in and to this software and related documentation and
// any modifications thereto. Any use, reproduction, disclosure, or
// distribution of this software and related documentation without an express
// license agreement from NVIDIA Corporation is strictly prohibited.
//
// ALL NVIDIA DESIGN SPECIFICATIONS, CODE ARE PROVIDED "AS IS.". NVIDIA MAKES
// NO WARRANTIES, EXPRESSED, IMPLIED, STATUTORY, OR OTHERWISE WITH RESPECT TO
// THE MATERIALS, AND EXPRESSLY DISCLAIMS ALL IMPLIED WARRANTIES OF NONINFRINGEMENT,
// MERCHANTABILITY, AND FITNESS FOR A PARTICULAR PURPOSE.
//
// Information and code furnished is believed to be accurate and reliable.
// However, NVIDIA Corporation assumes no responsibility for the consequences of use of such
// information or for any infringement of patents or other rights of third parties that may
// result from its use. No license is granted by implication or otherwise under any patent
// or patent rights of NVIDIA Corporation. Details are subject to change without notice.
// This code supersedes and replaces all information previously supplied.
// NVIDIA Corporation products are not authorized for use as critical
// components in life support devices or systems without express written approval of
// NVIDIA Corporation.
//
// Copyright (c) 2008-2021 NVIDIA Corporation. All rights reserved.

#include "lighting/ssao_common.hlsl"
#include "normal.hlsl"

[numthreads(8, 8, 1)]
void CSMain(uint3 dispatch_id : SV_DispatchThreadID)
{
    const ssao_params params = sfg_get_cbv<ssao_params>(sfg_constant_rp0);
    const uint2 layer_offset = uint2(dispatch_id.z & 3, dispatch_id.z >> 2);
    const uint2 full_pixel = dispatch_id.xy * 4 + layer_offset;
    if (any(full_pixel >= params.full_size))
        return;

    Texture2DArray<float> depth = sfg_get_texture<Texture2DArray<float> >(sfg_constant_rp1);
    Texture2D<float4> normals = sfg_get_texture<Texture2D<float4> >(sfg_constant_rp2);
    RWTexture2D<float2> output = sfg_get_texture<RWTexture2D<float2> >(sfg_constant_rp3);
    const float view_depth = depth.Load(int4(dispatch_id, 0));
    if (view_depth == 0.0f)
    {
        output[full_pixel] = float2(1.0f, 0.0f);
        return;
    }

    // reconstruct the receiver once, then sample its interleaved layer
    const float3 position = ssao_view_position(full_pixel, view_depth, params);
    const float3 world_normal = oct_decode(normals.Load(int3(full_pixel, 0)).xy);
    const float3 normal = normalize(mul((float3x3)params.view_matrix, world_normal));
    const float radius_pixels = params.radius_to_screen / view_depth;
    if (radius_pixels < 1.0f)
    {
        output[full_pixel] = float2(1.0f, min(view_depth, 65504.0f));
        return;
    }

    const float step_pixels = (radius_pixels * 0.25f) / (float(params.num_steps) + 1.0f);
    const float2 jitter = frac((float(dispatch_id.z) + 0.5f) * float2(0.61803398875f, 0.75487766625f));
    const float angle_step = 2.0f * SFG_SSAO_PI / float(params.num_dirs);
    const float rotation = jitter.x * angle_step * params.random_rot_strength;
    const int2 last_pixel = (int2(params.full_size) - 1 - int2(layer_offset)) / 4;
    float small_occlusion = 0.0f;
    float large_occlusion = 0.0f;

    // the first sample retains the separate contact-detail weight
    for (uint direction_index = 0; direction_index < params.num_dirs; ++direction_index)
    {
        const float angle = rotation + angle_step * float(direction_index);
        const float2 direction = float2(cos(angle), sin(angle));
        float ray_pixels = 1.0f + jitter.y * step_pixels;
        for (uint step_index = 0; step_index < params.num_steps; ++step_index)
        {
            const int2 sample_pixel = clamp(int2(dispatch_id.xy) + int2(round(ray_pixels * direction)), int2(0, 0), last_pixel);
            ray_pixels += step_pixels;
            if (all(sample_pixel == int2(dispatch_id.xy)))
                continue;

            const float sample_depth = depth.Load(int4(sample_pixel, dispatch_id.z, 0));
            if (sample_depth == 0.0f)
                continue;
            const uint2 sample_full_pixel = uint2(sample_pixel) * 4 + layer_offset;
            const float3 sample_position = ssao_view_position(sample_full_pixel, sample_depth, params);
            const float sample_occlusion = ssao_obscurance(position, normal, sample_position, params);
            if (step_index == 0)
                small_occlusion += sample_occlusion;
            else
                large_occlusion += sample_occlusion;
        }
    }

    // write the interleaved result directly to its full-resolution pixel
    const float occlusion = (small_occlusion * params.small_scale * 2.0f + large_occlusion * params.large_scale) / (float(params.num_dirs * params.num_steps) * (1.0f - params.bias));
    const float ao = saturate(1.0f - 2.0f * occlusion * params.intensity);
    output[full_pixel] = float2(ao, min(view_depth, 65504.0f));
}
