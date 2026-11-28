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

struct vs_input
{
	float3 anchor : POSITION0;
	float2 offset : POSITION1;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
	float mode : TEXCOORD1;
};

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
	nointerpolation float mode : TEXCOORD1;
	float clip_distance : SV_ClipDistance0;
};

vs_output VSMain(vs_input input)
{
	vs_output output = (vs_output)0;
	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];

	if (input.mode < 0.5)
	{
		float2 pixel_position = input.anchor.xy + input.offset;
		output.pos = float4(pixel_position.x * 2.0 / view_data.viewport_size.x - 1.0, 1.0 - pixel_position.y * 2.0 / view_data.viewport_size.y, 0.0, 1.0);
		output.clip_distance = 1.0;
	}
	else
	{
		float4 clip_position = mul(view_data.view_proj, float4(input.anchor, 1.0));
		clip_position.xy += input.offset * float2(2.0 / view_data.viewport_size.x, -2.0 / view_data.viewport_size.y) * clip_position.w;
		output.pos = clip_position;
		output.clip_distance = clip_position.w > 0.0 ? 1.0 : -1.0;
	}

	output.uv = input.uv;
	output.color = input.color;
	output.mode = input.mode;
	return output;
}

float4 PSMain(vs_output input) : SV_TARGET
{
	Texture2D atlas = sfg_get_texture<Texture2D>(SFG_V2_PASS0);
	float coverage = atlas.SampleLevel(sfg_v2_smp_nearest, input.uv, 0).r;

	clip(coverage - 0.001);

	if (input.mode > 0.5 && input.mode < 1.5)
	{
		const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
		StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
		const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
		Texture2D<float> depth_texture = sfg_get_texture<Texture2D<float> >(view_data.depth_texture_index);
		float scene_depth = depth_texture.Load(int3(uint2(input.pos.xy), 0));

		if (scene_depth > 0.000001 && input.pos.z + scene.debug_draw.params.x < scene_depth)
			discard;
	}

	return float4(input.color.rgb, input.color.a * coverage);
}
