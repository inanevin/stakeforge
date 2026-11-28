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

#include "stock_renderer/object/surface_common.hlsl"

SFG_MATERIAL_TEXTURE("albedo", sfg_texture2d)
SFG_MATERIAL_TEXTURE("emissive", sfg_texture2d)
SFG_MATERIAL_SAMPLER("albedo")
SFG_MATERIAL_SAMPLER("emissive")
SFG_MATERIAL_PARAM_VEC4("base_color_factor", sfg_color)
SFG_MATERIAL_PARAM_VEC4("emissive_factor", sfg_color_hdr)
SFG_MATERIAL_PARAM_F32("alpha_cutoff", 0.5, 0.0, 1.0)
SFG_MATERIAL_PARAM_VEC4("albedo_tiling_offset", sfg_pack_uint2)
SFG_MATERIAL_PARAM_VEC4("emissive_tiling_offset", sfg_pack_uint2)

struct material_data
{
	float4 base_color_factor;
	float4 emissive_factor;
	float alpha_cutoff;
	uint2 albedo_tiling_offset;
	uint2 emissive_tiling_offset;
};

float4 sample_albedo(float2 uv, sfg_v2_gpu_material mat, material_data mat_data)
{
	float2 albedo_uv = sfg_v2_transform_uv(uv, mat_data.albedo_tiling_offset);
	return sfg_v2_sample_material_tex2d(mat, 0, albedo_uv) * mat_data.base_color_factor;
}

float sfg_eval_alpha_test(float2 uv, sfg_v2_gpu_material mat, material_data mat_data)
{
	return sample_albedo(uv, mat, mat_data).a - mat_data.alpha_cutoff;
}

sfg_v2_unlit_surface sfg_eval_surface(sfg_v2_surface_input IN, sfg_v2_gpu_material mat, material_data mat_data)
{
	float2 emissive_uv = sfg_v2_transform_uv(IN.uv, mat_data.emissive_tiling_offset);

	sfg_v2_unlit_surface surface = sfg_v2_default_unlit_surface();
	surface.albedo = sample_albedo(IN.uv, mat, mat_data);
	surface.emissive = sfg_v2_sample_material_tex2d(mat, 1, emissive_uv).rgb * mat_data.emissive_factor.rgb;
	surface.alpha_cutoff = mat_data.alpha_cutoff;
	return surface;
}

#include "stock_renderer/object/unlit_pass.hlsl"
