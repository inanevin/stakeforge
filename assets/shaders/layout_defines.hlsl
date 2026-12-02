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

#ifndef SFG_LAYOUT_DEFINES_HLSL
#define SFG_LAYOUT_DEFINES_HLSL

#define static_sampler_linear register(s0, space0)
#define static_sampler_nearest register(s1, space0)
#define static_sampler_nearest_repeat register(s2, space0)
#define static_sampler_shadow_2d register(s3, space0)
#define static_sampler_shadow_cube register(s4, space0)

struct sfg_globals
{
    float sfg_global_delta;
    float sfg_global_elapsed;
};

cbuffer sfg_constants : register(b0, space0)
{
   uint sfg_constant_global0;
   uint sfg_constant_rp0;
   uint sfg_constant_rp1;
   uint sfg_constant_rp2;
   uint sfg_constant_rp3;
   uint sfg_constant_rp4;
   uint sfg_constant_rp5;
   uint sfg_constant_rp6;
}


template<typename T>
ConstantBuffer<T> sfg_get_cbv(uint index)
{
    ConstantBuffer<T> b = ResourceDescriptorHeap[index];
    return b;
}

template<typename T>
StructuredBuffer<T> sfg_get_ssbo(uint index)
{
    StructuredBuffer<T> b = ResourceDescriptorHeap[index];
    return b;
}

template<typename T>
RWStructuredBuffer<T> sfg_get_rws_buffer(uint index)
{
    RWStructuredBuffer<T> b = ResourceDescriptorHeap[index];
    return b;
}

template<typename T>
T sfg_get_texture(uint index)
{
    T txt = ResourceDescriptorHeap[index];
    return txt;
}

template<typename T>
T sfg_get_texture_non_uniform(uint index)
{
    T txt = ResourceDescriptorHeap[NonUniformResourceIndex(index)];
    return txt;
}

#endif

