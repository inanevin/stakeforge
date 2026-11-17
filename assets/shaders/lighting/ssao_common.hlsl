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

#ifndef SFG_SSAO_COMMON
#define SFG_SSAO_COMMON

#include "layout_defines.hlsl"

#define SFG_SSAO_PI 3.14159265358979323846f

struct ssao_params
{
    float4x4 view_matrix;
    float4 uv_to_view;
    uint2 full_size;
    uint2 quarter_size;
    float2 inv_full;
    float2 depth_unpack;
    float radius_to_screen;
    float negative_inv_radius_squared;
    float bias;
    float intensity;
    float power;
    float blur_sharpness;
    float small_scale;
    float large_scale;
    uint num_dirs;
    uint num_steps;
    float random_rot_strength;
    float padding;
};

float3 ssao_view_position(uint2 pixel, float view_depth, ssao_params params)
{
    const float2 uv = (float2(pixel) + 0.5f) * params.inv_full;
    const float2 ray = uv * params.uv_to_view.xy + params.uv_to_view.zw;
    return float3(ray * view_depth, -view_depth);
}

float ssao_obscurance(float3 position, float3 normal, float3 sample_position, ssao_params params)
{
    const float3 delta = sample_position - position;
    const float distance_squared = dot(delta, delta);
    const float normal_cosine = dot(normal, delta) * rsqrt(distance_squared);
    const float attenuation = saturate(distance_squared * params.negative_inv_radius_squared + 1.0f);
    return saturate(normal_cosine - params.bias) * attenuation;
}

#endif
