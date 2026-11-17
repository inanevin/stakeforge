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

SamplerState smp_linear : static_sampler_linear;

void accumulate_blur_sample(float2 sample_value, float radius, float slope, float center_depth, float sharpness, inout float ao_sum, inout float weight_sum)
{
    if (sample_value.y == 0.0f)
        return;
    const float depth_delta = (sample_value.y - slope * radius - center_depth) * sharpness;
    const float weight = exp2(-radius * radius * 0.08f - depth_delta * depth_delta);
    ao_sum += weight * sample_value.x;
    weight_sum += weight;
}

[numthreads(8, 8, 1)]
void CSMain(uint3 dispatch_id : SV_DispatchThreadID)
{
    const ssao_params params = sfg_get_cbv<ssao_params>(sfg_constant_rp0);
    const uint2 pixel = dispatch_id.xy;
    if (any(pixel >= params.full_size))
        return;

    Texture2D<float2> source = sfg_get_texture<Texture2D<float2> >(sfg_constant_rp1);
    const float2 center = source.Load(int3(pixel, 0));
    float ao_sum = center.x;
    float weight_sum = 1.0f;
    if (center.y != 0.0f)
    {
        const int2 axis = sfg_constant_rp3 == 0 ? int2(1, 0) : int2(0, 1);
        const float2 uv = (float2(pixel) + 0.5f) * params.inv_full;
        [unroll]
        for (int side = -1; side <= 1; side += 2)
        {
            const int2 direction = axis * side;
            const int2 near_pixel = clamp(int2(pixel) + direction, int2(0, 0), int2(params.full_size) - 1);
            const float2 near_sample = source.Load(int3(near_pixel, 0));
            const float slope = near_sample.y - center.y;
            accumulate_blur_sample(near_sample, 1.0f, slope, center.y, params.blur_sharpness, ao_sum, weight_sum);

            const int2 next_pixel = clamp(int2(pixel) + direction * 2, int2(0, 0), int2(params.full_size) - 1);
            const float2 next_sample = source.Load(int3(next_pixel, 0));
            accumulate_blur_sample(next_sample, 2.0f, slope, center.y, params.blur_sharpness, ao_sum, weight_sum);

            const float2 far_uv = uv + float2(direction) * (3.5f * params.inv_full);
            const float2 far_sample = source.SampleLevel(smp_linear, far_uv, 0);
            accumulate_blur_sample(far_sample, 3.0f, slope, center.y, params.blur_sharpness, ao_sum, weight_sum);
        }
    }

    const float ao = ao_sum / weight_sum;
    if (sfg_constant_rp3 == 0)
    {
        RWTexture2D<float2> output = sfg_get_texture<RWTexture2D<float2> >(sfg_constant_rp2);
        output[pixel] = float2(ao, center.y);
    }
    else
    {
        RWTexture2D<unorm float> output = sfg_get_texture<RWTexture2D<unorm float> >(sfg_constant_rp2);
        output[pixel] = pow(saturate(ao), params.power);
    }
}
