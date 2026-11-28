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

#include "stock_renderer/definitions/definitions.hlsl"

SFG_MATERIAL_PARAM_VEC4("zenith_color", sfg_color)
SFG_MATERIAL_PARAM_VEC4("horizon_color", sfg_color)
SFG_MATERIAL_PARAM_VEC4("ground_color", sfg_color)

struct material_data
{
	float4 zenith_color;
	float4 horizon_color;
	float4 ground_color;
};

float3 sfg_eval_sky(float3 direction, sfg_v2_gpu_material mat, material_data mat_data)
{
	const float horizon = direction.y;
	return horizon >= 0.0
		? lerp(mat_data.horizon_color.rgb, mat_data.zenith_color.rgb, saturate(horizon))
		: lerp(mat_data.horizon_color.rgb, mat_data.ground_color.rgb, saturate(-horizon));
}

#include "stock_renderer/sky/skybox_pass.hlsl"
