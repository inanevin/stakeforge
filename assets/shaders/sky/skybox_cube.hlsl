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

#include "layout_defines.hlsl"
#include "render_pass_defines.hlsl"
#include "fog.hlsl"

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

struct vs_output
{
	float4 pos : SV_POSITION;
	float3 direction : TEXCOORD0;
	float3 cubemap_direction : TEXCOORD1;
};

static const float3 SFG_SKYBOX_VERTICES[36] = {
	float3(-1.0, -1.0, -1.0), float3(-1.0, 1.0, -1.0), float3(1.0, 1.0, -1.0),
	float3(1.0, 1.0, -1.0), float3(1.0, -1.0, -1.0), float3(-1.0, -1.0, -1.0),
	float3(-1.0, -1.0, 1.0), float3(1.0, -1.0, 1.0), float3(1.0, 1.0, 1.0),
	float3(1.0, 1.0, 1.0), float3(-1.0, 1.0, 1.0), float3(-1.0, -1.0, 1.0),
	float3(-1.0, 1.0, -1.0), float3(-1.0, 1.0, 1.0), float3(1.0, 1.0, 1.0),
	float3(1.0, 1.0, 1.0), float3(1.0, 1.0, -1.0), float3(-1.0, 1.0, -1.0),
	float3(-1.0, -1.0, -1.0), float3(1.0, -1.0, -1.0), float3(1.0, -1.0, 1.0),
	float3(1.0, -1.0, 1.0), float3(-1.0, -1.0, 1.0), float3(-1.0, -1.0, -1.0),
	float3(-1.0, -1.0, 1.0), float3(-1.0, 1.0, 1.0), float3(-1.0, 1.0, -1.0),
	float3(-1.0, 1.0, -1.0), float3(-1.0, -1.0, -1.0), float3(-1.0, -1.0, 1.0),
	float3(1.0, -1.0, -1.0), float3(1.0, 1.0, -1.0), float3(1.0, 1.0, 1.0),
	float3(1.0, 1.0, 1.0), float3(1.0, -1.0, 1.0), float3(1.0, -1.0, -1.0)
};

vs_output VSMain(uint vertex_id : SV_VertexID)
{
	render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
	material_data material = sfg_get_cbv<material_data>(sfg_constant_mat0);
	vs_output output = (vs_output)0;
	output.direction = SFG_SKYBOX_VERTICES[vertex_id];
	const float4 clip = mul(view_data.view_proj, float4(output.direction, 0.0));
	output.pos = float4(clip.xy, 0.0, clip.w);

	const float3 angles = -radians(float3(material.rotation_x, material.rotation_y, material.rotation_z));
	const float3 s = sin(angles);
	const float3 c = cos(angles);
	float3 direction = output.direction;
	direction.xy = float2(c.z * direction.x - s.z * direction.y, s.z * direction.x + c.z * direction.y);
	direction.xz = float2(c.y * direction.x + s.y * direction.z, -s.y * direction.x + c.y * direction.z);
	direction.yz = float2(c.x * direction.y - s.x * direction.z, s.x * direction.y + c.x * direction.z);
	output.cubemap_direction = direction;
	return output;
}

float4 PSMain(vs_output input) : SV_TARGET
{
	render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
	render_pass_data_lighting lighting_data = sfg_get_cbv<render_pass_data_lighting>(SFG_RENDER_PASS_LIGHTING);
	render_pass_data_fog fog_data = sfg_get_cbv<render_pass_data_fog>(SFG_RENDER_PASS_FOG);
	material_data material = sfg_get_cbv<material_data>(sfg_constant_mat0);
	TextureCube cubemap = sfg_get_texture<TextureCube>(sfg_constant_mat1);
	SamplerState cubemap_sampler = sfg_get_sampler_state(sfg_constant_mat2);
	const float3 direction = normalize(input.direction);
	uint width = 0;
	uint height = 0;
	uint mip_count = 0;
	cubemap.GetDimensions(0, width, height, mip_count);
	const float mip = saturate(material.blur) * float(mip_count - 1);
	float3 color = cubemap.SampleLevel(cubemap_sampler, normalize(input.cubemap_direction), mip).rgb;
	const float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));
	color = max(lerp(luminance.xxx, color, material.saturation), 0.0);
	color *= material.tint.rgb * exp2(material.exposure) * lighting_data.environment_intensity;

	if ((view_data.flags & SFG_RENDER_PASS_VIEW_FLAG_SAMPLE_FOG) != 0)
		color = apply_fog(color, view_data.camera_pos.xyz + direction * view_data.far_plane, view_data.camera_pos.xyz, fog_data);

	return float4(color, 1.0);
}
