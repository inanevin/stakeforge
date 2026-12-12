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

#ifndef SFG_DECAL_COMMON_HLSL
#define SFG_DECAL_COMMON_HLSL

#include "stock_renderer/definitions/definitions.hlsl"

struct sfg_gpu_decal
{
	column_major float3x4 model;
	column_major float3x4 inverse_model;
	float4 uv_rect;
	float4 tint;
	float opacity;
	float angle_fade_cos;
	uint material_index;
	uint texture_index;
};

struct sfg_decal_input
{
	float2 uv;
	float2 uv_dx;
	float2 uv_dy;
	float3 world_pos;
	float3 normal;
	uint texture_index;
};

struct sfg_decal_surface
{
	float4 albedo;
	float4 orm;
	float4 emissive;
};

float4 sfg_sample_decal_texture(sfg_decal_input IN)
{
	Texture2D<float4> texture = sfg_get_texture_non_uniform<Texture2D<float4> >(IN.texture_index);
	return texture.SampleGrad(sfg_smp_linear, IN.uv, IN.uv_dx, IN.uv_dy);
}

#endif
