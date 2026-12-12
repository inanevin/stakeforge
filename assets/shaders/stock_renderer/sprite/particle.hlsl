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

#include "stock_renderer/sprite/particle_common.hlsl"

SFG_MATERIAL_TEXTURE("texture", sfg_texture2d)
SFG_MATERIAL_SAMPLER("texture")
SFG_MATERIAL_PARAM_VEC4("tint", sfg_color_hdr)

struct material_data
{
	float4 tint;
};

float4 sfg_eval_particle(sfg_particle_input IN, sfg_gpu_material mat, material_data mat_data)
{
	return sfg_sample_material_tex2d(mat, 0, IN.uv) * IN.color * mat_data.tint;
}

#include "stock_renderer/sprite/particle_pass.hlsl"
