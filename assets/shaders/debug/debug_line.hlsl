#include "layout_defines.hlsl"
#include "render_pass_defines.hlsl"

struct vs_input
{
	float3 position : POSITION0;
	float3 other_position : POSITION1;
	float4 color : COLOR0;
	float corner : TEXCOORD0;
	float signed_thickness_px : TEXCOORD1;
};

struct vs_output
{
	float4 pos : SV_POSITION;
	float4 color : COLOR0;
	noperspective float2 line_coordinate : TEXCOORD0;
	nointerpolation float2 line_params : TEXCOORD1;
	nointerpolation float depth_mode : TEXCOORD2;
	float clip_distance : SV_ClipDistance0;
};

struct render_pass_data_debug_line
{
	float4 params;
};

vs_output VSMain(vs_input input)
{
	vs_output output = (vs_output)0;
	output.pos = float4(0.0, 0.0, 0.0, 1.0);
	output.clip_distance = -1.0;
	render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);

	bool at_end = input.corner >= 2.0;
	float endpoint = at_end ? 1.0 : -1.0;
	float side = fmod(input.corner, 2.0) < 0.5 ? -1.0 : 1.0;
	float2 viewport = view_data.viewport_size.xy;
	float half_width = max(abs(input.signed_thickness_px) * 0.5, 0.5);
	float extent = half_width + 1.0;
	float2 clip_limit = 1.0 + 2.0 * extent / viewport;
	float4 start_clip = mul(view_data.view_proj, float4(at_end ? input.other_position : input.position, 1.0));
	float4 end_clip = mul(view_data.view_proj, float4(at_end ? input.position : input.other_position, 1.0));
	precise float3 line_product = start_clip.wxy * end_clip.ywx;
	precise float3 line_error = mad(-start_clip.wxy, end_clip.ywx, line_product);
	precise float3 line_equation = mad(start_clip.ywx, end_clip.wxy, -line_product) + line_error;
	float4 clip_planes[5] = {
		float4(0.0, 0.0, -1.0, 1.0),
		float4(1.0, 0.0, 0.0, clip_limit.x),
		float4(-1.0, 0.0, 0.0, clip_limit.x),
		float4(0.0, 1.0, 0.0, clip_limit.y),
		float4(0.0, -1.0, 0.0, clip_limit.y)
	};

	[unroll]
	for (uint plane_index = 0; plane_index < 5; ++plane_index)
	{
		float start_distance = dot(clip_planes[plane_index], start_clip);
		float end_distance = dot(clip_planes[plane_index], end_clip);
		bool start_outside = start_distance < 0.0;
		bool end_outside = end_distance < 0.0;
		if (start_outside && end_outside)
			return output;

		if (start_outside != end_outside)
		{
			float amount = start_distance / (start_distance - end_distance);
			float4 clipped = lerp(start_clip, end_clip, amount);
			if (plane_index == 0)
				clipped.z = clipped.w;
			else
			{
				uint axis = (plane_index - 1) / 2;
				float sign = (plane_index & 1) != 0 ? -1.0 : 1.0;
				clipped[axis] = sign * clip_limit[axis] * clipped.w;
				clipped[1 - axis] = -mad(line_equation[axis], clipped[axis], line_equation.z * clipped.w) / line_equation[1 - axis];
			}

			if (start_outside)
				start_clip = clipped;
			else
				end_clip = clipped;
		}
	}

	float2 start_screen = start_clip.xy / start_clip.w * float2(viewport.x, -viewport.y) * 0.5;
	float2 end_screen = end_clip.xy / end_clip.w * float2(viewport.x, -viewport.y) * 0.5;
	float2 screen_delta = end_screen - start_screen;
	float segment_length = length(screen_delta);
	float2 direction = segment_length > 0.001 ? screen_delta / segment_length : float2(1.0, 0.0);
	float2 normal = float2(-direction.y, direction.x);
	float2 offset_pixels = direction * endpoint * extent + normal * side * extent;
	float2 offset_ndc = offset_pixels * float2(2.0 / viewport.x, -2.0 / viewport.y);
	float4 current_clip = at_end ? end_clip : start_clip;

	output.pos = current_clip;
	output.pos.xy += offset_ndc * current_clip.w;
	output.color = input.color;
	output.line_coordinate = float2(endpoint < 0.0 ? -extent : segment_length + extent, side * extent);
	output.line_params = float2(segment_length, half_width);
	output.depth_mode = input.signed_thickness_px < 0.0 ? 1.0 : 0.0;
	output.clip_distance = 1.0;
	return output;
}

float4 PSMain(vs_output input) : SV_TARGET
{
	float closest_x = clamp(input.line_coordinate.x, 0.0, input.line_params.x);
	float distance_to_line = length(input.line_coordinate - float2(closest_x, 0.0));
	float coverage = 1.0 - smoothstep(input.line_params.y - 0.75, input.line_params.y + 0.75, distance_to_line);
	
	clip(coverage - 0.001);
	
	if (input.depth_mode < 0.5)
	{
		render_pass_data_view view_data = sfg_get_cbv<render_pass_data_view>(SFG_RENDER_PASS_VIEW);
		render_pass_data_debug_line data = sfg_get_cbv<render_pass_data_debug_line>(SFG_RENDER_PASS_SPECIFIC);
		Texture2D<float> depth_texture = sfg_get_texture<Texture2D<float> >(view_data.depth_texture_index);
		float scene_depth = depth_texture.Load(int3(uint2(input.pos.xy), 0));
		
		if (scene_depth > 0.000001 && input.pos.z + data.params.x < scene_depth)
			discard;
	}
	return float4(input.color.rgb, input.color.a * coverage);
}
