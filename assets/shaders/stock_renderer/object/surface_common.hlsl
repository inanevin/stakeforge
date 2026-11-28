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

#ifndef SFG_V2_OBJECT_SURFACE_COMMON_HLSL
#define SFG_V2_OBJECT_SURFACE_COMMON_HLSL

#include "stock_renderer/definitions/definitions.hlsl"
#include "packing_utils.hlsl"
#include "normal.hlsl"

struct sfg_v2_vertex_data
{
	float3 local_pos;
	float3 local_normal;
	float3 local_tangent;
	float2 uv;
};

struct sfg_v2_surface_input
{
	float3 world_pos;
	float3 world_normal;
	float3 world_tangent;
	float3 world_bitangent;
	float2 uv;
	bool is_front_face;
};

struct sfg_v2_lit_surface
{
	float4 albedo;
	float3 normal;
	float3 emissive;
	float ambient_occlusion;
	float roughness;
	float metallic;
	float alpha_cutoff;
};

struct sfg_v2_unlit_surface
{
	float4 albedo;
	float3 emissive;
	float alpha_cutoff;
};

sfg_v2_lit_surface sfg_v2_default_lit_surface(sfg_v2_surface_input IN)
{
	sfg_v2_lit_surface s;
	s.albedo = float4(1.0, 1.0, 1.0, 1.0);
	s.normal = IN.is_front_face ? IN.world_normal : -IN.world_normal;
	s.emissive = float3(0.0, 0.0, 0.0);
	s.ambient_occlusion = 1.0;
	s.roughness = 1.0;
	s.metallic = 0.0;
	s.alpha_cutoff = 0.5;
	return s;
}

sfg_v2_unlit_surface sfg_v2_default_unlit_surface()
{
	sfg_v2_unlit_surface s;
	s.albedo = float4(1.0, 1.0, 1.0, 1.0);
	s.emissive = float3(0.0, 0.0, 0.0);
	s.alpha_cutoff = 0.5;
	return s;
}

float2 sfg_v2_transform_uv(float2 uv, uint2 packed_tiling_offset)
{
	float2 tiling = unpack_half2x16(packed_tiling_offset.x);
	float2 offset = unpack_half2x16(packed_tiling_offset.y);
	return uv * tiling + offset;
}

float3 sfg_v2_unpack_world_normal(float3 raw_sample, float strength, sfg_v2_surface_input IN)
{
	float3 tangent_normal = raw_sample * 2.0 - 1.0;
	float2 normal_xy = tangent_normal.xy * strength;
	tangent_normal = float3(normal_xy, sqrt(saturate(1.0 - dot(normal_xy, normal_xy))));

	float3x3 tbn = float3x3(IN.world_tangent, IN.world_bitangent, IN.world_normal);
	float3 world_normal = normalize(mul(tangent_normal, tbn));
	return IN.is_front_face ? world_normal : -world_normal;
}

#endif
