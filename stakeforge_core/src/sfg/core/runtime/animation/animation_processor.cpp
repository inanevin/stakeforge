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

#include "core/runtime/animation/animation_processor.hpp"
#include "core/math/math.hpp"
#include "core/math/triangulation_2d.hpp"
#include "core/io/assert.hpp"
#include "core/data/frame_vector.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/animation_library.hpp"
#include "core/runtime/resources/skeleton.hpp"
#include "core/runtime/resources/animation.hpp"
#include "core/runtime/animation/animation_sampler.hpp"
#include "core/runtime/world/world.hpp"
#include "core/runtime/physics/physics_world.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/system_components.hpp"
#include <cmath>

namespace sfg
{
	void animation_processor_t::init(world_t& world, size_t animation_processor_page_size)
	{
		_world					  = &world;
		_resource_reload_listener = resource_manager_t::get().add_reload_listener(on_resource_reload, this);

		_aux.init(32 * 1024);

		_bone_aux.init(animation_processor_page_size);
		_decomposition_aux.init(animation_processor_page_size);
		allocate_scratch();

		_states.reserve(512);
		_libraries.reserve(64);

		_frame_counter = 0;
	}

	void animation_processor_t::uninit()
	{
		resource_manager_t::get().remove_reload_listener(_resource_reload_listener);
		_resource_reload_listener = {};

		_states.clear();
		_libraries.clear();
		_decomposition_aux.uninit();
		_pose_blend_scratch = {};
		_layer_scratch		= {};
		_transition_scratch = {};
		_bone_aux.uninit();
		_propagated_model = {};
		_aux.uninit();

		_world = nullptr;
	}

	void animation_processor_t::clear()
	{
		_states.clear();
		_libraries.clear();
		_decomposition_aux.reset();
		_bone_aux.reset();
		allocate_scratch();
		_aux.reset();

		_frame_counter = 0;
	}

	void animation_processor_t::allocate_scratch()
	{
		_pose_blend_scratch = _decomposition_aux.allocate<decomposed_bone_t>(MAX_SKELETON_BONES);
		_layer_scratch		= _decomposition_aux.allocate<decomposed_bone_t>(MAX_SKELETON_BONES);
		_transition_scratch = _decomposition_aux.allocate<decomposed_bone_t>(MAX_SKELETON_BONES);
		_propagated_model	= _bone_aux.allocate<mat4x3_t>(MAX_SKELETON_BONES);
	}

	void animation_processor_t::destroy_entity(entity_id_t id)
	{
		ecs_component_table_t&			slots	 = _world->get_component_table<component_system_animation_slot_t>();
		const ecs_component_table_ref_t refs[]	 = {slots.ref()};
		frame_vector_t<entity_id_t>		detached = {};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			if (row.id == id || row.get<component_system_animation_slot_t>().animated_entity == id)
				detached.push_back(row.id);
		}

		for (entity_id_t entity : detached)
			slots.remove(entity);

