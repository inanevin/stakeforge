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

#ifndef SFG_V2_SPRITE_VERTEX_HLSL
#define SFG_V2_SPRITE_VERTEX_HLSL

#include "stock_renderer/sprite/sprite_common.hlsl"

struct sfg_v2_sprite_vs_output
{
	float4 pos : SV_POSITION;
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
	float4 current_clip : TEXCOORD6;
	float4 previous_clip : TEXCOORD7;
#endif
	float2 uv : TEXCOORD0;
	float3 world_pos : TEXCOORD1;
	float3 world_normal : TEXCOORD2;
	nointerpolation uint texture_index : TEXCOORD3;
	nointerpolation uint entity_id : TEXCOORD4;
	nointerpolation uint is_linear_sample : TEXCOORD5;
	nointerpolation uint material_index : TEXCOORD8;
};

sfg_v2_sprite_vs_output VSMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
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

	sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	StructuredBuffer<sfg_v2_gpu_entity> entities = sfg_get_ssbo<sfg_v2_gpu_entity>(scene.entities_buffer);
	StructuredBuffer<sfg_v2_gpu_sprite_instance> instances = sfg_get_ssbo<sfg_v2_gpu_sprite_instance>(scene.sprite_instances_buffer);

	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	sfg_v2_gpu_sprite_instance instance = instances[SFG_V2_DRAW_ID + instance_id];
	sfg_v2_gpu_entity entity = entities[instance.entity_index];

	float2 local_position = positions[vertex_id] * instance.size;
	float3 world_position = mul(entity.model, float4(local_position, 0.0, 1.0));

	sfg_v2_sprite_vs_output OUT;
	OUT.pos = mul(view_data.view_proj, float4(world_position, 1.0));
#if defined(USE_GBUFFER) && defined(SFG_GI_FEEDBACK)
	StructuredBuffer<sfg_v2_gpu_entity_previous> previous_entities = sfg_get_ssbo<sfg_v2_gpu_entity_previous>(scene.previous_entities_buffer);
	float3 previous_world_pos = mul(previous_entities[instance.entity_index].model, float4(local_position, 0.0, 1.0));
	OUT.current_clip = OUT.pos;
	OUT.previous_clip = scene.gi.reset_history != 0 ? OUT.pos : mul(scene.gi.previous_view_proj, float4(previous_world_pos, 1.0));
#endif
	OUT.uv = instance.uv_start + uvs[vertex_id] * instance.uv_size;
	OUT.world_pos = world_position;
	OUT.world_normal = normalize(mul(entity.normal_matrix, float3(0.0, 0.0, 1.0)));
	OUT.texture_index = instance.texture_index;
	OUT.entity_id = instance.entity_id;
	OUT.is_linear_sample = instance.is_linear_sample;
	OUT.material_index = instance.material_index;
	return OUT;
}

sfg_v2_sprite_surface sfg_v2_eval_sprite_pixel(sfg_v2_sprite_vs_output IN, out sfg_v2_gpu_scene scene)
{
	scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);
	StructuredBuffer<sfg_v2_gpu_material> materials = sfg_get_ssbo<sfg_v2_gpu_material>(scene.materials_buffer);
	sfg_v2_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_v2_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_v2_sprite_input sprite_in;
	sprite_in.uv = IN.uv;
	sprite_in.world_pos = IN.world_pos;
	sprite_in.world_normal = IN.world_normal;
	sprite_in.texture_index = IN.texture_index;
	sprite_in.is_linear_sample = IN.is_linear_sample;

	sfg_v2_sprite_surface surface = sfg_eval_sprite(sprite_in, mat, mat_data);
	clip(surface.color.a - 0.001);
	return surface;
}

#endif
