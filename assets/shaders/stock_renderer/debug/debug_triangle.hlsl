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
	float3 position : POSITION0;
	float4 color : COLOR0;
	float depth_mode : TEXCOORD0;
};

struct vs_output
{
	float4 pos : SV_POSITION;
	float4 color : COLOR0;
	nointerpolation float depth_mode : TEXCOORD0;
};

vs_output VSMain(vs_input input)
{
	const sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	const sfg_gpu_view view_data = views[SFG_VIEW_INDEX];

	vs_output output;
	output.pos = mul(view_data.view_proj, float4(input.position, 1.0));
	output.color = input.color;
	output.depth_mode = input.depth_mode;
	return output;
}

float4 PSMain(vs_output input) : SV_TARGET
{
	if (input.depth_mode < 0.5)
	{
		const sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
		StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
		const sfg_gpu_view view_data = views[SFG_VIEW_INDEX];
		Texture2D<float> depth_texture = sfg_get_texture<Texture2D<float> >(view_data.depth_texture_index);
		float scene_depth = depth_texture.Load(int3(uint2(input.pos.xy), 0));

		if (scene_depth > 0.000001 && input.pos.z + 0.00005 < scene_depth)
			discard;
	}

	return input.color;
}
