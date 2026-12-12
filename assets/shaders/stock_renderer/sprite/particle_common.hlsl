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

float4 sfg_sample_particle_texture(sfg_particle_input IN)
{
	Texture2D tex = sfg_get_texture_non_uniform<Texture2D>(IN.texture_index);
	return IN.is_linear_sample != 0 ? tex.Sample(sfg_smp_linear, IN.uv) : tex.Sample(sfg_smp_nearest, IN.uv);
}

#endif