		dealloc_entity(id);
	}

	resource_handle_t animation_processor_t::resolve_entity_skeleton(entity_id_t entity) const
	{
		const auto* component = _world->get_component_table<component_skeleton_t>().find_as_const<component_skeleton_t>(entity);
		return component != nullptr ? component->skeleton : NULL_RESOURCE_HANDLE;
	}

	u32 animation_processor_t::find_joint_index(resource_handle_t skeleton_handle, sid_t joint_name_hash) const
	{
		const skeleton_runtime_t* skeleton = resource_manager_t::get().find_runtime<skeleton_runtime_t>(skeleton_handle);

		if (skeleton == nullptr)
			return SKELETON_JOINT_NO_PARENT;

		const skeleton_joint_runtime_t* joints = resource_manager_t::get().get_memory().get<skeleton_joint_runtime_t>(skeleton->joints);

		for (u32 i = 0; i < skeleton->joint_count; ++i)
		{
			if (joints[i].name_hash == joint_name_hash)
				return i;
		}

		return SKELETON_JOINT_NO_PARENT;
	}

	u32 animation_processor_t::find_joint_index(entity_id_t entity, sid_t joint_name_hash) const
	{
		SFG_ASSERT(_world->is_alive(entity));

		const resource_handle_t skeleton_handle = resolve_entity_skeleton(entity);

		if (skeleton_handle == NULL_RESOURCE_HANDLE)
			return SKELETON_JOINT_NO_PARENT;

		return find_joint_index(skeleton_handle, joint_name_hash);
	}

	bool animation_processor_t::get_bone_transform_model(entity_id_t entity, u32 joint_index, mat4x3_t& out_transform, bone_pose_source_e source) const
	{
		SFG_ASSERT(_world->is_alive(entity));

		const auto*				pose	 = _world->get_component_table<component_system_skeleton_t>().find_as_const<component_system_skeleton_t>(entity);
		const resource_handle_t handle	 = pose != nullptr ? pose->skeleton : resolve_entity_skeleton(entity);
		resource_manager_t&		rm		 = resource_manager_t::get();
		const auto*				skeleton = rm.find_runtime<skeleton_runtime_t>(handle);

		if (skeleton == nullptr || joint_index >= skeleton->joint_count)
			return false;

		if (source == bone_pose_source_e::final)
		{
			const auto* ragdoll = _world->get_component_table<component_system_ragdoll_t>().find_as_const<component_system_ragdoll_t>(entity);

			if (ragdoll != nullptr && ragdoll->skeleton == handle)
			{
				out_transform = _world->get_physics().get_ragdoll_joint_globals(entity)[joint_index];
				return true;
			}
		}

		if (pose != nullptr && source == bone_pose_source_e::animated)
		{
			out_transform = _bone_aux.get<mat4x3_t>(pose->model_pose)[joint_index];
			return true;
		}

		const mat4x3_t& bind = rm.get_memory().get<mat4x3_t>(skeleton->bind_global_pose)[joint_index];
		out_transform		 = pose == nullptr ? bind : _bone_aux.get<mat4x3_t>(pose->skinning_matrices)[joint_index] * bind;
		return true;
	}

	bool animation_processor_t::get_bone_transform_abs(entity_id_t entity, u32 joint_index, mat4x3_t& out_transform, bone_pose_source_e source) const
	{
		mat4x3_t model_transform = mat4x3_t::identity;

		if (!get_bone_transform_model(entity, joint_index, model_transform, source))
			return false;

		out_transform = _world->calculate_entity_abs_matrix(entity) * model_transform;
		return true;
	}

	bool animation_processor_t::get_bone_transform_abs(entity_id_t entity, u32 joint_index, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, bone_pose_source_e source) const
	{
		mat4x3_t world_transform = mat4x3_t::identity;

		if (!get_bone_transform_abs(entity, joint_index, world_transform, source))
			return false;

		world_transform.decompose(out_pos, out_rot, out_scale);
		return true;
	}

	void animation_processor_t::evaluate_bone_overrides(entity_id_t entity)
	{
		SFG_ASSERT(_world->is_alive(entity));

		if (_world->get_component_table<component_disabled_t>().has(entity) || _world->get_component_table<component_system_ragdoll_t>().has(entity))
			return;

		const component_bone_overrides_t* comp_overrides = _world->get_component_table<component_bone_overrides_t>().find_as_const<component_bone_overrides_t>(entity);
		auto*							  pose			 = _world->get_component_table<component_system_skeleton_t>().find_as<component_system_skeleton_t>(entity);

		if (comp_overrides == nullptr || pose == nullptr)
			return;

		auto&		cache	 = _world->get_component_table<component_system_bone_overrides_t>().add_or_get_as<component_system_bone_overrides_t>(entity);
		const auto& skeleton = *resource_manager_t::get().find_runtime<skeleton_runtime_t>(pose->skeleton);
		const auto* active	 = _world->get_component_table<component_system_pose_override_t>().find_as_const<component_system_pose_override_t>(entity);

		if (pose->needs_evaluation)
			evaluate_pose(*pose, skeleton, active);

		evaluate_entity_bone_overrides(entity, *comp_overrides, cache, *pose, skeleton, active);
	}

	bool animation_processor_t::attach_entity_to_slot(entity_id_t animated_entity, sid_t slot_name, entity_id_t attached_entity)
	{
		SFG_ASSERT(_world->is_alive(animated_entity));
		SFG_ASSERT(_world->is_alive(attached_entity));
		SFG_ASSERT(animated_entity != attached_entity);

		const resource_handle_t skeleton_handle = resolve_entity_skeleton(animated_entity);

		if (skeleton_handle == NULL_RESOURCE_HANDLE)
		{
			SFG_WARN("entity {0} has no skeleton component", animated_entity);
			return false;
		}

		const skeleton_runtime_t* skeleton = resource_manager_t::get().find_runtime<skeleton_runtime_t>(skeleton_handle);

		if (skeleton == nullptr)
		{
			SFG_WARN("animation entity {0} has no available skeleton", animated_entity);
			return false;
		}

		component_system_animation_slot_t attachment{.slot_name = slot_name, .animated_entity = animated_entity};

		if (!resolve_slot_attachment(attachment, skeleton_handle, *skeleton))
			return false;

		_world->get_component_table<component_system_animation_slot_t>().add_or_get_as<component_system_animation_slot_t>(attached_entity) = attachment;
		return true;
	}

	void animation_processor_t::detach_entity_from_slot(entity_id_t attached_entity)
	{
		SFG_ASSERT(_world->is_alive(attached_entity));

		ecs_component_table_t& slots = _world->get_component_table<component_system_animation_slot_t>();

		if (!slots.has(attached_entity))
		{
			SFG_WARN("entity {0} is not attached to an animation slot", attached_entity);
			return;
		}

		slots.remove(attached_entity);
	}

	bool animation_processor_t::resolve_slot_attachment(component_system_animation_slot_t& attachment, resource_handle_t skeleton_handle, const skeleton_runtime_t& skeleton)
	{
		const chunk_allocator_t&	   memory = resource_manager_t::get().get_memory();
		const skeleton_slot_runtime_t* slots  = skeleton.slot_count == 0 ? nullptr : memory.get<skeleton_slot_runtime_t>(skeleton.slots);

		for (u32 i = 0; i < skeleton.slot_count; ++i)
		{
			const skeleton_slot_runtime_t& slot = slots[i];

			if (slot.slot_name_hash != attachment.slot_name || slot.slot_joint_index == SKELETON_JOINT_NO_PARENT)
				continue;

			const mat4x3_t& bind		= memory.get<mat4x3_t>(skeleton.bind_global_pose)[slot.slot_joint_index];
			attachment.skinning_to_slot = bind * mat4x3_t::transform(slot.local_position, slot.local_rotation, vec3f_t::one);
			attachment.skeleton			= skeleton_handle;
			attachment.joint_index		= slot.slot_joint_index;
			return true;
		}

		SFG_WARN("slot {0} is missing or has no joint on animation entity {1}", attachment.slot_name, attachment.animated_entity);
		return false;
	}

	void animation_processor_t::sync_slot_attachments()
	{
		ecs_component_table_t& slots = _world->get_component_table<component_system_animation_slot_t>();

		if (slots.is_empty())
			return;

		const auto&						skeletons = _world->get_component_table<component_skeleton_t>();
		const auto&						poses	  = _world->get_component_table<component_system_skeleton_t>();
		const ecs_component_table_t&	disabled  = _world->get_component_table<component_disabled_t>();
		const ecs_component_table_ref_t refs[]	  = {slots.ref(), !disabled.ref()};
		frame_vector_t<entity_id_t>		detached  = {};
		bool							changed	  = false;

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			component_system_animation_slot_t& attachment = row.get_mutable<component_system_animation_slot_t>();
			const entity_id_t				   source	  = attachment.animated_entity;

			if (!skeletons.has(source))
			{
				SFG_WARN("detaching entity {0}: animation source {1} was removed", row.id, source);
				detached.push_back(row.id);
				continue;
			}

			if (disabled.has(source))
				continue;

			const auto* pose = poses.find_as_const<component_system_skeleton_t>(source);

			if (pose == nullptr)
				continue;

			const resource_handle_t skeleton_handle = pose->skeleton;

			if (attachment.skeleton != skeleton_handle)
			{
				const skeleton_runtime_t& skeleton = *resource_manager_t::get().find_runtime<skeleton_runtime_t>(skeleton_handle);

				if (!resolve_slot_attachment(attachment, skeleton_handle, skeleton))
				{
					detached.push_back(row.id);
					continue;
				}
			}

			const mat4x3_t slot_transform = _bone_aux.get<mat4x3_t>(pose->skinning_matrices)[attachment.joint_index] * attachment.skinning_to_slot;
			const mat4x3_t slot_world	  = _world->calculate_entity_abs_matrix(source) * slot_transform;
			vec3f_t		   position		  = vec3f_t::zero;
			quat_t		   rotation		  = quat_t::identity;
			vec3f_t		   scale		  = vec3f_t::one;

			slot_world.decompose(position, rotation, scale);

			vec3f_t	 parent_position = vec3f_t::zero;
			quat_t	 parent_rotation = quat_t::identity;
			vec3f_t	 parent_scale	 = vec3f_t::one;
			mat4x3_t parent_matrix	 = mat4x3_t::identity;

			_world->calculate_entity_parent_abs_transform(row.id, parent_position, parent_rotation, parent_scale, parent_matrix);

			const vec3f_t local_position = world_t::abs_pos_to_local(position, parent_matrix);
			const quat_t  local_rotation = world_t::abs_rot_to_local(rotation, parent_rotation);

			if (!_world->get_entity_pos_local(row.id).equals(local_position))
			{
				_world->set_entity_pos_local(row.id, local_position);
				changed = true;
			}

			if (!_world->get_entity_rot_local(row.id).equals(local_rotation))
			{
				_world->set_entity_rot_local(row.id, local_rotation);
				changed = true;
			}
		}

		for (entity_id_t entity : detached)
			slots.remove(entity);

		if (changed)
			_world->update_world_transforms();
	}

	void animation_processor_t::dealloc_entity(entity_id_t id)
	{
		auto& libraries = _world->get_component_table<component_system_animation_library_t>();

		if (libraries.has(id))
			release_library(id);

		_world->get_component_table<component_system_animation_player_t>().remove(id);
		_world->get_component_table<component_system_bone_overrides_t>().remove(id);
		ecs_component_table_t& overrides = _world->get_component_table<component_system_pose_override_t>();

		if (const auto* active = overrides.find_as_const<component_system_pose_override_t>(id))
		{
			_decomposition_aux.free(active->local_pose);
			overrides.remove(id);
		}

		ecs_component_table_t& skeletons = _world->get_component_table<component_system_skeleton_t>();

		if (const auto* pose = skeletons.find_as_const<component_system_skeleton_t>(id))
		{
			_decomposition_aux.free(pose->local_pose);
			_bone_aux.free(pose->model_pose);
			_bone_aux.free(pose->skinning_matrices);
			skeletons.remove(id);
		}
	}

	void animation_processor_t::invalidate_skeleton_bindings(entity_id_t id)
	{
		auto& bindings = _world->get_component_table<component_system_skinned_mesh_renderer_t>();

		if (bindings.is_empty())
			return;

		const auto& hierarchy = _world->get_component_table<component_hierarchy_t>();
		const auto& skeletons = _world->get_component_table<component_skeleton_t>();

		const auto invalidate = [&](const auto& self, entity_id_t entity) -> void {
			bindings.remove(entity);

			for (entity_id_t child = hierarchy.get_as_const<component_hierarchy_t>(entity).first_child; child != NULL_ENTITY_ID; child = hierarchy.get_as_const<component_hierarchy_t>(child).next_sibling)
			{
				if (!skeletons.has(child))
					self(self, child);
			}
		};

		invalidate(invalidate, id);
	}

	void animation_processor_t::sync_skeletons()
	{
		const ecs_component_table_t& skeletons		  = _world->get_component_table<component_skeleton_t>();
		ecs_component_table_t&		 poses			  = _world->get_component_table<component_system_skeleton_t>();
		const ecs_component_table_t& renderers		  = _world->get_component_table<component_skinned_mesh_renderer_t>();
		ecs_component_table_t&		 bindings		  = _world->get_component_table<component_system_skinned_mesh_renderer_t>();
		const ecs_component_table_t& hierarchy		  = _world->get_component_table<component_hierarchy_t>();
		resource_manager_t&			 rm				  = resource_manager_t::get();
		frame_vector_t<entity_id_t>	 entities		  = {};
		const auto&					 libraries		  = _world->get_component_table<component_animation_library_t>();
		const auto&					 players		  = _world->get_component_table<component_animation_player_t>();
		auto&						 active_libraries = _world->get_component_table<component_system_animation_library_t>();
		auto&						 active_players	  = _world->get_component_table<component_system_animation_player_t>();
		const auto&					 disabled		  = _world->get_component_table<component_disabled_t>();

		const auto sync_source = [&](entity_id_t id, component_system_skeleton_t& pose) {
			const auto* library = libraries.find_as_const<component_animation_library_t>(id);
			const auto* active	= active_libraries.find_as_const<component_system_animation_library_t>(id);

			if (active != nullptr && (library == nullptr || active->animation_library != library->animation_library))
			{
				release_library(id);
				reset_local_pose(pose, *rm.find_runtime<skeleton_runtime_t>(pose.skeleton));
				active = nullptr;
			}

			const bool playing = library == nullptr && players.has(id) && !disabled.has(id);

			if (active_players.has(id))
			{
				if (playing)
					return;

				active_players.remove(id);
				reset_local_pose(pose, *rm.find_runtime<skeleton_runtime_t>(pose.skeleton));
			}
			else if (playing)
				active_players.add_or_get_as<component_system_animation_player_t>(id);

			if (library != nullptr && active == nullptr && !disabled.has(id))
				create_library(id);
		};

		const ecs_component_table_ref_t existing[] = {poses.ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = existing, .size = std::size(existing)}))
		{
			const auto* component = skeletons.find_as_const<component_skeleton_t>(row.id);
			auto&		pose	  = row.get_mutable<component_system_skeleton_t>();

			if (component == nullptr || component->skeleton != pose.skeleton)
				entities.push_back(row.id);
			else
				sync_source(row.id, pose);
		}

		for (entity_id_t id : entities)
		{
			dealloc_entity(id);
			invalidate_skeleton_bindings(id);
		}

		entities.resize(0);
		const ecs_component_table_ref_t missing[] = {skeletons.ref(), !poses.ref()};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = missing, .size = std::size(missing)}))
			entities.push_back(row.id);

		for (entity_id_t id : entities)
		{
			invalidate_skeleton_bindings(id);
			const resource_handle_t	  handle   = skeletons.get_as_const<component_skeleton_t>(id).skeleton;
			const skeleton_runtime_t* skeleton = rm.find_runtime<skeleton_runtime_t>(handle);

			if (skeleton == nullptr)
				continue;

			component_system_skeleton_t& pose = poses.add_or_get_as<component_system_skeleton_t>(id);
			pose.skeleton					  = handle;
			pose.joint_count				  = skeleton->joint_count;
			pose.local_pose					  = _decomposition_aux.allocate<decomposed_bone_t>(pose.joint_count);
			pose.model_pose					  = _bone_aux.allocate<mat4x3_t>(pose.joint_count);
			pose.skinning_matrices			  = _bone_aux.allocate<mat4x3_t>(pose.joint_count);
			pose.motion_joint_index			  = skeleton->motion_joint_index == SKELETON_JOINT_NO_PARENT ? skeleton->root_joint_index : skeleton->motion_joint_index;
			pose.motion_reference_position	  = skeleton->motion_reference_position;
			reset_local_pose(pose, *skeleton);
			sync_source(id, pose);
		}

		entities.resize(0);
		const ecs_component_table_ref_t removed[] = {bindings.ref(), !renderers.ref()};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = removed, .size = std::size(removed)}))
			entities.push_back(row.id);

		for (entity_id_t id : entities)
			bindings.remove(id);

		entities.resize(0);
		const ecs_component_table_ref_t unbound[] = {renderers.ref(), !bindings.ref()};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = unbound, .size = std::size(unbound)}))
			entities.push_back(row.id);

		for (entity_id_t id : entities)
		{
			entity_id_t owner = id;

			while (owner != NULL_ENTITY_ID && !skeletons.has(owner))
				owner = hierarchy.get_as_const<component_hierarchy_t>(owner).parent;

			if (owner == NULL_ENTITY_ID || poses.has(owner))
				bindings.add_or_get_as<component_system_skinned_mesh_renderer_t>(id).skeleton_entity = owner;
		}
	}

	void animation_processor_t::tick(f32 dt, const animation_view_t* view)
	{
		sync_skeletons();

		const ecs_component_table_t& table_lib		= _world->get_component_table(type_id_t<component_animation_library_t>::value);
		const ecs_component_table_t& table_sys_lib	= _world->get_component_table(type_id_t<component_system_animation_library_t>::value);
		const ecs_component_table_t& table_disabled = _world->get_component_table(type_id_t<component_disabled_t>::value);
		const auto&					 table_poses	= _world->get_component_table<component_system_skeleton_t>();

		tick_players(dt);

		const auto should_skip_sample = [this, view](entity_id_t entity, const component_animation_library_t& lib) {
			if (!lib.use_throttle && lib.tick_blanks > 1 && _frame_counter % lib.tick_blanks != 0)
				return true;

			if (view == nullptr || (!lib.use_cull && !lib.use_throttle))
				return false;

			const vec3f_t offset = _world->get_entity_pos_last_abs(entity) - view->position;

			if (lib.use_cull && vec3f_t::dot(offset.normalized(), view->forward) < math::cos(lib.cull_angle_limit * DEG_2_RAD))
				return true;

			if (!lib.use_throttle)
				return false;

			const f32 begin	   = math::max(lib.throttle_begin_distance, 0.0f);
			const f32 full	   = math::max(lib.throttle_full_distance, begin);
			const f32 dist_sqr = offset.magnitude_sqr();
			const f32 mapped   = begin == full ? (dist_sqr > begin * begin ? 1.0f : 0.0f) : math::clamp(math::remap(dist_sqr, begin * begin, full * full, 0.0f, 1.0f), 0.0f, 1.0f);
			const u32 blanks   = static_cast<u32>(math::lerp(1.0f, static_cast<f32>(math::max(lib.max_throttle_tick_blanks, 1u)), mapped));
			return _frame_counter % blanks != 0;
		};

		ecs_component_table_ref_t refs[] = {table_lib.ref(), table_sys_lib.ref(), table_poses.ref(), !table_disabled.ref()};

		auto* temp_decomposed  = _decomposition_aux.get<decomposed_bone_t>(_layer_scratch);
		auto* temp2_decomposed = _decomposition_aux.get<decomposed_bone_t>(_transition_scratch);
		auto* clip_decomposed  = _decomposition_aux.get<decomposed_bone_t>(_pose_blend_scratch);

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const component_animation_library_t&  lib		  = row.get<component_animation_library_t>();
			component_system_animation_library_t& sys_lib	  = row.get_mutable<component_system_animation_library_t>();
			auto&								  pose		  = row.get_mutable<component_system_skeleton_t>(2);
			const bool							  skip_sample = should_skip_sample(row.id, lib);
			const u32							  jc		  = pose.joint_count;
			sys_lib.sample_this_frame						  = !skip_sample;
			pose.needs_evaluation |= !skip_sample || pose.in_place != lib.in_place;
			pose.in_place						= lib.in_place;
			animator_library_t&		 anim_lib	= _libraries.get({sys_lib.lib_alloc.index, sys_lib.lib_alloc.generation});
			decomposed_bone_t* const decomposed = _decomposition_aux.get<decomposed_bone_t>(pose.local_pose);

			skeleton_mask_t src_position = {};
			skeleton_mask_t src_rotation = {};
			skeleton_mask_t src_scale	 = {};

			if (!anim_lib.layers[0].active_state.is_null())
			{
				animator_layer_t& layer	 = anim_lib.layers[0];
				animator_state_t& active = _states.get(layer.active_state);

				// no switch, write directly to memory, first layer full weight.
				if (!layer.current_switch.active)
				{
					process_state({
						.state			   = active,
						.decomposed		   = decomposed,
						.scratch		   = clip_decomposed,
						.mask			   = layer.mask,
						.out_position_mask = src_position,
						.out_rotation_mask = src_rotation,
						.out_scale_mask	   = src_scale,
						.joint_count	   = jc,
						.dt				   = dt,
						.entity			   = row.id,
						.sample_animation  = !skip_sample,
					});
				}
				else
				{
					skeleton_mask_t transition_position = {};
					skeleton_mask_t transition_rotation = {};
					skeleton_mask_t transition_scale	= {};

					// if skipping sample & only progressing time, won't be writing to memory just call process
					// we write to memory as we sample, first layer write directly
					process_state({
						.state			   = active,
						.decomposed		   = decomposed,
						.scratch		   = clip_decomposed,
						.mask			   = layer.mask,
						.out_position_mask = src_position,
						.out_rotation_mask = src_rotation,
						.out_scale_mask	   = src_scale,
						.joint_count	   = jc,
						.dt				   = dt,
						.entity			   = row.id,
						.sample_animation  = !skip_sample,
					});

					if (!skip_sample)
						SFG_MEMCPY(temp_decomposed, decomposed, sizeof(decomposed_bone_t) * jc);

					// write the transition to temp memory
					process_state({
						.state			   = _states.get(layer.current_switch.target_state),
						.decomposed		   = temp_decomposed,
						.scratch		   = clip_decomposed,
						.mask			   = layer.mask,
						.out_position_mask = transition_position,
						.out_rotation_mask = transition_rotation,
						.out_scale_mask	   = transition_scale,
						.joint_count	   = jc,
						.dt				   = dt,
						.entity			   = row.id,
						.sample_animation  = !skip_sample,
					});

					if (!skip_sample)
					{
						// blend
						blend_decomposed({
							.store					= decomposed,
							.target					= temp_decomposed,
							.target_position_writes = transition_position,
							.target_rotation_writes = transition_rotation,
							.target_scale_writes	= transition_scale,
							.joint_count			= jc,
							.blend					= math::min(layer.current_switch.current_time / layer.current_switch.duration, 1.0f),
						});
					}

					layer.current_switch.current_time += dt;
				}
			}

			for (u32 i = 1; i < anim_lib.layer_count; i++)
			{
				animator_layer_t& layer = anim_lib.layers[i];

				if (layer.active_state.is_null())
					continue;

				animator_state_t& active = _states.get(layer.active_state);
				const bool		  sample = !skip_sample && !math::almost_equal(layer.weight, 0.0f);

				if (sample)
					SFG_MEMCPY(temp_decomposed, decomposed, sizeof(decomposed_bone_t) * jc);

				skeleton_mask_t out_position = {};
				skeleton_mask_t out_rotation = {};
				skeleton_mask_t out_scale	 = {};

				// no active switch, write to demp decomposed if sampling & blend to original source.
				// sample into temporaries.
				process_state({
					.state			   = active,
					.decomposed		   = temp_decomposed,
					.scratch		   = clip_decomposed,
					.mask			   = layer.mask,
					.out_position_mask = out_position,
					.out_rotation_mask = out_rotation,
					.out_scale_mask	   = out_scale,
					.joint_count	   = jc,
					.dt				   = dt,
					.entity			   = row.id,
					.sample_animation  = sample,
				});

				if (layer.current_switch.active)
				{
					skeleton_mask_t transition_position = {};
					skeleton_mask_t transition_rotation = {};
					skeleton_mask_t transition_scale	= {};

					if (sample)
						SFG_MEMCPY(temp2_decomposed, temp_decomposed, sizeof(decomposed_bone_t) * jc);

					process_state({
						.state			   = _states.get(layer.current_switch.target_state),
						.decomposed		   = temp2_decomposed,
						.scratch		   = clip_decomposed,
						.mask			   = layer.mask,
						.out_position_mask = transition_position,
						.out_rotation_mask = transition_rotation,
						.out_scale_mask	   = transition_scale,
						.joint_count	   = jc,
						.dt				   = dt,
						.entity			   = row.id,
						.sample_animation  = sample,
					});

					const f32 transition_blend = math::min(layer.current_switch.current_time / layer.current_switch.duration, 1.0f);

					if (sample && transition_blend > 0.0f)
					{
						// blend temporaries
						blend_decomposed({
							.store					= temp_decomposed,
							.target					= temp2_decomposed,
							.target_position_writes = transition_position,
							.target_rotation_writes = transition_rotation,
							.target_scale_writes	= transition_scale,
							.joint_count			= jc,
							.blend					= transition_blend,
						});

						out_position |= transition_position;
						out_rotation |= transition_rotation;
						out_scale |= transition_scale;
					}

					layer.current_switch.current_time += dt;
				}

				if (sample)
				{
					// blend to source
					blend_decomposed({
						.store					= decomposed,
						.target					= temp_decomposed,
						.target_position_writes = out_position,
						.target_rotation_writes = out_rotation,
						.target_scale_writes	= out_scale,
						.joint_count			= jc,
						.blend					= layer.weight,
					});
				}
			}

			for (u32 i = 0; i < anim_lib.layer_count; i++)
			{
				animator_layer_t& layer = anim_lib.layers[i];

				if (layer.current_switch.active && layer.current_switch.current_time >= layer.current_switch.duration)
				{
					reset_state(_states.get(layer.active_state));
					layer.active_state	 = layer.current_switch.target_state;
					layer.current_switch = {};
				}
			}
		}

		_frame_counter++;
	}

	bool animation_processor_t::set_pose_override(entity_id_t entity, entity_id_t owner, const animation_clip_input_t* clips, u32 clip_count, f32 total_weight)
	{
		if (clips == nullptr || clip_count == 0 || total_weight <= MATH_EPS || !_world->is_alive(entity))
			return false;

		if (_world->get_component_table<component_system_ragdoll_t>().has(entity))
			return false;

		component_system_skeleton_t* pose = _world->get_component_table<component_system_skeleton_t>().find_as<component_system_skeleton_t>(entity);

		if (pose == nullptr)
			return false;

		resource_manager_t&		  rm	   = resource_manager_t::get();
		const skeleton_runtime_t* skeleton = rm.find_runtime<skeleton_runtime_t>(pose->skeleton);

		if (skeleton == nullptr || skeleton->joint_count == 0)
			return false;

		const u32 joint_cnt = skeleton->joint_count;
		SFG_ASSERT(joint_cnt <= MAX_SKELETON_BONES);
		const auto*						  bind_bones	= rm.get_memory().get<decomposed_bone_t>(skeleton->bind_local_pose);
		component_system_pose_override_t* active		= nullptr;
		decomposed_bone_t*				  blended_bones = nullptr;

		const skeleton_mask_t empty_mask = {};
		f32					  accum_w	 = 0.0f;
		bool				  any_valid	 = false;
		bool				  in_place	 = false;

		for (u32 c = 0; c < clip_count; ++c)
		{
			const animation_clip_input_t& clip = clips[c];

			if (clip.animation == NULL_RESOURCE_HANDLE || clip.weight <= MATH_EPS)
				continue;

			const animation_runtime_t* anim = rm.find_runtime<animation_runtime_t>(clip.animation);

			if (anim == nullptr || anim->required_joint_count > joint_cnt)
				continue;

			if (!any_valid)
			{
				active = &_world->get_component_table<component_system_pose_override_t>().add_or_get_as<component_system_pose_override_t>(entity);

				if (!active->local_pose)
					active->local_pose = _decomposition_aux.allocate<decomposed_bone_t>(joint_cnt);

				blended_bones = _decomposition_aux.get<decomposed_bone_t>(active->local_pose);
			}

			decomposed_bone_t* const sample_bones = any_valid ? _decomposition_aux.get<decomposed_bone_t>(_pose_blend_scratch) : blended_bones;
			SFG_MEMCPY(sample_bones, bind_bones, sizeof(decomposed_bone_t) * joint_cnt);

			skeleton_mask_t pos_writes = {};
			skeleton_mask_t rot_writes = {};
			skeleton_mask_t scl_writes = {};

			animation_sampler_t::sample_animation({
				.animation		   = anim,
				.bones			   = sample_bones,
				.mask			   = empty_mask,
				.out_position_mask = pos_writes,
				.out_rotation_mask = rot_writes,
				.out_scale_mask	   = scl_writes,
				.sample_time	   = math::clamp(clip.sample_time, 0.0f, math::max(anim->duration, 0.0f)),
			});

			if (!any_valid)
			{
				accum_w	  = clip.weight;
				in_place  = clip.in_place;
				any_valid = true;
			}
			else
			{
				const f32 blend_t = clip.weight / (accum_w + clip.weight);

				for (u32 i = 0; i < joint_cnt; ++i)
				{
					blended_bones[i].position = vec3f_t::lerp(blended_bones[i].position, sample_bones[i].position, blend_t);
					blended_bones[i].rotation = quat_t::slerp(blended_bones[i].rotation, sample_bones[i].rotation, blend_t);
					blended_bones[i].scale	  = vec3f_t::lerp(blended_bones[i].scale, sample_bones[i].scale, blend_t);
				}

				accum_w += clip.weight;
				in_place = in_place || clip.in_place;
			}
		}

		if (!any_valid)
			return false;

		const f32 clamped_w = math::clamp(total_weight, 0.0f, 1.0f);

		if (clamped_w < 1.0f - MATH_EPS)
		{
			// Blend against the sampled base pose, including library layers.
			const auto* base_pose = _decomposition_aux.get<decomposed_bone_t>(pose->local_pose);

			for (u32 i = 0; i < joint_cnt; ++i)
			{
				blended_bones[i].position = vec3f_t::lerp(base_pose[i].position, blended_bones[i].position, clamped_w);
				blended_bones[i].rotation = quat_t::slerp(base_pose[i].rotation, blended_bones[i].rotation, clamped_w);
				blended_bones[i].scale	  = vec3f_t::lerp(base_pose[i].scale, blended_bones[i].scale, clamped_w);
			}
		}

		active->owner		   = owner;
		active->in_place	   = in_place;
		pose->needs_evaluation = true;
		return true;
	}

	void animation_processor_t::clear_pose_override(entity_id_t entity, entity_id_t owner)
	{
		ecs_component_table_t& overrides = _world->get_component_table<component_system_pose_override_t>();
		const auto*			   active	 = overrides.find_as_const<component_system_pose_override_t>(entity);

		if (active == nullptr || active->owner != owner)
			return;

		_decomposition_aux.free(active->local_pose);
		overrides.remove(entity);
		auto& pose			  = _world->get_component_table<component_system_skeleton_t>().get_as<component_system_skeleton_t>(entity);
		pose.needs_evaluation = true;
	}

	void animation_processor_t::reset_local_pose(component_system_skeleton_t& pose, const skeleton_runtime_t& skeleton)
	{
		const auto* bind = resource_manager_t::get().get_memory().get<decomposed_bone_t>(skeleton.bind_local_pose);
		SFG_MEMCPY(_decomposition_aux.get<decomposed_bone_t>(pose.local_pose), bind, sizeof(decomposed_bone_t) * pose.joint_count);
		pose.in_place		  = false;
		pose.needs_evaluation = true;
	}

	void animation_processor_t::evaluate_pose(component_system_skeleton_t& pose, const skeleton_runtime_t& skeleton, const component_system_pose_override_t* override_pose)
	{
		const chunk_allocator_t& memory	 = resource_manager_t::get().get_memory();
		const u32*				 parents = memory.get<u32>(skeleton.parent_indices);
		const u32*				 order	 = memory.get<u32>(skeleton.evaluation_order);
		const decomposed_bone_t* local	 = _decomposition_aux.get<decomposed_bone_t>(override_pose != nullptr ? override_pose->local_pose : pose.local_pose);
		mat4x3_t*				 model	 = _bone_aux.get<mat4x3_t>(pose.model_pose);

		for (u32 i = 0; i < pose.joint_count; ++i)
		{
			const u32				 joint	= order[i];
			const u32				 parent = parents[joint];
			const decomposed_bone_t& bone	= local[joint];
			const mat4x3_t&			 base	= parent == SKELETON_JOINT_NO_PARENT ? skeleton.skinning_transform : model[parent];
			model[joint]					= base * mat4x3_t::transform(bone.position, bone.rotation, bone.scale);
		}

		const bool in_place = override_pose != nullptr ? override_pose->in_place : pose.in_place;

		if (in_place)
		{
			const vec3f_t position = model[pose.motion_joint_index].get_translation();
			const f32	  dx	   = pose.motion_reference_position.x - position.x;
			const f32	  dz	   = pose.motion_reference_position.y - position.z;

			for (u32 i = 0; i < pose.joint_count; ++i)
			{
				model[i][9] += dx;
				model[i][11] += dz;
			}
		}

		pose.needs_evaluation = false;
		pose.needs_skinning	  = true;
	}

	void animation_processor_t::evaluate_poses()
	{
		const auto&						poses	  = _world->get_component_table<component_system_skeleton_t>();
		const auto&						overrides = _world->get_component_table<component_system_pose_override_t>();
		const auto&						disabled  = _world->get_component_table<component_disabled_t>();
		const auto&						ragdolls  = _world->get_component_table<component_system_ragdoll_t>();
		const ecs_component_table_ref_t refs[]	  = {poses.ref(), !disabled.ref(), !ragdolls.ref()};
		resource_manager_t&				rm		  = resource_manager_t::get();

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			auto& pose = row.get_mutable<component_system_skeleton_t>(0);

			if (!pose.needs_evaluation && !pose.ragdoll_active)
				continue;

			pose.ragdoll_active	 = false;
			const auto& skeleton = *rm.find_runtime<skeleton_runtime_t>(pose.skeleton);
			evaluate_pose(pose, skeleton, overrides.find_as_const<component_system_pose_override_t>(row.id));
		}
	}

	void animation_processor_t::write_palette(const component_system_skeleton_t& pose, const skeleton_runtime_t& skeleton, const mat4x3_t* model)
	{
		const mat4x3_t* inverse_bind = resource_manager_t::get().get_memory().get<mat4x3_t>(skeleton.inverse_bind_matrices);
		mat4x3_t*		palette		 = _bone_aux.get<mat4x3_t>(pose.skinning_matrices);

		for (u32 i = 0; i < pose.joint_count; ++i)
			palette[i] = model[i] * inverse_bind[i];
	}

	void animation_processor_t::finalize_poses()
	{
		const auto&						poses	  = _world->get_component_table<component_system_skeleton_t>();
		const auto&						overrides = _world->get_component_table<component_system_pose_override_t>();
		const auto&						modified  = _world->get_component_table<component_bone_overrides_t>();
		auto&							caches	  = _world->get_component_table<component_system_bone_overrides_t>();
		const auto&						disabled  = _world->get_component_table<component_disabled_t>();
		const auto&						ragdolls  = _world->get_component_table<component_system_ragdoll_t>();
		const ecs_component_table_ref_t refs[]	  = {poses.ref(), !disabled.ref()};
		resource_manager_t&				rm		  = resource_manager_t::get();

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			auto&		pose	= row.get_mutable<component_system_skeleton_t>(0);
			const auto* ragdoll = ragdolls.find_as_const<component_system_ragdoll_t>(row.id);
			const auto* edits	= modified.find_as_const<component_bone_overrides_t>(row.id);

			if (edits == nullptr && caches.has(row.id))
			{
				caches.remove(row.id);
				pose.needs_skinning = true;
			}

			if (!pose.needs_skinning && edits == nullptr && ragdoll == nullptr)
				continue;

			const auto& skeleton = *rm.find_runtime<skeleton_runtime_t>(pose.skeleton);

			if (ragdoll != nullptr && ragdoll->skeleton == pose.skeleton)
			{
				pose.ragdoll_active = true;
				write_palette(pose, skeleton, _world->get_physics().get_ragdoll_joint_globals(row.id).data);
			}
			else if (edits != nullptr)
			{
				auto& cache = caches.add_or_get_as<component_system_bone_overrides_t>(row.id);
				evaluate_entity_bone_overrides(row.id, *edits, cache, pose, skeleton, overrides.find_as_const<component_system_pose_override_t>(row.id));
			}
			else
				write_palette(pose, skeleton, _bone_aux.get<mat4x3_t>(pose.model_pose));

			pose.needs_skinning = false;
		}

		sync_slot_attachments();
	}

	void animation_processor_t::evaluate_entity_bone_overrides(
		entity_id_t entity, const component_bone_overrides_t& comp_overrides, component_system_bone_overrides_t& sys_overrides, component_system_skeleton_t& pose, const skeleton_runtime_t& skeleton, const component_system_pose_override_t* override_pose)
	{
		const u32		jc			= pose.joint_count;
		const mat4x3_t* model		= _bone_aux.get<mat4x3_t>(pose.model_pose);
		const u16		entry_count = static_cast<u16>(comp_overrides.overrides.size());

		// update cached joint index lookup whenever skeleton or bone hashes change
		if (sys_overrides.skeleton != pose.skeleton)
		{
			sys_overrides.skeleton		 = pose.skeleton;
			sys_overrides.resolved_count = 0;
		}

		for (u16 i = 0; i < entry_count; ++i)
		{
			const sid_t bone = comp_overrides.overrides[i].bone;

			if (i >= sys_overrides.resolved_count || sys_overrides.resolved_bones[i] != bone)
			{
				sys_overrides.resolved_bones[i] = bone;
				sys_overrides.joint_indices[i]	= bone == NULL_SID ? SKELETON_JOINT_NO_PARENT : find_joint_index(pose.skeleton, bone);
			}
		}

		sys_overrides.resolved_count = entry_count;

		u8 override_for_joint[MAX_SKELETON_BONES] = {};
		SFG_MEMSET(override_for_joint, UINT8_MAX, sizeof(u8) * jc);

		bool has_active_override = false;
		bool has_world_override	 = false;

		for (u16 i = 0; i < entry_count; ++i)
		{
			const u32 joint_index = sys_overrides.joint_indices[i];

			if (joint_index >= jc)
				continue;

			const bone_override_entry_t& entry		= comp_overrides.overrides[i];
			const bool					 any_active = entry.override_position || entry.override_rotation || entry.override_scale;
			const bool					 valid_w	= std::isfinite(entry.weight) && entry.weight > 0.0f;

			if (!any_active || !valid_w)
				continue;

			override_for_joint[joint_index] = static_cast<u8>(i);
			has_active_override				= true;
			has_world_override |= entry.space == bone_override_space_e::world;
		}

		if (!has_active_override)
		{
			write_palette(pose, skeleton, model);
			return;
		}

		const chunk_allocator_t& memory							= resource_manager_t::get().get_memory();
		const u32*				 eval_order						= memory.get<u32>(skeleton.evaluation_order);
		const u32*				 parents						= memory.get<u32>(skeleton.parent_indices);
		const auto*				 decomposed						= _decomposition_aux.get<decomposed_bone_t>(override_pose != nullptr ? override_pose->local_pose : pose.local_pose);
		mat4x3_t*				 propagated_model				= _bone_aux.get<mat4x3_t>(_propagated_model);
		const mat4x3_t*			 inverse_bind					= memory.get<mat4x3_t>(skeleton.inverse_bind_matrices);
		mat4x3_t*				 palette						= _bone_aux.get<mat4x3_t>(pose.skinning_matrices);
		bool					 propagated[MAX_SKELETON_BONES] = {};
		mat4x3_t				 entity_world					= mat4x3_t::identity;
		mat4x3_t				 entity_world_inv				= mat4x3_t::identity;

		if (has_world_override)
		{
			entity_world	 = _world->calculate_entity_abs_matrix(entity);
			entity_world_inv = entity_world.inverse();
		}

		// evaluate model-space pose in topological order, applying overrides and propagating to children
		for (u32 i = 0; i < jc; ++i)
		{
			const u32  joint_index	= eval_order[i];
			const u32  parent_index = parents[joint_index];
			const bool inherited	= parent_index != SKELETON_JOINT_NO_PARENT && propagated[parent_index];
			mat4x3_t   base			= model[joint_index];

			if (inherited)
			{
				const auto& local = decomposed[joint_index];
				base			  = propagated_model[parent_index] * mat4x3_t::transform(local.position, local.rotation, local.scale);
			}

			propagated[joint_index] = inherited;
			const u8 ov_idx			= override_for_joint[joint_index];

			if (ov_idx == UINT8_MAX)
			{
				if (inherited)
					propagated_model[joint_index] = base;

				palette[joint_index] = base * inverse_bind[joint_index];
				continue;
			}

			const bone_override_entry_t& entry		  = comp_overrides.overrides[ov_idx];
			const f32					 weight		  = math::clamp(entry.weight, 0.0f, 1.0f);
			const bool					 all_trs	  = entry.override_position && entry.override_rotation && entry.override_scale;
			const bool					 full_replace = all_trs && weight == 1.0f;
			const bool					 is_world	  = entry.space == bone_override_space_e::world;
			mat4x3_t					 overridden	  = base;

			if (full_replace)
			{
				const mat4x3_t target_mat = mat4x3_t::transform(entry.position, entry.rotation, entry.scale);
				overridden				  = is_world ? (entity_world_inv * target_mat) : target_mat;
			}
			else
			{
				const mat4x3_t space_base = is_world ? (entity_world * base) : base;
				vec3f_t		   base_pos	  = vec3f_t::zero;
				quat_t		   base_rot	  = quat_t::identity;
				vec3f_t		   base_scale = vec3f_t::one;

				space_base.decompose(base_pos, base_rot, base_scale);

				const vec3f_t  target_pos	= entry.override_position ? entry.position : base_pos;
				const quat_t   target_rot	= entry.override_rotation ? entry.rotation : base_rot;
				const vec3f_t  target_scale = entry.override_scale ? entry.scale : base_scale;
				const bool	   full_weight	= weight == 1.0f;
				const vec3f_t  out_pos		= full_weight ? target_pos : vec3f_t::lerp(base_pos, target_pos, weight);
				const quat_t   out_rot		= full_weight ? target_rot : quat_t::slerp(base_rot, target_rot, weight);
				const vec3f_t  out_scale	= full_weight ? target_scale : vec3f_t::lerp(base_scale, target_scale, weight);
				const mat4x3_t blended		= mat4x3_t::transform(out_pos, out_rot, out_scale);

				overridden = is_world ? (entity_world_inv * blended) : blended;
			}

			palette[joint_index]		  = overridden * inverse_bind[joint_index];
			propagated_model[joint_index] = entry.propagate_children ? overridden : base;
			propagated[joint_index] |= entry.propagate_children;
		}
	}

	bool animation_processor_t::set_layer_weight(animator_library_handle_t library, u32 layer_index, f32 weight)
	{
		if (!_libraries.is_valid(library))
		{
			SFG_ERR("library handle is not valid!");
			return false;
		}

		animator_library_t& lib = _libraries.get(library);
		if (layer_index == 0 || layer_index >= lib.layer_count)
		{
			SFG_ERR("layer index {0} is not a non-base layer in library with {1} layers", layer_index, lib.layer_count);
			return false;
		}

		if (!std::isfinite(weight) || weight < 0.0f || weight > 1.0f)
		{
			SFG_ERR("layer weight must be a finite value between 0 and 1");
			return false;
		}

		lib.layers[layer_index].weight = weight;
		return true;
	}

	void animation_processor_t::switch_layer_state(animator_library_handle_t library, u32 layer_index, animator_state_handle_t state, f32 transition_duration)
	{
		if (!_libraries.is_valid(library))
		{
			SFG_ERR("library handle is not valid!");
			return;
		}

		if (!_states.is_valid(state))
		{
			SFG_ERR("state handle is not valid!");
			return;
		}

		animator_library_t& lib = _libraries.get(library);

		if (lib.layer_count <= layer_index)
		{
			SFG_ERR("layer_index index is too big! index: {0}, library layer_index count: {1}", layer_index, lib.layer_count);
			return;
		}

		animator_layer_t& layer = lib.layers[layer_index];

		if (layer.current_switch.active)
		{
			reset_state(_states.get(layer.current_switch.target_state));
		}

		if (math::almost_equal(transition_duration, 0.0f))
		{
			reset_state(_states.get(layer.active_state));

			layer.active_state			= state;
			layer.current_switch.active = false;
			return;
		}

		layer.current_switch.active		  = true;
		layer.current_switch.duration	  = transition_duration;
		layer.current_switch.current_time = 0.0f;
		layer.current_switch.target_state = state;
	}

	animator_state_handle_t animation_processor_t::find_state_handle(animator_library_handle_t library, sid_t name_hash, u32 layer_index)
	{
		if (!_libraries.is_valid(library))
		{
			SFG_ERR("library handle is not valid!");
			return {};
		}

		animator_library_t& lib = _libraries.get(library);

		if (layer_index != UINT32_MAX)
		{
			if (lib.layer_count <= layer_index)
			{
				SFG_ERR("layer_index index is too big! index: {0}, library layer_index count: {1}", layer_index, lib.layer_count);
				return {};
			}

			animator_layer_t& layer = lib.layers[layer_index];

			const animator_state_handle_t* states = layer.state_count == 0 ? nullptr : _aux.get<animator_state_handle_t>(layer.state_handles);

			for (u32 j = 0; j < layer.state_count; j++)
			{
				const animator_state_t& state = _states.get(states[j]);

				if (state.name_hash == name_hash)
					return states[j];
			}

			return {};
		}

		for (u32 i = 0; i < lib.layer_count; i++)
		{
			animator_layer_t& layer = lib.layers[i];

			const animator_state_handle_t* states = layer.state_count == 0 ? nullptr : _aux.get<animator_state_handle_t>(layer.state_handles);

			for (u32 j = 0; j < lib.layers[i].state_count; j++)
			{
				const animator_state_t& state = _states.get(states[j]);

				if (state.name_hash == name_hash)
					return states[j];
			}
		}

		SFG_WARN("failed finding state handle!");
		return {};
	}

	void animation_processor_t::on_resource_reload(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data)
	{
		if (resource_type != resource_type_e::animation_library && resource_type != resource_type_e::animation && resource_type != resource_type_e::skeleton)
			return;

		animation_processor_t&		 processor = *static_cast<animation_processor_t*>(user_data);
		frame_vector_t<entity_id_t>	 entities  = {};
		const ecs_component_table_t& libraries = processor._world->get_component_table<component_system_animation_library_t>();
		const ecs_component_table_t& players   = processor._world->get_component_table<component_system_animation_player_t>();
		auto&						 poses	   = processor._world->get_component_table<component_system_skeleton_t>();

		if (resource_type == resource_type_e::skeleton)
		{
			ecs_component_table_ref_t refs[] = {poses.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				if (row.get<component_system_skeleton_t>().skeleton == resource_id)
					entities.push_back(row.id);
			}

			for (entity_id_t id : entities)
				processor.dealloc_entity(id);

			ecs_component_table_t&			slots		= processor._world->get_component_table<component_system_animation_slot_t>();
			const ecs_component_table_ref_t slot_refs[] = {slots.ref()};

			for (ecs_query_row_t& row : ecs_t::inner_join({.data = slot_refs, .size = std::size(slot_refs)}))
			{
				component_system_animation_slot_t& attachment = row.get_mutable<component_system_animation_slot_t>();

				if (attachment.skeleton == resource_id)
					attachment.skeleton = NULL_RESOURCE_HANDLE;
			}

			return;
		}

		{
			ecs_component_table_ref_t refs[] = {libraries.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const component_system_animation_library_t& sys		 = row.get<component_system_animation_library_t>();
				const animator_library_t&					library	 = processor._libraries.get({sys.lib_alloc.index, sys.lib_alloc.generation});
				bool										affected = resource_type == resource_type_e::animation_library && sys.animation_library == resource_id;

				if (resource_type == resource_type_e::animation)
				{
					for (u32 i = 0; i < library.layer_count && !affected; ++i)
					{
						const animator_layer_t&		   layer  = library.layers[i];
						const animator_state_handle_t* states = layer.state_count == 0 ? nullptr : processor._aux.get<animator_state_handle_t>(layer.state_handles);

						for (u32 j = 0; j < layer.state_count && !affected; ++j)
						{
							const animator_state_t& state = processor._states.get(states[j]);

							for (u32 k = 0; k < state.clip_count; ++k)
								affected |= state.clips[k].clip_handle == resource_id;
						}
					}
				}

				if (affected)
					entities.push_back(row.id);
			}
		}

		if (resource_type == resource_type_e::animation)
		{
			ecs_component_table_ref_t refs[] = {players.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const component_system_animation_player_t& player = row.get<component_system_animation_player_t>();

				if (player.animation == resource_id)
					entities.push_back(row.id);
			}
		}

		for (entity_id_t id : entities)
		{
			if (libraries.has(id))
				processor.release_library(id);
			else
				processor._world->get_component_table<component_system_animation_player_t>().remove(id);

			auto& pose = poses.get_as<component_system_skeleton_t>(id);
			processor.reset_local_pose(pose, *resource_manager.find_runtime<skeleton_runtime_t>(pose.skeleton));
		}
	}

	void animation_processor_t::create_library(entity_id_t id)
	{
		const component_animation_library_t& comp_lib = _world->get_component_table<component_animation_library_t>().get_as<component_animation_library_t>(id);
		resource_manager_t&					 rm		  = resource_manager_t::get();
		const animation_library_runtime_t*	 res_lib  = rm.find_runtime<animation_library_runtime_t>(comp_lib.animation_library);

		const auto& pose = _world->get_component_table<component_system_skeleton_t>().get_as_const<component_system_skeleton_t>(id);

		if (res_lib == nullptr || pose.skeleton != res_lib->skeleton)
			return;

		const skeleton_runtime_t* res_skeleton = rm.find_runtime<skeleton_runtime_t>(pose.skeleton);

		component_system_animation_library_t& sys = _world->get_component_table<component_system_animation_library_t>().add_or_get_as<component_system_animation_library_t>(id);

		const animator_library_handle_t handle = _libraries.add();
		sys.lib_alloc						   = {handle.index, handle.generation};
		sys.animation_library				   = comp_lib.animation_library;

		animator_library_t& anim_lib = _libraries.get(handle);

		const animation_library_layer_runtime_t* res_layers			= res_lib->layers;
		skeleton_mask_runtime_t*				 res_skeleton_masks = res_skeleton->mask_count == 0 ? nullptr : rm.get_memory().get<skeleton_mask_runtime_t>(res_skeleton->masks);

		anim_lib.layer_count = res_lib->layer_count;

		for (u32 i = 0; i < res_lib->layer_count; i++)
		{
			animator_layer_t&						 layer	   = anim_lib.layers[i];
			const animation_library_layer_runtime_t& res_layer = res_layers[i];

			layer.weight	= i == 0 ? 1.0f : res_layer.weight;
			layer.name_hash = res_layer.name_hash;
			layer.mask		= {};

			if (res_layer.mask != NULL_SID)
			{
				for (u32 j = 0; j < res_skeleton->mask_count; j++)
				{
					const skeleton_mask_runtime_t& mask_rt = res_skeleton_masks[j];

					if (mask_rt.name_hash == res_layer.mask)
					{
						layer.mask = mask_rt.value;
						break;
					}
				}
			}

			const animation_library_state_runtime_t* states = res_layer.state_count == 0 ? nullptr : rm.get_memory().get<animation_library_state_runtime_t>(res_layers[i].states);

			layer.state_handles = res_layer.state_count == 0 ? chunk_handle32_t{} : _aux.allocate<animator_state_handle_t>(res_layer.state_count);
			layer.state_count	= res_layer.state_count;

			for (u32 j = 0; j < res_layer.state_count; j++)
			{
				const animation_library_state_runtime_t& res_state	  = states[j];
				const animator_state_handle_t			 state_handle = _states.add();
				animator_state_t&						 state		  = _states.get(state_handle);

				state.layer_index		   = i;
				state.clip_count		   = res_state.clip_count;
				state.speed				   = res_state.speed;
				state.blend_type		   = res_state.blend_type;
				state.blend_position_value = res_state.initial_blend_value;
				state.loop				   = res_state.loop;
				state.name_hash			   = res_state.name_hash;

				if (res_state.triangle_count != 0)
				{
					state.delaunay_triangles = _aux.allocate<animation_library_state_delaunay_triangle_t>(res_state.triangle_count);
					state.triangle_count	 = res_state.triangle_count;

					animation_library_state_delaunay_triangle_t*	   state_tris = _aux.get<animation_library_state_delaunay_triangle_t>(state.delaunay_triangles);
					const animation_library_state_delaunay_triangle_t* tris		  = rm.get_memory().get<animation_library_state_delaunay_triangle_t>(res_state.delaunay_triangles);

					for (u32 t = 0; t < res_state.triangle_count; t++)
					{
						state_tris[t] = tris[t];
					}
				}

				for (u32 k = 0; k < res_state.clip_count; k++)
				{
					const animation_library_clip_runtime_t& res_clip = res_state.clips[k];

					state.clips[k].blend_position = res_clip.weight_value;
					state.clips[k].clip_handle	  = res_clip.animation_clip;
					state.clips[k].speed		  = res_clip.playback_speed;
					state.clips[k].start_time	  = res_clip.start_time;
				}

				_aux.get<animator_state_handle_t>(layer.state_handles)[j] = state_handle;

				if (j == res_layer.default_active_state)
					layer.active_state = state_handle;
				else if (j == 0 && res_layer.default_active_state == UINT32_MAX)
					layer.active_state = state_handle;
			}
		}
	}

	void animation_processor_t::release_library(entity_id_t id)
	{
		component_system_animation_library_t& sys = _world->get_component_table<component_system_animation_library_t>().get_as<component_system_animation_library_t>(id);

		const animator_library_handle_t lib_handle = {sys.lib_alloc.index, sys.lib_alloc.generation};
		const animator_library_t&		anim_lib   = _libraries.get(lib_handle);

		sys = {};
		_world->get_component_table<component_system_animation_library_t>().remove(id);

		for (u32 i = 0; i < anim_lib.layer_count; i++)
		{
			const animator_layer_t&		   layer		 = anim_lib.layers[i];
			const animator_state_handle_t* state_handles = layer.state_count == 0 ? nullptr : _aux.get<animator_state_handle_t>(layer.state_handles);

			for (u32 j = 0; j < layer.state_count; j++)
			{
				animator_state_t& state = _states.get(state_handles[j]);

				if (state.triangle_count != 0)
					_aux.free(state.delaunay_triangles);

				_states.remove(state_handles[j]);
			}

			if (layer.state_handles)
				_aux.free(layer.state_handles);
		}

		_libraries.remove(lib_handle);
	}

	void animation_processor_t::tick_players(f32 dt)
	{
		const ecs_component_table_t& table_player	  = _world->get_component_table<component_animation_player_t>();
		ecs_component_table_t&		 table_sys_player = _world->get_component_table<component_system_animation_player_t>();
		ecs_component_table_t&		 table_poses	  = _world->get_component_table<component_system_skeleton_t>();
		resource_manager_t&			 rm				  = resource_manager_t::get();

		// Only sample when the pose or playback time changes.
		const ecs_component_table_ref_t refs[] = {table_player.ref(), table_sys_player.ref(), table_poses.ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const component_animation_player_t& player	 = row.get<component_animation_player_t>();
			auto&								sys		 = row.get_mutable<component_system_animation_player_t>(1);
			component_system_skeleton_t&		pose	 = row.get_mutable<component_system_skeleton_t>();
			const skeleton_runtime_t*			skeleton = rm.find_runtime<skeleton_runtime_t>(pose.skeleton);

			const bool changed = sys.animation != player.animation;

			if (changed)
				sys = {.animation = player.animation};

			const animation_runtime_t* animation = rm.find_runtime<animation_runtime_t>(player.animation);

			if (animation == nullptr || animation->required_joint_count > pose.joint_count)
			{
				if (changed)
					reset_local_pose(pose, *skeleton);

				continue;
			}

			decomposed_bone_t* decomposed = _decomposition_aux.get<decomposed_bone_t>(pose.local_pose);

			const f32  previous_time = sys.sample_time;
			const bool first_sample	 = sys.last_sample_time < 0.0f;
			i32		   loop_count	 = 0;

			if (sys.last_sample_time < 0.0f || sys.mask != player.mask)
			{
				reset_local_pose(pose, *skeleton);

				sys.mask			 = player.mask;
				sys.mask_index		 = UINT32_MAX;
				sys.last_sample_time = -1.0f;

				if (player.mask != NULL_SID && skeleton->mask_count != 0)
				{
					const skeleton_mask_runtime_t* masks = rm.get_memory().get<skeleton_mask_runtime_t>(skeleton->masks);

					for (u32 i = 0; i < skeleton->mask_count; ++i)
					{
						if (masks[i].name_hash == player.mask)
						{
							sys.mask_index = i;
							break;
						}
					}
				}
			}

			if (player.is_scrub)
				sys.sample_time = math::clamp(player.scrub_ratio, 0.0f, 1.0f) * animation->duration;
			else
			{
				sys.sample_time += dt * player.speed_multiplier;

				if (player.is_looping && animation->duration > 0.0f)
				{
					loop_count		= static_cast<i32>(math::floor(sys.sample_time / animation->duration));
					sys.sample_time = math::fmodf(sys.sample_time, animation->duration);

					if (sys.sample_time < 0.0f)
						sys.sample_time += animation->duration;
				}
				else
					sys.sample_time = math::clamp(sys.sample_time, 0.0f, animation->duration);
			}

			if (!player.is_scrub && dt * player.speed_multiplier != 0.0f && animation->duration > 0.0f && animation->event_count != 0)
			{
				dispatch_animation_events(row.id,
										  *animation,
										  {
											  .previous_sample	= static_cast<u32>(math::round(previous_time * ANIMATION_TICKS_PER_SECOND)),
											  .sample			= static_cast<u32>(math::round(sys.sample_time * ANIMATION_TICKS_PER_SECOND)),
											  .start_sample		= 0,
											  .end_sample		= static_cast<u32>(math::round(animation->duration * ANIMATION_TICKS_PER_SECOND)),
											  .loop_count		= loop_count,
											  .include_previous = first_sample,
											  .reverse			= dt * player.speed_multiplier < 0.0f,
										  });
			}

			pose.needs_evaluation |= pose.in_place != player.in_place;
			pose.in_place = player.in_place;

			if (sys.sample_time == sys.last_sample_time)
				continue;

			const skeleton_mask_t  empty_mask	   = {};
			const skeleton_mask_t& mask			   = sys.mask_index == UINT32_MAX ? empty_mask : rm.get_memory().get<skeleton_mask_runtime_t>(skeleton->masks)[sys.mask_index].value;
			skeleton_mask_t		   position_writes = {};
			skeleton_mask_t		   rotation_writes = {};
			skeleton_mask_t		   scale_writes	   = {};

			animation_sampler_t::sample_animation({
				.animation		   = animation,
				.bones			   = decomposed,
				.mask			   = mask,
				.out_position_mask = position_writes,
				.out_rotation_mask = rotation_writes,
				.out_scale_mask	   = scale_writes,
				.sample_time	   = sys.sample_time,
			});

			sys.last_sample_time  = sys.sample_time;
			pose.needs_evaluation = true;
		}
	}

	void animation_processor_t::dispatch_animation_events(entity_id_t entity, const animation_runtime_t& animation, const event_interval_t& interval)
	{
		u32	 previous_sample  = interval.previous_sample;
		bool include_previous = interval.include_previous;

		// fire crossed events once, in playback order, including the first tick on entry.
		const auto dispatch_events = [&](u32 begin, u32 end, bool include_begin) {
			for (u32 event_index = 0; event_index < animation.event_count; ++event_index)
			{
				const animation_event_t& event	 = animation.events[interval.reverse ? animation.event_count - event_index - 1 : event_index];
				const bool				 crossed = interval.reverse ? event.time < begin && event.time >= end : event.time > begin && event.time <= end;

				if (crossed || (include_begin && event.time == begin))
					_world->on_animation_callback(entity, event.name_hash);
			}
		};

		// split the event interval at every loop boundary.
		const u32 crossings = static_cast<u32>(interval.reverse ? -interval.loop_count : interval.loop_count);

		for (u32 crossing = 0; crossing < crossings; ++crossing)
		{
			dispatch_events(previous_sample, interval.reverse ? interval.start_sample : interval.end_sample, include_previous);

			previous_sample	 = interval.reverse ? interval.end_sample : interval.start_sample;
			include_previous = true;
		}

		dispatch_events(previous_sample, interval.sample, include_previous);
	}

	void animation_processor_t::process_state(const process_state_params_t& params)
	{
		animator_state_t& state = params.state;

		if (state.clip_count == 0)
			return;

		// state processing accesses resource memory for sampling
		// TODO: think of an alternative more local memory access.
		u32 clip_indices[3] = {};
		f32 weights[3]		= {};
		u32 clip_count		= 0;

		if (state.blend_type == animation_library_blend_type_e::no_blend || state.clip_count == 1)
		{
			weights[0] = 1.0f;
			clip_count = 1;
		}
		else if (state.blend_type == animation_library_blend_type_e::blend_1d)
		{
			const f32 target	 = state.blend_position_value.x;
			u32		  lower_idx	 = UINT32_MAX;
			u32		  higher_idx = UINT32_MAX;
			f32		  lower_val	 = -10.0f;
			f32		  higher_val = 10.0f;

			for (u32 i = 0; i < state.clip_count; i++)
			{
				const f32 position = state.clips[i].blend_position.x;

				if (position <= target && position > lower_val)
				{
					lower_val = position;
					lower_idx = i;
				}

				if (position >= target && position < higher_val)
				{
					higher_val = position;
					higher_idx = i;
				}
			}

			if (lower_idx == UINT32_MAX && higher_idx == UINT32_MAX)
				return;

			clip_count = 1;
			weights[0] = 1.0f;

			if (lower_idx == UINT32_MAX)
			{
				// sample_clip higher_idx at full
				clip_indices[0] = higher_idx;
			}
			else if (higher_idx == UINT32_MAX || lower_idx == higher_idx)
			{
				// sample_clip lower_idx at full
				clip_indices[0] = lower_idx;
			}
			else
			{
				clip_indices[0] = lower_idx;
				clip_indices[1] = higher_idx;
				weights[1]		= (target - lower_val) / (higher_val - lower_val);
				weights[0]		= 1.0f - weights[1];
				clip_count		= 2;
			}
		}
		else if (state.blend_type == animation_library_blend_type_e::blend_2d && state.triangle_count == 0)
		{
			// without triangles, blend the two clips on the closest segment in the sorted chain.
			f32 closest_distance = MATH_INF_F;

			for (u32 i = 0; i + 1 < state.clip_count; ++i)
			{
				// project onto this segment, clamping to its ends and choosing the first clip if both coincide.
				const vec2f_t& a			 = state.clips[i].blend_position;
				const vec2f_t  edge			 = state.clips[i + 1].blend_position - a;
				const f32	   length_sqr	 = edge.magnitude_sqr();
				const f32	   blend		 = length_sqr > 0.0f ? math::clamp(vec2f_t::dot(state.blend_position_value - a, edge) / length_sqr, 0.0f, 1.0f) : 0.0f;
				const vec2f_t  closest_point = a + edge * blend;
				const f32	   distance		 = (state.blend_position_value - closest_point).magnitude_sqr();

				if (distance >= closest_distance)
					continue;

				closest_distance = distance;
				clip_indices[0]	 = i;
				clip_indices[1]	 = i + 1;
				weights[0]		 = 1.0f - blend;
				weights[1]		 = blend;
				clip_count		 = 2;
			}
		}
		else if (state.clip_count > 2)
		{
			const animation_library_state_delaunay_triangle_t* tris = state.triangle_count == 0 ? nullptr : _aux.get<animation_library_state_delaunay_triangle_t>(state.delaunay_triangles);

			for (u32 i = 0; i < state.triangle_count; i++)
			{
				const animation_library_state_delaunay_triangle_t& tri	   = tris[i];
				const vec2f_t									   offset  = state.blend_position_value - tri.v0;
				const f32										   weight1 = tri.coeff1.x * offset.x + tri.coeff1.y * offset.y;
				const f32										   weight2 = tri.coeff2.x * offset.x + tri.coeff2.y * offset.y;
				const f32										   weight0 = 1.0f - weight1 - weight2;
				const f32										   eps	   = -0.00001f;

				if (weight0 > eps && weight1 > eps && weight2 > eps)
				{
					clip_indices[0] = tri.clip_index0;
					clip_indices[1] = tri.clip_index1;
					clip_indices[2] = tri.clip_index2;
					weights[0]		= math::max(weight0, 0.0f);
					weights[1]		= math::max(weight1, 0.0f);
					weights[2]		= math::max(weight2, 0.0f);
					clip_count		= 3;
					break;
				}
			}

			// find closest edge
			if (clip_count == 0)
			{
				f32 closest_distance = MATH_INF_F;

				for (u32 i = 0; i < state.triangle_count; i++)
				{
					const animation_library_state_delaunay_triangle_t& tri			 = tris[i];
					const vec2f_t&									   a			 = state.clips[tri.clip_index0].blend_position;
					const vec2f_t&									   b			 = state.clips[tri.clip_index1].blend_position;
					const vec2f_t&									   c			 = state.clips[tri.clip_index2].blend_position;
					const vec3f_t									   edge_weights	 = math::closest_triangle_barycentric_2d(state.blend_position_value, a, b, c);
					const vec2f_t									   closest_point = a * edge_weights.x + b * edge_weights.y + c * edge_weights.z;
					const f32										   distance		 = (state.blend_position_value - closest_point).magnitude_sqr();

					if (distance >= closest_distance)
						continue;

					closest_distance = distance;
					clip_indices[0]	 = tri.clip_index0;
					clip_indices[1]	 = tri.clip_index1;
					clip_indices[2]	 = tri.clip_index2;
					weights[0]		 = edge_weights.x;
					weights[1]		 = edge_weights.y;
					weights[2]		 = edge_weights.z;
					clip_count		 = 3;
				}
			}
		}

		if (clip_count == 0)
			return;

		const animation_runtime_t* animations[3] = {};

		for (u32 i = 0; i < clip_count; i++)
		{
			if (weights[i] <= 0.0f)
				continue;

			animations[i] = resource_manager_t::get().find_runtime<animation_runtime_t>(state.clips[clip_indices[i]].clip_handle);

			if (animations[i] == nullptr || animations[i]->required_joint_count > params.joint_count)
				return;
		}

		f32 total_weight = 0.0f;
		f32 duration	 = 0.0f;

		for (u32 i = 0; i < clip_count; i++)
		{
			if (weights[i] <= 0.0f)
				continue;

			const animator_clip_t& clip = state.clips[clip_indices[i]];

			const f32 anim_res_duration = animations[i]->duration;

			if (!math::almost_equal(clip.speed, 0.0f))
			{
				total_weight += weights[i];
				duration += ((anim_res_duration - math::clamp(clip.start_time, 0.0f, anim_res_duration)) / clip.speed) * weights[i];
			}
		}

		if (!math::almost_equal(total_weight, 0.0f))
			duration /= total_weight;

		// keep the loop count before wrapping so large steps can cross several loops.
		const f32  previous_phase = state.current_phase;
		const f32  phase_delta	  = !math::almost_equal(duration, 0.0f) && !math::almost_equal(state.speed, 0.0f) ? params.dt / (duration / state.speed) : 0.0f;
		const f32  next_phase	  = previous_phase + phase_delta;
		const i32  loop_count	  = state.loop ? static_cast<i32>(math::floor(next_phase)) : 0;
		const bool reverse		  = phase_delta < 0.0f;

		state.current_phase = state.loop ? next_phase - static_cast<f32>(loop_count) : math::clamp(next_phase, 0.0f, 1.0f);

		// reset inactive clips so they do not replay events when their blend weight returns.
		u32 active_clips = 0;

		for (u32 i = 0; i < clip_count; ++i)
		{
			if (weights[i] > 0.0f)
				active_clips |= 1u << clip_indices[i];
		}

		for (u32 i = 0; i < state.clip_count; ++i)
		{
			if ((active_clips & (1u << i)) == 0)
				state.clips[i].last_sample = UINT32_MAX;
		}

		f32 accumulated_weight = 0.0f;

		for (u32 i = 0; i < clip_count; i++)
		{
			animator_clip_t& clip = state.clips[clip_indices[i]];

			if (weights[i] <= 0.0f)
				continue;

			const animation_runtime_t& animation	 = *animations[i];
			const f32				   start_time	 = math::clamp(clip.start_time, 0.0f, animation.duration);
			const f32				   clip_duration = animation.duration - start_time;
			const bool				   frozen		 = math::almost_equal(clip.speed, 0.0f);
			const f32				   sample_time	 = start_time + (frozen ? 0.0f : state.current_phase * clip_duration);

			// use millisecond ticks for events while keeping pose sampling in seconds.
			const u32  sample			= static_cast<u32>(math::round(sample_time * ANIMATION_TICKS_PER_SECOND));
			bool	   include_previous = clip.last_sample == UINT32_MAX;
			u32		   previous_sample	= include_previous ? static_cast<u32>(math::round((start_time + (frozen ? 0.0f : previous_phase * clip_duration)) * ANIMATION_TICKS_PER_SECOND)) : clip.last_sample;
			const bool phase_delta_zero = math::almost_equal(phase_delta, 0.0f);

			if (!frozen && !phase_delta_zero && clip_duration > 0.0f)
				clip.last_sample = sample;

			if (animation.event_count != 0 && !frozen && !phase_delta_zero && clip_duration > 0.0f)
			{
				dispatch_animation_events(params.entity,
										  animation,
										  {
											  .previous_sample	= previous_sample,
											  .sample			= sample,
											  .start_sample		= static_cast<u32>(math::round(start_time * ANIMATION_TICKS_PER_SECOND)),
											  .end_sample		= static_cast<u32>(math::round(animation.duration * ANIMATION_TICKS_PER_SECOND)),
											  .loop_count		= loop_count,
											  .include_previous = include_previous,
											  .reverse			= reverse,
										  });
			}

			// events still advance when pose sampling is skipped.
			if (!params.sample_animation)
				continue;

			const bool first = math::almost_equal(accumulated_weight, 0.0f);

			accumulated_weight += weights[i];

			skeleton_mask_t position_writes = {};
			skeleton_mask_t rotation_writes = {};
			skeleton_mask_t scale_writes	= {};

			animation_sampler_t::sample_animation({
				.animation		   = animations[i],
				.bones			   = first ? params.decomposed : params.scratch,
				.mask			   = params.mask,
				.out_position_mask = position_writes,
				.out_rotation_mask = rotation_writes,
				.out_scale_mask	   = scale_writes,
				.sample_time	   = sample_time,
			});

			if (!first)
			{
				blend_decomposed({
					.store					= params.decomposed,
					.target					= params.scratch,
					.target_position_writes = position_writes,
					.target_rotation_writes = rotation_writes,
					.target_scale_writes	= scale_writes,
					.joint_count			= params.joint_count,
					.blend					= weights[i] / accumulated_weight,
				});
			}

			params.out_position_mask |= position_writes;
			params.out_rotation_mask |= rotation_writes;
			params.out_scale_mask |= scale_writes;
		}
	}

	void animation_processor_t::reset_state(animator_state_t& state)
	{
		state.current_phase = 0.0f;

		// allow starting events to fire again when this state restarts.
		for (u32 i = 0; i < state.clip_count; ++i)
			state.clips[i].last_sample = UINT32_MAX;
	}

	void animation_processor_t::blend_decomposed(const blend_decomposed_params_t& params)
	{
		if (params.blend == 0.0f)
			return;

		const bool full_weight = params.blend == 1.0f;

		for (u32 i = 0; i < params.joint_count; i++)
		{
			decomposed_bone_t&		 src	  = params.store[i];
			const decomposed_bone_t& incoming = params.target[i];

			if (params.target_position_writes.masked(i))
				src.position = full_weight ? incoming.position : vec3f_t::lerp(src.position, incoming.position, params.blend);

			if (params.target_rotation_writes.masked(i))
				src.rotation = full_weight ? incoming.rotation : quat_t::slerp(src.rotation, incoming.rotation, params.blend);

			if (params.target_scale_writes.masked(i))
				src.scale = full_weight ? incoming.scale : vec3f_t::lerp(src.scale, incoming.scale, params.blend);
		}
	}
}
