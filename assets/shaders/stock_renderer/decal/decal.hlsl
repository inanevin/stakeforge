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

#include "stock_renderer/decal/decal_common.hlsl"

SFG_MATERIAL_PARAM_VEC4("tint", sfg_color_hdr)
SFG_MATERIAL_PARAM_VEC4("orm")
SFG_MATERIAL_PARAM_VEC4("emissive", sfg_color_hdr)

struct material_data
{
	float4 tint;
	float4 orm;
	float4 emissive;
};

sfg_decal_surface sfg_eval_decal(sfg_decal_input IN, sfg_gpu_material mat, material_data data)
{
	const float4 albedo = sfg_sample_decal_texture(IN) * data.tint;

	sfg_decal_surface surface;
	surface.albedo = albedo;
	surface.orm = float4(data.orm.rgb, albedo.a * data.orm.a);
	surface.emissive = float4(data.emissive.rgb, albedo.a * data.emissive.a);
	return surface;
}

#include "stock_renderer/decal/decal_pass.hlsl"
