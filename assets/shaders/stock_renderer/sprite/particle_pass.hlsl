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

#include "stock_renderer/sprite/particle_common.hlsl"
#include "stock_renderer/lighting/fog.hlsl"

#define SFG_PARTICLE_VELOCITY_MIN_LENGTH 0.05

struct sfg_particle_vs_output
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float3 world_pos : TEXCOORD1;
	float4 color : COLOR0;
	nointerpolation uint material_index : TEXCOORD2;
	nointerpolation uint entity_id : TEXCOORD3;
	nointerpolation uint texture_index : TEXCOORD4;
	nointerpolation uint is_linear_sample : TEXCOORD5;
};

float2 sfg_rotate_particle_position(float2 position, float angle)
{
	float sine;
	float cosine;
	sincos(angle, sine, cosine);
	return float2(position.x * cosine - position.y * sine, position.x * sine + position.y * cosine);
}

sfg_particle_vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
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
		float2(0.0, 1.0),
		float2(0.0, 0.0),
		float2(1.0, 0.0),
		float2(0.0, 1.0),
		float2(1.0, 0.0),
		float2(1.0, 1.0)
	};

	sfg_gpu_scene scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_gpu_particle_emitter> emitters = sfg_get_ssbo<sfg_gpu_particle_emitter>(scene.particle_emitters_buffer);
	StructuredBuffer<sfg_gpu_particle_instance> instances = sfg_get_ssbo<sfg_gpu_particle_instance>(scene.particle_instances_buffer);

	sfg_gpu_view view_data = views[SFG_VIEW_INDEX];
	sfg_gpu_particle_emitter emitter = emitters[SFG_DRAW_ID];
	sfg_gpu_particle_instance instance = instances[emitter.particle_offset + instance_id];

	float rotation = radians(instance.rotation);
	float particle_length = instance.size;
	float3 axis_x = normalize(mul(view_data.inv_view, float4(1.0, 0.0, 0.0, 0.0)).xyz);
	float3 axis_y = normalize(mul(view_data.inv_view, float4(0.0, 1.0, 0.0, 0.0)).xyz);

	if (emitter.alignment == 1)
	{
		float3 view_velocity = mul(view_data.view, float4(instance.velocity, 0.0)).xyz;
		float3 view_position = mul(view_data.view, float4(instance.position, 1.0)).xyz;
		float speed_squared = dot(view_velocity, view_velocity);
		float distance_squared = dot(view_position, view_position);

		if (speed_squared > 0.000001 && distance_squared > 0.000001)
		{
			float3 motion_direction = view_velocity * rsqrt(speed_squared);
			float3 view_direction = view_position * rsqrt(distance_squared);
			float2 projected_motion = motion_direction.xy * -view_direction.z + view_direction.xy * motion_direction.z;

			if (dot(projected_motion, projected_motion) > 0.000001)
				rotation -= atan2(projected_motion.x, projected_motion.y);

			float stretched_length = instance.size + sqrt(speed_squared) * emitter.velocity_stretch;
			float foreshortening = saturate(length(cross(motion_direction, view_direction)));
			particle_length = max(instance.size * SFG_PARTICLE_VELOCITY_MIN_LENGTH, stretched_length * foreshortening);
		}
	}
	else if (emitter.alignment == 2)
	{
		axis_y = float3(0.0, 1.0, 0.0);
		float3 to_camera = view_data.camera_pos.xyz - instance.position;
		to_camera.y = 0.0;

		if (dot(to_camera, to_camera) > 0.000001)
			axis_x = normalize(cross(axis_y, normalize(to_camera)));
	}
	else if (emitter.alignment == 3)
	{
		axis_x = float3(1.0, 0.0, 0.0);
		axis_y = float3(0.0, 0.0, -1.0);
	}

	float2 local_position = positions[vertex_id] * float2(instance.size * emitter.aspect, particle_length);
	local_position = sfg_rotate_particle_position(local_position, rotation);
	float3 world_position = instance.position + axis_x * local_position.x + axis_y * local_position.y;

	sfg_particle_vs_output OUT;
	OUT.pos = mul(view_data.view_proj, float4(world_position, 1.0));
	OUT.uv = emitter.uv_start + uvs[vertex_id] * emitter.uv_size;
	OUT.world_pos = world_position;
	OUT.color = instance.color;
	OUT.material_index = emitter.material_index;
	OUT.entity_id = emitter.entity_id;
	OUT.texture_index = emitter.texture_index;
	OUT.is_linear_sample = emitter.is_linear_sample;
	return OUT;
}

float4 sfg_eval_particle_pixel(sfg_particle_vs_output IN, out sfg_gpu_scene scene)
{
	scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_material> materials = sfg_get_ssbo<sfg_gpu_material>(scene.materials_buffer);
	sfg_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_particle_input particle_in;
	particle_in.uv = IN.uv;
	particle_in.world_pos = IN.world_pos;
	particle_in.color = IN.color;
	particle_in.texture_index = IN.texture_index;
	particle_in.is_linear_sample = IN.is_linear_sample;

	float4 color = sfg_eval_particle(particle_in, mat, mat_data);
	clip(color.a - 0.001);

#ifdef PARTICLE_PREMULTIPLIED_ALPHA
	color.rgb *= color.a;
#endif

	return color;
}

#ifdef USE_SELECTION

float4 PSMain(sfg_particle_vs_output IN) : SV_TARGET
{
	sfg_gpu_scene scene;
	sfg_eval_particle_pixel(IN, scene);
	return float4(1.0, 1.0, 1.0, 1.0);
}

#elif defined(WRITE_ID)

uint PSMain(sfg_particle_vs_output IN) : SV_TARGET
{
	sfg_gpu_scene scene;
	sfg_eval_particle_pixel(IN, scene);
	return IN.entity_id;
}

#else

float4 PSMain(sfg_particle_vs_output IN) : SV_TARGET
{
	sfg_gpu_scene scene;
	float4 color = sfg_eval_particle_pixel(IN, scene);

	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	sfg_gpu_view view_data = views[SFG_VIEW_INDEX];

	if ((view_data.flags & SFG_VIEW_FLAG_SAMPLE_FOG) != 0)
		color.rgb = sfg_apply_fog(color.rgb, IN.world_pos, view_data.camera_pos.xyz, scene.fog);

	return color;
}

#endif
