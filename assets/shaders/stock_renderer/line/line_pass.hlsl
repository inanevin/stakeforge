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

#include "stock_renderer/line/line_common.hlsl"
#include "stock_renderer/lighting/fog.hlsl"
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
#include "stock_renderer/motion.hlsl"
#endif

#define SFG_V2_LINE_MITER_LIMIT 2.0

struct sfg_v2_line_vs_output
{
	float4 pos : SV_POSITION;
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
	float4 current_clip : TEXCOORD6;
	float4 previous_clip : TEXCOORD7;
#endif
	float2 uv : TEXCOORD0;
	float3 world_pos : TEXCOORD1;
	float4 color : COLOR0;
	nointerpolation uint entity_id : TEXCOORD2;
	nointerpolation uint material_index : TEXCOORD3;
};

float2 sfg_v2_line_segment_side(float3 from, float3 to, float4x4 view)
{
	float2 direction = mul(view, float4(to - from, 0.0)).xy;
	float length_squared = dot(direction, direction);
	return length_squared > 0.00000001 ? float2(-direction.y, direction.x) * rsqrt(length_squared) : float2(1.0, 0.0);
}

float2 sfg_v2_line_joint_offset(float2 incoming, float2 outgoing, float2 segment, float side, float half_width, bool endpoint)
{
	if (endpoint)
		return segment * side * half_width;

	float2 sum = incoming + outgoing;
	float denominator = dot(sum, outgoing);
	float2 miter = denominator > 0.000001 ? sum / denominator : float2(0.0, 0.0);
	if (denominator > 0.000001 && dot(miter, miter) <= SFG_V2_LINE_MITER_LIMIT * SFG_V2_LINE_MITER_LIMIT)
		return miter * side * half_width;

	float turn = incoming.x * outgoing.y - incoming.y * outgoing.x;
	float outer_side = turn >= 0.0 ? -1.0 : 1.0;
	return side == outer_side ? segment * side * half_width : float2(0.0, 0.0);
}

sfg_v2_line_vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_v2_gpu_line> lines = sfg_get_ssbo<sfg_v2_gpu_line>(scene.line_buffer);
	StructuredBuffer<sfg_v2_gpu_line_instance> instances = sfg_get_ssbo<sfg_v2_gpu_line_instance>(scene.line_instances_buffer);

	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	sfg_v2_gpu_line_instance line_instance = instances[SFG_V2_DRAW_ID + instance_id];
	sfg_v2_gpu_line path = lines[line_instance.line_index];

	uint segment = vertex_id / 12;
	uint corner = vertex_id % 12;
	uint next = (segment + 1) % path.point_count;
	uint previous = segment == 0 ? path.point_count - 1 : segment - 1;
	uint following = (next + 1) % path.point_count;
	bool start_cap = path.closed == 0 && segment == 0;
	bool end_cap = path.closed == 0 && next == path.point_count - 1;

	float2 side = sfg_v2_line_segment_side(path.points[segment].xyz, path.points[next].xyz, view_data.view);
	float2 incoming = start_cap ? side : sfg_v2_line_segment_side(path.points[previous].xyz, path.points[segment].xyz, view_data.view);
	float2 outgoing = end_cap ? side : sfg_v2_line_segment_side(path.points[next].xyz, path.points[following].xyz, view_data.view);

	float end_distance = next == 0 ? path.total_length : path.points[next].w;
	float start_fraction = path.points[segment].w / max(path.total_length, 0.000001);
	float end_fraction = end_distance / max(path.total_length, 0.000001);
	float start_width = lerp(path.start_width, path.end_width, start_fraction) * 0.5;
	float end_width = lerp(path.start_width, path.end_width, end_fraction) * 0.5;

	static const uint ends[6] = { 0, 1, 1, 0, 1, 0 };
	static const float sides[6] = { -1.0, -1.0, 1.0, -1.0, 1.0, 1.0 };
	bool at_end = corner >= 6 || ends[min(corner, 5)] != 0;
	float sign = corner < 6 ? sides[corner] : (corner < 9 ? -1.0 : 1.0);
	float2 offset = float2(0.0, 0.0);

	if (corner < 6)
		offset = at_end ? sfg_v2_line_joint_offset(side, outgoing, side, sign, end_width, end_cap) : sfg_v2_line_joint_offset(incoming, side, side, sign, start_width, start_cap);
	else if (!end_cap)
	{
		float2 a = sfg_v2_line_joint_offset(side, outgoing, side, sign, end_width, false);
		float2 b = sfg_v2_line_joint_offset(side, outgoing, outgoing, sign, end_width, false);
		uint join_corner = (corner - 6) % 3;
		offset = join_corner == 0 ? a : (join_corner == 1 ? b : (a + b) * 0.5);
		if (dot(a - b, a - b) > 0.00000001 && join_corner == 2)
			offset = float2(0.0, 0.0);
	}

	float3 position = at_end ? path.points[next].xyz : path.points[segment].xyz;
	position += mul(view_data.inv_view, float4(offset, 0.0, 0.0)).xyz;

	sfg_v2_line_vs_output OUT;
	OUT.pos = mul(view_data.view_proj, float4(position, 1.0));
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
	OUT.current_clip = OUT.pos;
	OUT.previous_clip = scene.gi.reset_history != 0 ? OUT.pos : mul(scene.gi.previous_view_proj, float4(position, 1.0));
