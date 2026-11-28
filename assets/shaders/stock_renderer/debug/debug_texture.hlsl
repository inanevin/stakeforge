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

static const uint SFG_V2_DEBUG_TEXTURE_FLAG_DEPTH_TESTED  = 1u << 0;
static const uint SFG_V2_DEBUG_TEXTURE_FLAG_LINEAR_SAMPLE = 1u << 1;
static const float SFG_V2_DEBUG_TEXTURE_DEPTH_BIAS        = 0.00005;

struct vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
	nointerpolation uint texture_index : TEXCOORD1;
	nointerpolation uint flags : TEXCOORD2;
	float clip_distance : SV_ClipDistance0;
};

vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
	static const float2 positions[6] = {
		float2(-0.5, -0.5),
		float2(-0.5, 0.5),
		float2(0.5, 0.5),
		float2(-0.5, -0.5),
		float2(0.5, 0.5),
		float2(0.5, -0.5)
	};
	static const float2 uvs[6] = {
		float2(0.0, 0.0),
		float2(0.0, 1.0),
		float2(1.0, 1.0),
		float2(0.0, 0.0),
		float2(1.0, 1.0),
		float2(1.0, 0.0)
	};

	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_v2_gpu_debug_texture> texture_buffer = sfg_get_ssbo<sfg_v2_gpu_debug_texture>(scene.debug_textures_buffer);

	const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	const sfg_v2_gpu_debug_texture instance = texture_buffer[SFG_V2_DRAW_ID + instance_id];
	float4 clip_position = mul(view_data.view_proj, float4(instance.position, 1.0));
	float2 pixel_offset = positions[vertex_id] * instance.size_px + instance.screen_offset;
	clip_position.xy += pixel_offset * float2(2.0 / view_data.viewport_size.x, -2.0 / view_data.viewport_size.y) * clip_position.w;

	vs_output output = (vs_output)0;
	output.pos = clip_position;
	output.uv = uvs[vertex_id];
	output.color = instance.color;
	output.texture_index = instance.texture_index;
	output.flags = instance.flags;
	output.clip_distance = clip_position.w > 0.0 ? 1.0 : -1.0;
	return output;
}

float4 PSMain(vs_output input) : SV_TARGET
{
	Texture2D tex = sfg_get_texture_non_uniform<Texture2D>(input.texture_index);
	float4 color = (input.flags & SFG_V2_DEBUG_TEXTURE_FLAG_LINEAR_SAMPLE) != 0 ? tex.Sample(sfg_v2_smp_linear, input.uv) : tex.Sample(sfg_v2_smp_nearest, input.uv);
	color *= input.color;
	clip(color.a - 0.001);

	if ((input.flags & SFG_V2_DEBUG_TEXTURE_FLAG_DEPTH_TESTED) != 0)
	{
		const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
		StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
		const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
		Texture2D<float> depth_texture = sfg_get_texture<Texture2D<float> >(view_data.depth_texture_index);
		float scene_depth = depth_texture.Load(int3(uint2(input.pos.xy), 0));

		if (scene_depth > 0.000001 && input.pos.z + SFG_V2_DEBUG_TEXTURE_DEPTH_BIAS < scene_depth)
			discard;
	}

	return color;
}
