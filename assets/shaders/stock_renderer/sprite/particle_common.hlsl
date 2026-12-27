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

#ifndef SFG_PARTICLE_COMMON_HLSL
#define SFG_PARTICLE_COMMON_HLSL

#include "stock_renderer/definitions/definitions.hlsl"

struct sfg_particle_input
{
	float2 uv;
	float3 world_pos;
	float4 color;
	uint texture_index;
	uint is_linear_sample;
};

struct sfg_particle_lit_input
{
	float2 uv;
	float2 local_uv;
	float3 world_pos;
	float3 world_normal;
	float3 world_tangent;
	float3 world_bitangent;
	float4 color;
	uint texture_index;
	uint is_linear_sample;
};

struct sfg_particle_lit_surface
{
	float4 albedo;
	float3 normal;
	float3 emissive;
	float ambient_occlusion;
	float roughness;
	float metallic;
};

sfg_particle_lit_surface sfg_default_particle_lit_surface(sfg_particle_lit_input IN)
{
	sfg_particle_lit_surface s;
	s.albedo = float4(1.0, 1.0, 1.0, 1.0);
	s.normal = IN.world_normal;
	s.emissive = float3(0.0, 0.0, 0.0);
	s.ambient_occlusion = 1.0;
	s.roughness = 1.0;
	s.metallic = 0.0;
	return s;
}

float4 sfg_sample_particle_texture(sfg_particle_input IN)
{
	Texture2D tex = sfg_get_texture_non_uniform<Texture2D>(IN.texture_index);
	return IN.is_linear_sample != 0 ? tex.Sample(sfg_smp_linear, IN.uv) : tex.Sample(sfg_smp_nearest, IN.uv);
}

float4 sfg_sample_particle_texture(sfg_particle_lit_input IN)
{
	Texture2D tex = sfg_get_texture_non_uniform<Texture2D>(IN.texture_index);
	return IN.is_linear_sample != 0 ? tex.Sample(sfg_smp_linear, IN.uv) : tex.Sample(sfg_smp_nearest, IN.uv);
}

float3 sfg_eval_particle_world_normal(float3 raw_normal_sample, float normal_strength, float spherical_normal, sfg_particle_lit_input IN)
{
	float3 tangent_normal = float3(0.0, 0.0, 1.0);

	if (normal_strength > 0.001)
	{
		float2 normal_xy = (raw_normal_sample.xy * 2.0 - 1.0) * normal_strength;
		tangent_normal = float3(normal_xy, sqrt(saturate(1.0 - dot(normal_xy, normal_xy))));
	}

	if (spherical_normal > 0.001)
	{
		float2 sphere_xy = clamp(IN.local_uv * 2.0 - 1.0, -1.0, 1.0);
		float sphere_z = sqrt(saturate(1.0 - dot(sphere_xy, sphere_xy)));
		float3 sphere_normal = normalize(lerp(float3(0.0, 0.0, 1.0), float3(sphere_xy, max(sphere_z, 0.1)), spherical_normal));
		tangent_normal = normalize(float3(sphere_normal.xy + tangent_normal.xy, sphere_normal.z * tangent_normal.z));
	}

	float3x3 tbn = float3x3(IN.world_tangent, IN.world_bitangent, IN.world_normal);
	return normalize(mul(tangent_normal, tbn));
}

#endif