#endif
	OUT.uv = float2((at_end ? end_distance : path.points[segment].w) * path.texture_tiling, sign * 0.5 + 0.5);
	if (corner >= 6 && (corner - 6) % 3 == 2)
		OUT.uv.y = 0.5;
	OUT.world_pos = position;
	OUT.color = lerp(path.start_color, path.end_color, at_end ? end_fraction : start_fraction);
	OUT.entity_id = path.entity_id;
	OUT.material_index = line_instance.material_index;
	return OUT;
}

float4 sfg_v2_eval_line_pixel(sfg_v2_line_vs_output IN, out sfg_v2_gpu_scene scene)
{
	scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);
	sfg_v2_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_v2_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_v2_line_input line_in;
	line_in.uv = IN.uv;
	line_in.world_pos = IN.world_pos;
	line_in.color = IN.color;

	float4 color = sfg_eval_line(line_in, mat, mat_data);
	clip(color.a - 0.001);

#ifdef LINE_PREMULTIPLIED_ALPHA
	color.rgb *= color.a;
#endif

	return color;
}

#ifdef USE_SELECTION

float4 PSMain(sfg_v2_line_vs_output IN) : SV_TARGET
{
	sfg_v2_gpu_scene scene;
	sfg_v2_eval_line_pixel(IN, scene);
	return float4(1.0, 1.0, 1.0, 1.0);
}

#elif defined(WRITE_ID)

uint PSMain(sfg_v2_line_vs_output IN) : SV_TARGET
{
	sfg_v2_gpu_scene scene;
	sfg_v2_eval_line_pixel(IN, scene);
	return IN.entity_id;
}

#elif defined(USE_ZPREPASS)

void PSMain(sfg_v2_line_vs_output IN)
{
	sfg_v2_gpu_scene scene;
	sfg_v2_eval_line_pixel(IN, scene);
}

#elif defined(USE_GBUFFER)

struct ps_output
{
	float4 rt0 : SV_Target0;
	float4 rt1 : SV_Target1;
	float4 rt2 : SV_Target2;
	float4 rt3 : SV_Target3;
#ifdef SFG_GI_FEEDBACK
	float2 motion : SV_Target4;
#endif
};

ps_output PSMain(sfg_v2_line_vs_output IN)
{
	sfg_v2_gpu_scene scene;
	float4 color = sfg_v2_eval_line_pixel(IN, scene);

	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	float3 normal = normalize(mul(view_data.inv_view, float4(0.0, 0.0, 1.0, 0.0)).xyz);

	ps_output OUT;
	OUT.rt0 = float4(color.rgb, 1.0);
	OUT.rt1 = float4(oct_encode(normal), 0.0, 0.0);
	OUT.rt2 = float4(1.0, 1.0, 0.0, 1.0);
	OUT.rt3 = float4(color.rgb, 1.0);
#ifdef SFG_GI_FEEDBACK
	OUT.motion = sfg_v2_get_motion_vector(IN.current_clip, IN.previous_clip);
#endif
	return OUT;
}

#else

float4 PSMain(sfg_v2_line_vs_output IN) : SV_TARGET
{
	sfg_v2_gpu_scene scene;
	float4 color = sfg_v2_eval_line_pixel(IN, scene);

	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];

	if ((view_data.flags & SFG_V2_VIEW_FLAG_SAMPLE_FOG) != 0)
		color.rgb = sfg_v2_apply_fog(color.rgb, IN.world_pos, view_data.camera_pos.xyz, scene.fog);

	return color;
}

#endif
