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

SFG_MATERIAL_TEXTURE("cubemap", sfg_texturecube)
SFG_MATERIAL_SAMPLER("cubemap")
SFG_MATERIAL_PARAM_VEC4("tint", sfg_color, 1.0, 1.0, 1.0, 1.0)
SFG_MATERIAL_PARAM_F32("exposure", 0.0, -16.0, 16.0)
SFG_MATERIAL_PARAM_F32("saturation", 1.0, 0.0, 2.0)
SFG_MATERIAL_PARAM_F32("blur", 0.0, 0.0, 1.0)
SFG_MATERIAL_PARAM_F32("rotation_x", 0.0, -180.0, 180.0)
SFG_MATERIAL_PARAM_F32("rotation_y", 0.0, -180.0, 180.0)
SFG_MATERIAL_PARAM_F32("rotation_z", 0.0, -180.0, 180.0)

struct material_data
{
	float4 tint;
	float exposure;
	float saturation;
	float blur;
	float rotation_x;
	float rotation_y;
	float rotation_z;
};

float3 sfg_eval_sky(float3 direction, sfg_v2_gpu_material mat, material_data mat_data)
{
	const float3 angles = -radians(float3(mat_data.rotation_x, mat_data.rotation_y, mat_data.rotation_z));
	const float3 s = sin(angles);
	const float3 c = cos(angles);

	float3 sample_dir = direction;
	sample_dir.xy = float2(c.z * sample_dir.x - s.z * sample_dir.y, s.z * sample_dir.x + c.z * sample_dir.y);
	sample_dir.xz = float2(c.y * sample_dir.x + s.y * sample_dir.z, -s.y * sample_dir.x + c.y * sample_dir.z);
	sample_dir.yz = float2(c.x * sample_dir.y - s.x * sample_dir.z, s.x * sample_dir.y + c.x * sample_dir.z);

	TextureCube cubemap = sfg_get_texture_non_uniform<TextureCube>(mat.texture_indices[0]);
	SamplerState cubemap_sampler = sfg_v2_get_sampler_state_non_uniform(sfg_v2_get_material_sampler_index(mat, 0));

	uint width = 0;
	uint height = 0;
	uint mip_count = 0;
	cubemap.GetDimensions(0, width, height, mip_count);
	const float mip = saturate(mat_data.blur) * float(mip_count - 1);

	float3 color = cubemap.SampleLevel(cubemap_sampler, normalize(sample_dir), mip).rgb;
	const float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));
	color = max(lerp(luminance.xxx, color, mat_data.saturation), 0.0);
	return color * mat_data.tint.rgb * exp2(mat_data.exposure);
}

#include "stock_renderer/sky/skybox_pass.hlsl"
