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

bool is_visible_in_frustum(sfg_v2_gpu_cull_object obj, sfg_v2_gpu_scene scene, sfg_v2_gpu_view view_data)
{
	const bool is_world_space = (obj.flags & SFG_V2_CULL_OBJECT_FLAG_WORLD_SPACE_AABB) != 0u;

	float3 world_center = obj.bounds_center;
	float3 half_axis_x = float3(obj.bounds_extents.x, 0.0, 0.0);
	float3 half_axis_y = float3(0.0, obj.bounds_extents.y, 0.0);
	float3 half_axis_z = float3(0.0, 0.0, obj.bounds_extents.z);

	if (!is_world_space)
	{
		StructuredBuffer<sfg_v2_gpu_entity> entities = sfg_get_ssbo<sfg_v2_gpu_entity>(scene.entities_buffer);
		const column_major float3x4 model = entities[obj.entity_index].model;

		world_center = mul(model, float4(obj.bounds_center, 1.0));
		half_axis_x = float3(model[0].x, model[1].x, model[2].x) * obj.bounds_extents.x;
		half_axis_y = float3(model[0].y, model[1].y, model[2].y) * obj.bounds_extents.y;
		half_axis_z = float3(model[0].z, model[1].z, model[2].z) * obj.bounds_extents.z;
	}

	[unroll]
	for (uint i = 0u; i < 6u; ++i)
	{
		const float4 plane = view_data.frustum_planes[i];
		const float radius = abs(dot(plane.xyz, half_axis_x)) + abs(dot(plane.xyz, half_axis_y)) + abs(dot(plane.xyz, half_axis_z));
		const float distance = dot(plane.xyz, world_center) + plane.w;

		if (distance < -radius)
			return false;
	}

	return true;
}

[numthreads(64, 1, 1)]
void CSMain(uint3 dispatch_id : SV_DispatchThreadID)
{
	const uint object_index = dispatch_id.x;
	const sfg_v2_gpu_scene scene = sfg_get_cbv<sfg_v2_gpu_scene>(SFG_V2_SCENE_CBV);

	if (object_index >= scene.cull_object_count)
		return;

	StructuredBuffer<sfg_v2_gpu_cull_object> cull_objects = sfg_get_ssbo<sfg_v2_gpu_cull_object>(scene.cull_objects_buffer);
	const sfg_v2_gpu_cull_object obj = cull_objects[object_index];

	// SFG_V2_PASS2: required pass_mask bits (all must be set)
	if ((obj.pass_mask & SFG_V2_PASS2) != SFG_V2_PASS2)
		return;

	// SFG_V2_PASS3: excluded cull_object flags (none may be set)
	if ((obj.flags & SFG_V2_PASS3) != 0u)
		return;

	if ((obj.flags & SFG_V2_CULL_OBJECT_FLAG_SKIP_CULLING) == 0u)
	{
		StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
		const sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];

		if (!is_visible_in_frustum(obj, scene, view_data))
			return;
	}

	RWStructuredBuffer<sfg_v2_gpu_indirect_draw_indexed> indirect_args = sfg_get_rws_buffer<sfg_v2_gpu_indirect_draw_indexed>(SFG_V2_PASS0);
	RWStructuredBuffer<sfg_v2_gpu_mesh_instance> mesh_instances = sfg_get_rws_buffer<sfg_v2_gpu_mesh_instance>(SFG_V2_PASS1);

	uint local_instance = 0u;
	InterlockedAdd(indirect_args[obj.batch_index].instance_count, 1u, local_instance);

	const uint instance_slot = indirect_args[obj.batch_index].draw_id + local_instance;

	sfg_v2_gpu_mesh_instance inst;
	inst.entity_index = obj.entity_index;
	inst.material_index = obj.material_index;
	inst.vertex_offset = obj.vertex_offset;
	inst.skinning_index = obj.skinning_index;
	mesh_instances[instance_slot] = inst;
}
