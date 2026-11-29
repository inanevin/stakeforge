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

#include "stock_world_renderer_v2_prepare.hpp"
#include "stock_world_renderer_v2_core_context.hpp"

#include "core/data/bitmask.hpp"
#include "core/data/frame_hash_map.hpp"
#include "core/data/frame_vector.hpp"
#include "core/io/assert.hpp"
#include "core/math/mat3x3.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		struct mesh_batch_key_t
		{
			u32 bucket_index  = 0;
			u32 start_index	  = 0;
			u32 vertex_offset = 0;
			u32 index_count	  = 0;

			inline bool operator==(const mesh_batch_key_t& other) const
			{
				return bucket_index == other.bucket_index && start_index == other.start_index && vertex_offset == other.vertex_offset && index_count == other.index_count;
			}
		};

		struct mesh_batch_key_hash_t
		{
			inline size_t operator()(const mesh_batch_key_t& key) const
			{
				u64 h = static_cast<u64>(key.bucket_index) | (static_cast<u64>(key.start_index) << 32);
				h ^= static_cast<u64>(key.vertex_offset) * 0x9e3779b97f4a7c15ull;
				h ^= static_cast<u64>(key.index_count) * 0xbf58476d1ce4e5b9ull;
				h ^= h >> 30;
				h *= 0xbf58476d1ce4e5b9ull;
				h ^= h >> 27;
				h *= 0x94d049bb133111ebull;
				h ^= h >> 31;
				return static_cast<size_t>(h);
			}
		};

		struct temp_mesh_batch_t
		{
			u32 bucket_index  = 0;
			u32 start_index	  = 0;
			u32 vertex_offset = 0;
			u32 index_count	  = 0;
			u32 max_instances = 0;
		};

		struct resolved_mesh_draw_t
		{
			u32 draw_index		 = 0;
			u32 temp_batch_index = 0;
			u32 vertex_offset	 = 0;
		};
	}

	void stock_world_renderer_v2_prepare_t::init(const world_render_context_config_t& config)
	{
		_entity_history.reserve(config.entity_max);
		_bone_history.reserve(config.bone_max);
		_pso_buckets.reserve(32);
		_previous_view_proj = mat4x4_t::identity;
		_batch_count		= 0;
		_cull_object_count	= 0;
		_frame				= 0;
		_history_valid		= false;
		_motion_off			= true;
	}

	void stock_world_renderer_v2_prepare_t::uninit()
	{
		_entity_history		= {};
		_bone_history		= {};
		_pso_buckets		= {};
		_previous_view_proj = mat4x4_t::identity;
		_batch_count		= 0;
		_cull_object_count	= 0;
		_frame				= 0;
		_history_valid		= false;
		_motion_off			= true;
	}

	void stock_world_renderer_v2_prepare_t::reset_history()
	{
		_entity_history.resize(0);
		_bone_history.resize(0);
		_previous_view_proj = mat4x4_t::identity;
		_history_valid		= false;
	}

	void stock_world_renderer_v2_prepare_t::prepare(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		const bool motion_off = !snapshot.environment.gi.enabled;

		if (motion_off != _motion_off)
		{
			_motion_off = motion_off;
			reset_history();
		}

		if (!_motion_off)
		{
			++_frame;

			if (_frame == UINT32_MAX)
			{
				_frame = 1;
				reset_history();
			}
		}

		prepare_views(core, main_view, frame_index, cmd);
		prepare_entities_and_bones(core, snapshot, interpolation_alpha, frame_index, cmd);
		prepare_materials(core, snapshot, frame_index, cmd);
		prepare_meshes(core, snapshot, frame_index, cmd);
		prepare_scene_cbv(core, snapshot, main_view, frame_index);

		if (!_motion_off)
		{
			_previous_view_proj = main_view.view_proj;
			_history_valid		= true;
		}
	}

	void stock_world_renderer_v2_prepare_t::prepare_views(stock_world_renderer_v2_core_context_t& core, const world_renderer_view_t& main_view, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		const vec2u16_t	 size		   = core.get_size();
		const vec2f_t	 viewport_size = {static_cast<f32>(size.x), static_cast<f32>(size.y)};
		const vec2f_t	 inv_viewport  = {size.x != 0 ? 1.0f / viewport_size.x : 0.0f, size.y != 0 ? 1.0f / viewport_size.y : 0.0f};
		const frustum_t& fr			   = main_view.frustum;

		const stock_world_renderer_v2_gpu_view_t gpu_view = {
			.view_proj	   = main_view.view_proj,
			.view		   = main_view.view,
			.inv_view	   = main_view.inv_view,
			.inv_view_proj = main_view.inv_view_proj,
			.frustum_planes =
				{
					{fr.left.normal.x, fr.left.normal.y, fr.left.normal.z, fr.left.distance},
					{fr.right.normal.x, fr.right.normal.y, fr.right.normal.z, fr.right.distance},
					{fr.bottom.normal.x, fr.bottom.normal.y, fr.bottom.normal.z, fr.bottom.distance},
					{fr.top.normal.x, fr.top.normal.y, fr.top.normal.z, fr.top.distance},
					{fr.near.normal.x, fr.near.normal.y, fr.near.normal.z, fr.near.distance},
					{fr.far.normal.x, fr.far.normal.y, fr.far.normal.z, fr.far.distance},
				},
			.camera_pos			 = {main_view.pos.x, main_view.pos.y, main_view.pos.z, 1.0f},
			.viewport_size		 = viewport_size,
			.inv_viewport_size	 = inv_viewport,
			.near_plane			 = main_view.near_plane,
			.far_plane			 = main_view.far_plane,
			.depth_texture_index = core.get_depth_texture_index(frame_index),
			.flags				 = stock_world_renderer_v2_gpu_view_flag_sample_reflections | stock_world_renderer_v2_gpu_view_flag_sample_fog,
		};

		buffer_t& views_buffer = core.get_views_buffer(frame_index);
		views_buffer.buffer_data(0, &gpu_view, sizeof(gpu_view));
		views_buffer.copy_region(cmd, 0, sizeof(gpu_view));
	}

	void stock_world_renderer_v2_prepare_t::prepare_entities_and_bones(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		SFG_ASSERT(snapshot.entities.size() <= core.get_entity_max());
		SFG_ASSERT(snapshot.bones.size() <= core.get_bone_max());

		buffer_t& entities_buffer = core.get_entities_buffer(frame_index);
		buffer_t& bones_buffer	  = core.get_bones_buffer(frame_index);

		auto* gpu_entities = reinterpret_cast<stock_world_renderer_v2_gpu_entity_t*>(entities_buffer.get_mapped());
		auto* gpu_bones	   = reinterpret_cast<stock_world_renderer_v2_gpu_bone_t*>(bones_buffer.get_mapped());

		if (_motion_off)
		{
			for (u32 i = 0; i < snapshot.entities.size(); ++i)
			{
				const stock_world_renderer_v2_entity_t& entity = snapshot.entities[i];
				const vec3f_t							pos	   = vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
				const quat_t							rot	   = quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
				const vec3f_t							scale  = vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
				const mat4x3_t							model  = mat4x3_t::transform(pos, rot, scale);

				gpu_entities[i] = {
					.model		   = model,
					.normal_matrix = model.to_linear3x3().inversed().transposed(),
					.entity_id	   = entity.entity_id,
					.render_id	   = i,
					.flags		   = 0,
				};
			}

			if (!snapshot.bones.empty())
				SFG_MEMCPY(gpu_bones, snapshot.bones.data(), sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());

			if (!snapshot.entities.empty())
				entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_entity_t) * snapshot.entities.size());

			if (!snapshot.bones.empty())
				bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());

			return;
		}

		buffer_t& previous_entities_buffer = core.get_previous_entities_buffer(frame_index);
		buffer_t& previous_bones_buffer	   = core.get_previous_bones_buffer(frame_index);

		auto* gpu_prev_entities = reinterpret_cast<stock_world_renderer_v2_gpu_entity_previous_t*>(previous_entities_buffer.get_mapped());
		auto* gpu_prev_bones	= reinterpret_cast<stock_world_renderer_v2_gpu_bone_previous_t*>(previous_bones_buffer.get_mapped());

		u32 max_entity_id = 0;

		for (const stock_world_renderer_v2_entity_t& entity : snapshot.entities)
		{
			if (entity.entity_id >= max_entity_id)
				max_entity_id = entity.entity_id + 1;
		}

		if (max_entity_id > _entity_history.size())
			_entity_history.resize(max_entity_id);

		for (u32 i = 0; i < snapshot.entities.size(); ++i)
		{
			const stock_world_renderer_v2_entity_t& entity = snapshot.entities[i];
			const vec3f_t							pos	   = vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
			const quat_t							rot	   = quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
			const vec3f_t							scale  = vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
			const mat4x3_t							model  = mat4x3_t::transform(pos, rot, scale);

			gpu_entities[i] = {
				.model		   = model,
				.normal_matrix = model.to_linear3x3().inversed().transposed(),
				.entity_id	   = entity.entity_id,
				.render_id	   = i,
				.flags		   = 0,
			};

			entity_history_t& previous = _entity_history[entity.entity_id];
			const bool		  valid	   = _history_valid && previous.seen == _frame - 1 && previous.guid == entity.guid;

			gpu_prev_entities[i].model = valid ? previous.gpu.model : model;
			previous.guid			   = entity.guid;
			previous.gpu.model		   = model;
			previous.seen			   = _frame;
		}

		if (!snapshot.bones.empty())
			SFG_MEMCPY(gpu_bones, snapshot.bones.data(), sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());

		for (const stock_world_renderer_v2_skin_t& skin : snapshot.skins)
		{
			const stock_world_renderer_v2_entity_t& entity		  = snapshot.entities[skin.entity_index];
			entity_history_t&						previous	  = _entity_history[entity.entity_id];
			const bool								same_mesh	  = previous.skin.mesh_handle == skin.mesh_handle;
			const bool								same_skeleton = previous.skin.skeleton == skin.skeleton && previous.skin.bone_count == skin.bone_count;
			const bool								valid		  = _history_valid && previous.skin_seen == _frame - 1 && previous.guid == entity.guid && same_mesh && same_skeleton;

			if (valid)
				SFG_MEMCPY(gpu_prev_bones + skin.bone_offset, _bone_history.data() + previous.skin.bone_offset, sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * skin.bone_count);
			else
				SFG_MEMCPY(gpu_prev_bones + skin.bone_offset, snapshot.bones.data() + skin.bone_offset, sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * skin.bone_count);

			previous.skin	   = skin;
			previous.skin_seen = _frame;
		}

		_bone_history.resize(snapshot.bones.size());

		if (!snapshot.bones.empty())
			SFG_MEMCPY(_bone_history.data(), snapshot.bones.data(), sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * snapshot.bones.size());

		if (!snapshot.entities.empty())
		{
			entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_entity_t) * snapshot.entities.size());
			previous_entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_entity_previous_t) * snapshot.entities.size());
		}

		if (!snapshot.bones.empty())
		{
			bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_bone_t) * snapshot.bones.size());
			previous_bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_bone_previous_t) * snapshot.bones.size());
		}
	}

	void stock_world_renderer_v2_prepare_t::prepare_materials(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		SFG_ASSERT(snapshot.materials.size() <= core.get_material_max());

		if (snapshot.materials.empty())
			return;

		const render_resources_t& render_resources = render_resources_t::get();
		buffer_t&				  materials_buffer = core.get_materials_buffer(frame_index);
		auto*					  gpu_materials	   = reinterpret_cast<stock_world_renderer_v2_gpu_material_t*>(materials_buffer.get_mapped());

		for (u32 i = 0; i < snapshot.materials.size(); ++i)
		{
			const stock_world_renderer_v2_material_t& mat	  = snapshot.materials[i];
			stock_world_renderer_v2_gpu_material_t	  gpu_mat = {};

			const render_resource_handle_t param_buf = mat.material_buffers[frame_index];
			gpu_mat.parameter_buffer_index			 = param_buf.is_null() ? NULL_GPU_INDEX : render_resources.get_resource_gpu_index(param_buf);
			gpu_mat.texture_count					 = mat.texture_count;
			gpu_mat.flags							 = stock_world_renderer_v2_gpu_material_flag_none;

			if (mat.double_sided != 0)
				gpu_mat.flags |= stock_world_renderer_v2_gpu_material_flag_double_sided;

			if (mat.use_alpha_cutoff != 0)
				gpu_mat.flags |= stock_world_renderer_v2_gpu_material_flag_alpha_cutoff;

			for (u32 j = 0; j < mat.texture_count; ++j)
			{
				gpu_mat.texture_indices[j] = render_resources.get_texture_gpu_index(mat.material_textures[j], 0);

				const u32 sampler_idx = render_resources.get_sampler_gpu_index(mat.material_samplers[j]);
				SFG_ASSERT(sampler_idx <= UINT16_MAX);

				const u32 shift = (j & 1u) * 16u;
				u32&	  slot	= gpu_mat.packed_sampler_indices[j >> 1];
				slot			= (slot & ~(0xFFFFu << shift)) | ((sampler_idx & 0xFFFFu) << shift);
			}

			gpu_materials[i] = gpu_mat;
		}

		materials_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_material_t) * snapshot.materials.size());
	}

	void stock_world_renderer_v2_prepare_t::prepare_meshes(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_pso_buckets.resize(0);
		_batch_count	   = 0;
		_cull_object_count = 0;

		if (snapshot.mesh_draws.empty())
			return;

		SFG_ASSERT(snapshot.mesh_draws.size() <= core.get_mesh_draw_max());

		const render_resources_t& render_resources = render_resources_t::get();

		frame_hash_map_t<u64, u32>									   bucket_map	  = {};
		frame_hash_map_t<mesh_batch_key_t, u32, mesh_batch_key_hash_t> batch_map	  = {};
		frame_vector_t<temp_mesh_batch_t>							   temp_batches	  = {};
		frame_vector_t<resolved_mesh_draw_t>						   resolved_draws = {};

		temp_batches.reserve(snapshot.mesh_draws.size());
		resolved_draws.reserve(snapshot.mesh_draws.size());

		for (u32 i = 0; i < snapshot.mesh_draws.size(); ++i)
		{
			const stock_world_renderer_v2_mesh_draw_t& draw = snapshot.mesh_draws[i];

			if (draw.index_count == 0 || draw.mesh_handle.is_null())
				continue;

			const render_mesh_allocation_t& alloc = render_resources.get_mesh(draw.mesh_handle);

			if (!alloc.is_valid())
				continue;

			const stock_world_renderer_v2_material_t& mat = snapshot.materials[draw.material_index];

			bitmask_t<u32> base_variant_flags = 0;
			base_variant_flags.set(shader_variant_flags_alpha_cutoff, mat.use_alpha_cutoff != 0);
			base_variant_flags.set(shader_variant_flags_double_sided, mat.double_sided != 0);
			base_variant_flags.set(shader_variant_flags_skinned, draw.skinning_index != UINT32_MAX);

			const bool is_opaque	 = (draw.pass_mask & stock_world_renderer_v2_pass_flag_gbuffer) != 0;
			const bool is_view_model = (draw.flags & stock_world_renderer_v2_renderable_flag_view_model) != 0;

			const u64 bucket_key = (static_cast<u64>(draw.shader_index) << 32) | static_cast<u64>(base_variant_flags.value()) | (is_opaque ? (1ull << 24) : 0ull) | (is_view_model ? (1ull << 25) : 0ull);

			u32	 bucket_index = 0;
			auto bucket_it	  = bucket_map.find(bucket_key);

			if (bucket_it != bucket_map.end())
			{
				bucket_index = bucket_it->second;
			}
			else
			{
				bucket_index		   = static_cast<u32>(_pso_buckets.size());
				bucket_map[bucket_key] = bucket_index;

				_pso_buckets.push_back({
					.shader_index		= draw.shader_index,
					.base_variant_flags = base_variant_flags.value(),
					.batch_offset		= 0,
					.batch_count		= 0,
					.pass_mask			= 0,
					.flags				= is_view_model ? static_cast<u8>(stock_world_renderer_v2_renderable_flag_view_model) : static_cast<u8>(stock_world_renderer_v2_renderable_flag_none),
				});
			}

			_pso_buckets[bucket_index].pass_mask |= draw.pass_mask;

			const u32 resolved_start_index	 = alloc.index_offset + draw.start_index;
			const u32 resolved_vertex_offset = alloc.vertex_offset + draw.start_vertex;

			const mesh_batch_key_t batch_key = {
				.bucket_index  = bucket_index,
				.start_index   = resolved_start_index,
				.vertex_offset = resolved_vertex_offset,
				.index_count   = draw.index_count,
			};

			u32	 temp_batch_index = 0;
			auto batch_it		  = batch_map.find(batch_key);

			if (batch_it != batch_map.end())
			{
				temp_batch_index = batch_it->second;
				temp_batches[temp_batch_index].max_instances++;
			}
			else
			{
				temp_batch_index	 = static_cast<u32>(temp_batches.size());
				batch_map[batch_key] = temp_batch_index;

				temp_batches.push_back({
					.bucket_index  = bucket_index,
					.start_index   = resolved_start_index,
					.vertex_offset = resolved_vertex_offset,
					.index_count   = draw.index_count,
					.max_instances = 1,
				});

				_pso_buckets[bucket_index].batch_count++;
			}

			resolved_draws.push_back({
				.draw_index		  = i,
				.temp_batch_index = temp_batch_index,
				.vertex_offset	  = resolved_vertex_offset,
			});
		}

		if (resolved_draws.empty())
			return;

		u32 running_batch_offset = 0;

		for (stock_world_renderer_v2_pso_bucket_t& bucket : _pso_buckets)
		{
			bucket.batch_offset = running_batch_offset;
			running_batch_offset += bucket.batch_count;
		}

		_batch_count = running_batch_offset;
		SFG_ASSERT(_batch_count <= core.get_mesh_draw_max());

		frame_vector_t<u32> bucket_cursors = {};
		frame_vector_t<u32> temp_to_final  = {};
		bucket_cursors.resize(_pso_buckets.size(), 0);
		temp_to_final.resize(temp_batches.size(), 0);

		buffer_t& indirect_args_buffer = core.get_indirect_args_buffer(frame_index);
		auto*	  seeded_indirect	   = reinterpret_cast<stock_world_renderer_v2_gpu_indirect_draw_indexed_t*>(indirect_args_buffer.get_mapped());

		u32 running_instance_offset = 0;

		for (u32 i = 0; i < temp_batches.size(); ++i)
		{
			const temp_mesh_batch_t& batch			   = temp_batches[i];
			const u32				 final_batch_index = _pso_buckets[batch.bucket_index].batch_offset + bucket_cursors[batch.bucket_index]++;
			temp_to_final[i]						   = final_batch_index;

			seeded_indirect[final_batch_index] = {
				.draw_id				  = running_instance_offset,
				.index_count_per_instance = batch.index_count,
				.instance_count			  = 0,
				.start_index_location	  = batch.start_index,
				.base_vertex_location	  = 0,
				.start_instance_location  = 0,
			};

			running_instance_offset += batch.max_instances;
		}

		SFG_ASSERT(running_instance_offset == resolved_draws.size());

		buffer_t& cull_objects_buffer = core.get_cull_objects_buffer(frame_index);
		auto*	  gpu_cull_objects	  = reinterpret_cast<stock_world_renderer_v2_gpu_cull_object_t*>(cull_objects_buffer.get_mapped());

		for (u32 i = 0; i < resolved_draws.size(); ++i)
		{
			const resolved_mesh_draw_t&				   resolved = resolved_draws[i];
			const stock_world_renderer_v2_mesh_draw_t& draw		= snapshot.mesh_draws[resolved.draw_index];
			const vec3f_t							   center	= (draw.aabb.bounds_min + draw.aabb.bounds_max) * 0.5f;
			const vec3f_t							   extents	= (draw.aabb.bounds_max - draw.aabb.bounds_min) * 0.5f;

			u32 cull_flags = stock_world_renderer_v2_gpu_cull_object_flag_none;

			if ((draw.flags & stock_world_renderer_v2_renderable_flag_world_space_aabb) != 0)
				cull_flags |= stock_world_renderer_v2_gpu_cull_object_flag_world_space_aabb;

			if ((draw.flags & stock_world_renderer_v2_renderable_flag_view_model) != 0)
				cull_flags |= stock_world_renderer_v2_gpu_cull_object_flag_view_model | stock_world_renderer_v2_gpu_cull_object_flag_skip_culling;

			if (draw.skinning_index != UINT32_MAX)
				cull_flags |= stock_world_renderer_v2_gpu_cull_object_flag_skinned;

			gpu_cull_objects[i] = {
				.bounds_center	= center,
				.entity_index	= draw.entity_index,
				.bounds_extents = extents,
				.material_index = draw.material_index,
				.skinning_index = draw.skinning_index,
				.vertex_offset	= resolved.vertex_offset,
				.pass_mask		= draw.pass_mask,
				.flags			= cull_flags,
				.batch_index	= temp_to_final[resolved.temp_batch_index],
			};
		}

		_cull_object_count = static_cast<u32>(resolved_draws.size());

		cull_objects_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_cull_object_t) * _cull_object_count);
		indirect_args_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_v2_gpu_indirect_draw_indexed_t) * _batch_count);
	}

	void stock_world_renderer_v2_prepare_t::prepare_scene_cbv(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index)
	{
		ZoneScoped;

		const render_resources_t&			   render_resources = render_resources_t::get();
		const render_resources_mesh_context_t& mesh_context		= render_resources.get_mesh_context();
		const vec2u16_t						   size				= core.get_size();

		stock_world_renderer_v2_gpu_scene_t scene = {};
		scene.views_buffer						  = core.get_views_buffer(frame_index).get_index();
		scene.entities_buffer					  = core.get_entities_buffer(frame_index).get_index();
		scene.materials_buffer					  = core.get_materials_buffer(frame_index).get_index();
		scene.mesh_instances_buffer				  = core.get_mesh_instances_srv(frame_index);
		scene.static_vertices_buffer			  = mesh_context.get_static_vertices_srv();
		scene.skinned_vertices_buffer			  = mesh_context.get_skinned_vertices_srv();
		scene.bones_buffer						  = core.get_bones_buffer(frame_index).get_index();
		scene.previous_entities_buffer			  = core.get_previous_entities_buffer(frame_index).get_index();
		scene.previous_bones_buffer				  = core.get_previous_bones_buffer(frame_index).get_index();
		scene.cull_objects_buffer				  = core.get_cull_objects_buffer(frame_index).get_index();
		scene.main_view_index					  = 0;
		scene.view_count						  = 1;
		scene.entity_count						  = static_cast<u32>(snapshot.entities.size());
		scene.depth_texture						  = core.get_depth_texture_index(frame_index);
		scene.gbuffer_albedo_texture			  = core.get_gbuffer_albedo_index(frame_index);
		scene.gbuffer_normal_texture			  = core.get_gbuffer_normal_index(frame_index);
		scene.gbuffer_orm_texture				  = core.get_gbuffer_orm_index(frame_index);
		scene.gbuffer_emissive_texture			  = core.get_gbuffer_emissive_index(frame_index);
		scene.brdf_lut_texture					  = render_resources.get_texture_gpu_index(render_resources.get_brdf_lut(), 0);
		scene.cull_object_count					  = _cull_object_count;
		scene.material_count					  = static_cast<u32>(snapshot.materials.size());
		scene.gi.previous_view_proj				  = (!_motion_off && _history_valid) ? _previous_view_proj : main_view.view_proj;
		scene.gi.size[0]						  = size.x;
		scene.gi.size[1]						  = size.y;
		scene.gi.reset_history					  = (!_motion_off && _history_valid) ? 0u : 1u;

		core.get_scene_cbv(frame_index).buffer_data(0, &scene, sizeof(scene));
	}
}
