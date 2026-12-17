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

#include "editor/commands/editor_commands_world_view.hpp"
#include "editor/commands/editor_command_component_edit.hpp"
#include "editor/commands/editor_commands_entity.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_util.hpp"

#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

#include <algorithm>

namespace sfg
{
	namespace
	{
		f32 get_axis_value(const vec3f_t& value, u8 axis)
		{
			if (axis == 0)
				return value.x;

			if (axis == 1)
				return value.y;

			return value.z;
		}

		void set_axis_value(vec3f_t& value, u8 axis, f32 scalar)
		{
			if (axis == 0)
				value.x = scalar;
			else if (axis == 1)
				value.y = scalar;
			else
				value.z = scalar;
		}

		const char* get_axis_label(u8 axis)
		{
			if (axis == 0)
				return "X";

			if (axis == 1)
				return "Y";

			return "Z";
		}

		vec3f_t reflect_across_axis(const vec3f_t& v, u8 axis)
		{
			vec3f_t result = v;

			if (axis == 0)
				result.x = -result.x;
			else if (axis == 1)
				result.y = -result.y;
			else
				result.z = -result.z;

			return result;
		}

		quat_t mirror_quat_across_axis(const quat_t& rotation, u8 axis)
		{
			const vec3f_t ex = reflect_across_axis(rotation * vec3f_t::right, axis);
			const vec3f_t ey = reflect_across_axis(rotation * vec3f_t::up, axis);
			const vec3f_t ez = reflect_across_axis(rotation * vec3f_t(0.0f, 0.0f, 1.0f), axis);

			// flip local X so the reflected basis stays right-handed (det == +1) while preserving mirrored forward/up
			const vec3f_t rx	 = -ex;
			const f32	  mat[9] = {
				rx.x,
				ey.x,
				ez.x,
				rx.y,
				ey.y,
				ez.y,
				rx.z,
				ey.z,
				ez.z,
			};

			return quat_t::from_rotation_matrix3x3(mat).normalized();
		}

		u64 splitmix64_next(u64& state)
		{
			state += 0x9E3779B97F4A7C15ull;
			u64 z = state;
			z	  = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ull;
			z	  = (z ^ (z >> 27u)) * 0x94D049BB133111EBull;
			return z ^ (z >> 31u);
		}

		f32 random_unit(u64& state)
		{
			const u64 bits = splitmix64_next(state) >> 40u;
			return static_cast<f32>(bits) / static_cast<f32>(1ull << 24u);
		}

		f32 random_signed(u64& state)
		{
			return random_unit(state) * 2.0f - 1.0f;
		}

		bool commit_transform_batch(editor_world_handle_t handle, world_t& world, span_t<const entity_id_t> entities, span_t<const component_transform_t> previous, span_t<const component_transform_t> next)
		{
			frame_vector_t<ostream_t> previous_streams = {};
			frame_vector_t<ostream_t> next_streams	   = {};

			previous_streams.reserve(entities.size);
			next_streams.reserve(entities.size);

			for (size_t i = 0; i < entities.size; ++i)
			{
				component_transform_t prev_copy		= previous.data[i];
				component_transform_t next_copy		= next.data[i];
				ostream_t			  before_stream = {};
				ostream_t			  after_stream	= {};

				if (!reflection_registry_t::get().type_to_stream(type_id_t<component_transform_t>::value, &prev_copy, nullptr, before_stream) ||
					!reflection_registry_t::get().type_to_stream(type_id_t<component_transform_t>::value, &next_copy, nullptr, after_stream))
				{
					SFG_ERR("failed to serialize transform batch for entity {0}", entities.data[i]);
					return false;
				}

				previous_streams.push_back(std::move(before_stream));
				next_streams.push_back(std::move(after_stream));
			}

			for (size_t i = 0; i < entities.size; ++i)
			{
				world.set_entity_pos_local(entities.data[i], next.data[i].pos);
				world.set_entity_rot_local(entities.data[i], next.data[i].rot);
				world.set_entity_scale_local(entities.data[i], next.data[i].scale);
				world.mark_entity_teleported(entities.data[i]);
			}

			if (!editor_command_component_edit_t::edit(handle, entities, type_id_t<component_transform_t>::value, {.data = previous_streams.data(), .size = previous_streams.size()}, {.data = next_streams.data(), .size = next_streams.size()}))
			{
				for (size_t i = 0; i < entities.size; ++i)
				{
					world.set_entity_pos_local(entities.data[i], previous.data[i].pos);
					world.set_entity_rot_local(entities.data[i], previous.data[i].rot);
					world.set_entity_scale_local(entities.data[i], previous.data[i].scale);
					world.mark_entity_teleported(entities.data[i]);
				}

				world.update_world_transforms();
				return false;
			}

			world.update_world_transforms();
			return true;
		}

		struct entity_axis_span_t
		{
			entity_id_t entity	 = NULL_ENTITY_ID;
			vec3f_t		abs_pos	 = vec3f_t::zero;
			f32			min_val	 = 0.0f;
			f32			max_val	 = 0.0f;
			f32			center	 = 0.0f;
			u32			orig_idx = 0;
		};

		entity_axis_span_t measure_entity_axis_span(const world_t& world, entity_id_t entity, u8 axis, bool use_bounds, u32 orig_idx)
		{
			const vec3f_t abs_pos = world.get_entity_pos_last_abs(entity);
			const f32	  pos_val = get_axis_value(abs_pos, axis);

			entity_axis_span_t span = {
				.entity	  = entity,
				.abs_pos  = abs_pos,
				.min_val  = pos_val,
				.max_val  = pos_val,
				.center	  = pos_val,
				.orig_idx = orig_idx,
			};

			if (use_bounds)
			{
				aabb_t bounds = {};

				if (editor_world_util_t::get_entity_tree_mesh_bounds(world, entity, bounds))
				{
					span.min_val = get_axis_value(bounds.bounds_min, axis);
					span.max_val = get_axis_value(bounds.bounds_max, axis);
					span.center	 = (span.min_val + span.max_val) * 0.5f;
				}
			}

			return span;
		}

		vec3f_t world_pos_to_entity_local(const world_t& world, entity_id_t entity, const vec3f_t& abs_pos)
		{
			const entity_id_t parent = world.get_entity_parent(entity);

			if (parent == NULL_ENTITY_ID)
				return abs_pos;

			const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
			return world_t::abs_pos_to_local(abs_pos, parent_matrix);
		}
	}

	bool editor_commands_world_view_t::snap_selection_to_camera(editor_world_handle_t handle)
	{
		editor_world_t&				 editor_world = *editor_world_controller_t::get().get_editor_world(handle);
		editor_world_edit_context_t& context	  = editor_world.get_edit_context();
		world_t&					 world		  = editor_world.get_world();

		if (!editor_world.is_editor_control_enabled() || context.get_edit_type() != editor_world_edit_type_e::full_control)
			return false;

		editor_world.get_input_controller().deactivate();

		frame_vector_t<entity_id_t> entities = {};
		entities.resize(context.get_selected_entities().size);
		entities.resize(context.collect_selected_mutable_root_entities(world, {.data = entities.data(), .size = entities.size()}));

		if (entities.empty())
			return false;

		world.update_world_transforms();

		const entity_id_t camera		  = context.get_editor_camera_entity();
		const vec3f_t	  camera_position = world.get_entity_pos_last_abs(camera);
		const quat_t	  camera_rotation = world.get_entity_rot_last_abs(camera);

		frame_vector_t<component_transform_t> previous = {};
		frame_vector_t<component_transform_t> next	   = {};
		previous.reserve(entities.size());
		next.reserve(entities.size());

		for (entity_id_t entity : entities)
		{
			previous.push_back({.pos = world.get_entity_pos_local(entity), .rot = world.get_entity_rot_local(entity), .scale = world.get_entity_scale_local(entity)});

			component_transform_t transform = {.pos = camera_position, .rot = camera_rotation, .scale = previous.back().scale};
			const entity_id_t	  parent	= world.get_entity_parent(entity);

			if (parent != NULL_ENTITY_ID)
			{
				const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
				transform.pos				 = world_t::abs_pos_to_local(camera_position, parent_matrix);
				transform.rot				 = world_t::abs_rot_to_local(camera_rotation, world.get_entity_rot_last_abs(parent));
			}

			next.push_back(transform);
		}

		return commit_transform_batch(handle, world, {.data = entities.data(), .size = entities.size()}, {.data = previous.data(), .size = previous.size()}, {.data = next.data(), .size = next.size()});
	}

	bool editor_commands_world_view_t::align_selection(editor_world_handle_t handle, const editor_align_desc_t& desc)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(handle);

		if (editor_world == nullptr || !editor_world->is_editor_control_enabled())
			return false;

		editor_world_edit_context_t& context = editor_world->get_edit_context();
		world_t&					 world	 = editor_world->get_world();

		if (context.get_edit_type() != editor_world_edit_type_e::full_control || desc.axis > 2)
			return false;

		editor_world->get_input_controller().deactivate();

		frame_vector_t<entity_id_t> entities = {};
		entities.resize(context.get_selected_entities().size);
		entities.resize(context.collect_selected_mutable_root_entities(world, {.data = entities.data(), .size = entities.size()}));

		if (entities.size() < 2)
		{
			editor_world->get_input_controller().show_toast("Select at least 2 entities to align");
			return false;
		}

		world.update_world_transforms();

		frame_vector_t<entity_axis_span_t> spans = {};
		spans.reserve(entities.size());

		f32 overall_min = 0.0f;
		f32 overall_max = 0.0f;

		for (u32 i = 0; i < static_cast<u32>(entities.size()); ++i)
		{
			const entity_axis_span_t span = measure_entity_axis_span(world, entities[i], desc.axis, desc.use_bounds, i);

			if (i == 0)
			{
				overall_min = span.min_val;
				overall_max = span.max_val;
			}
			else
			{
				overall_min = math::min(overall_min, span.min_val);
				overall_max = math::max(overall_max, span.max_val);
			}

			spans.push_back(span);
		}

		f32 target_val = (overall_min + overall_max) * 0.5f;

		if (desc.reference == editor_align_reference_e::anchor)
		{
			const entity_id_t anchor	= context.get_mutable_entity_anchor(world);
			u32				  anchor_id = static_cast<u32>(spans.size() - 1);

			for (u32 i = 0; i < static_cast<u32>(spans.size()); ++i)
			{
				if (spans[i].entity == anchor)
				{
					anchor_id = i;
					break;
				}
			}

			target_val = spans[anchor_id].center;
		}
		else if (desc.reference == editor_align_reference_e::min)
			target_val = overall_min;
		else if (desc.reference == editor_align_reference_e::max)
			target_val = overall_max;

		frame_vector_t<component_transform_t> previous = {};
		frame_vector_t<component_transform_t> next	   = {};
		previous.reserve(entities.size());
		next.reserve(entities.size());

		for (size_t i = 0; i < entities.size(); ++i)
		{
			const entity_id_t		  entity = entities[i];
			const entity_axis_span_t& span	 = spans[i];

			previous.push_back({
				.pos   = world.get_entity_pos_local(entity),
				.rot   = world.get_entity_rot_local(entity),
				.scale = world.get_entity_scale_local(entity),
			});

			f32 current_ref = span.center;

			if (desc.use_bounds)
			{
				if (desc.reference == editor_align_reference_e::min)
					current_ref = span.min_val;
				else if (desc.reference == editor_align_reference_e::max)
					current_ref = span.max_val;
			}

			const f32 delta		  = target_val - current_ref;
			vec3f_t	  new_abs_pos = span.abs_pos;
			set_axis_value(new_abs_pos, desc.axis, get_axis_value(span.abs_pos, desc.axis) + delta);

			component_transform_t updated = previous.back();
			updated.pos					  = world_pos_to_entity_local(world, entity, new_abs_pos);
			next.push_back(updated);
		}

		if (!commit_transform_batch(handle, world, {.data = entities.data(), .size = entities.size()}, {.data = previous.data(), .size = previous.size()}, {.data = next.data(), .size = next.size()}))
			return false;

		char  toast[64] = {};
		char* cur		= toast;
		char* end		= toast + sizeof(toast);

		char_util::append(cur, end, "Aligned ");
		char_util::append_u64(cur, end, entities.size());
		char_util::append(cur, end, " entities (");
		char_util::append(cur, end, get_axis_label(desc.axis));
		char_util::append(cur, end, ")");
		editor_world->get_input_controller().show_toast(toast);
		return true;
	}

	bool editor_commands_world_view_t::distribute_selection(editor_world_handle_t handle, const editor_distribute_desc_t& desc)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(handle);

		if (editor_world == nullptr || !editor_world->is_editor_control_enabled())
			return false;

		editor_world_edit_context_t& context = editor_world->get_edit_context();
		world_t&					 world	 = editor_world->get_world();

		if (context.get_edit_type() != editor_world_edit_type_e::full_control || desc.axis > 2)
			return false;

		editor_world->get_input_controller().deactivate();

		frame_vector_t<entity_id_t> entities = {};
		entities.resize(context.get_selected_entities().size);
		entities.resize(context.collect_selected_mutable_root_entities(world, {.data = entities.data(), .size = entities.size()}));

		if (entities.size() < 3)
		{
			editor_world->get_input_controller().show_toast("Select at least 3 entities to distribute");
			return false;
		}

		world.update_world_transforms();

		frame_vector_t<entity_axis_span_t> spans = {};
		spans.reserve(entities.size());

		for (u32 i = 0; i < static_cast<u32>(entities.size()); ++i)
			spans.push_back(measure_entity_axis_span(world, entities[i], desc.axis, desc.use_bounds, i));

		std::sort(spans.begin(), spans.end(), [](const entity_axis_span_t& a, const entity_axis_span_t& b) { return a.center < b.center; });

		frame_vector_t<f32> deltas = {};
		deltas.resize(entities.size(), 0.0f);

		const size_t count = spans.size();

		if (!desc.use_bounds)
		{
			const f32 start_val = spans[0].center;
			const f32 end_val	= spans[count - 1].center;
			const f32 step		= (end_val - start_val) / static_cast<f32>(count - 1);

			for (size_t i = 1; i + 1 < count; ++i)
			{
				const f32 target		  = start_val + step * static_cast<f32>(i);
				deltas[spans[i].orig_idx] = target - spans[i].center;
			}
		}
		else
		{
			f32 middle_size_sum = 0.0f;

			for (size_t i = 1; i + 1 < count; ++i)
				middle_size_sum += math::max(spans[i].max_val - spans[i].min_val, 0.0f);

			const f32 available = (spans[count - 1].min_val - spans[0].max_val) - middle_size_sum;
			const f32 gap		= available / static_cast<f32>(count - 1);
			f32		  cursor	= spans[0].max_val + gap;

			for (size_t i = 1; i + 1 < count; ++i)
			{
				const f32 extent		  = math::max(spans[i].max_val - spans[i].min_val, 0.0f);
				deltas[spans[i].orig_idx] = cursor - spans[i].min_val;
				cursor += extent + gap;
			}
		}

		frame_vector_t<component_transform_t> previous = {};
		frame_vector_t<component_transform_t> next	   = {};
		previous.reserve(entities.size());
		next.reserve(entities.size());

		for (size_t i = 0; i < entities.size(); ++i)
		{
			const entity_id_t entity  = entities[i];
			const vec3f_t	  abs_pos = world.get_entity_pos_last_abs(entity);

			previous.push_back({
				.pos   = world.get_entity_pos_local(entity),
				.rot   = world.get_entity_rot_local(entity),
				.scale = world.get_entity_scale_local(entity),
			});

			vec3f_t new_abs_pos = abs_pos;
			set_axis_value(new_abs_pos, desc.axis, get_axis_value(abs_pos, desc.axis) + deltas[i]);

			component_transform_t updated = previous.back();
			updated.pos					  = world_pos_to_entity_local(world, entity, new_abs_pos);
			next.push_back(updated);
		}

		if (!commit_transform_batch(handle, world, {.data = entities.data(), .size = entities.size()}, {.data = previous.data(), .size = previous.size()}, {.data = next.data(), .size = next.size()}))
			return false;

		char  toast[64] = {};
		char* cur		= toast;
		char* end		= toast + sizeof(toast);

		char_util::append(cur, end, "Distributed ");
		char_util::append_u64(cur, end, entities.size());
		char_util::append(cur, end, " entities (");
		char_util::append(cur, end, get_axis_label(desc.axis));
		char_util::append(cur, end, ")");
		editor_world->get_input_controller().show_toast(toast);
		return true;
	}

	bool editor_commands_world_view_t::mirror_selection(editor_world_handle_t handle, const editor_mirror_desc_t& desc)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(handle);

		if (editor_world == nullptr || !editor_world->is_editor_control_enabled())
			return false;

		editor_world_edit_context_t& context = editor_world->get_edit_context();
		world_t&					 world	 = editor_world->get_world();

		if (context.get_edit_type() != editor_world_edit_type_e::full_control || desc.axis > 2)
			return false;

		editor_world->get_input_controller().deactivate();

		frame_vector_t<entity_id_t> entities = {};
		entities.resize(context.get_selected_entities().size);
		entities.resize(context.collect_selected_mutable_root_entities(world, {.data = entities.data(), .size = entities.size()}));

		if (entities.empty())
		{
			editor_world->get_input_controller().show_toast("Select at least 1 entity to mirror");
			return false;
		}

		world.update_world_transforms();

		f32 pivot_val = 0.0f;

		if (desc.pivot == editor_mirror_pivot_e::anchor)
		{
			const entity_id_t anchor = context.get_mutable_entity_anchor(world);
			const entity_id_t target = anchor != NULL_ENTITY_ID ? anchor : entities.back();
			pivot_val				 = get_axis_value(world.get_entity_pos_last_abs(target), desc.axis);
		}
		else if (desc.pivot == editor_mirror_pivot_e::selection_center)
		{
			f32 min_pos = get_axis_value(world.get_entity_pos_last_abs(entities[0]), desc.axis);
			f32 max_pos = min_pos;

			for (size_t i = 1; i < entities.size(); ++i)
			{
				const f32 val = get_axis_value(world.get_entity_pos_last_abs(entities[i]), desc.axis);
				min_pos		  = math::min(min_pos, val);
				max_pos		  = math::max(max_pos, val);
			}

			pivot_val = (min_pos + max_pos) * 0.5f;
		}

		frame_vector_t<entity_id_t> targets = {};

		if (desc.duplicate)
		{
			if (!editor_commands_entity_t::duplicate(handle, entities, targets) || targets.empty())
				return false;

			world.update_world_transforms();
		}
		else
		{
			targets.reserve(entities.size());

			for (entity_id_t entity : entities)
				targets.push_back(entity);
		}

		frame_vector_t<component_transform_t> previous = {};
		frame_vector_t<component_transform_t> next	   = {};
		previous.reserve(targets.size());
		next.reserve(targets.size());

		for (entity_id_t entity : targets)
		{
			previous.push_back({
				.pos   = world.get_entity_pos_local(entity),
				.rot   = world.get_entity_rot_local(entity),
				.scale = world.get_entity_scale_local(entity),
			});

			const vec3f_t abs_pos = world.get_entity_pos_last_abs(entity);
			const quat_t  abs_rot = world.get_entity_rot_last_abs(entity);
			vec3f_t		  new_pos = abs_pos;
			set_axis_value(new_pos, desc.axis, 2.0f * pivot_val - get_axis_value(abs_pos, desc.axis));

			const quat_t		  new_rot = desc.mirror_rotation ? mirror_quat_across_axis(abs_rot, desc.axis) : abs_rot;
			component_transform_t updated = previous.back();
			const entity_id_t	  parent  = world.get_entity_parent(entity);

			if (parent != NULL_ENTITY_ID)
			{
				const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
				updated.pos					 = world_t::abs_pos_to_local(new_pos, parent_matrix);
				updated.rot					 = world_t::abs_rot_to_local(new_rot, world.get_entity_rot_last_abs(parent));
			}
			else
			{
				updated.pos = new_pos;
				updated.rot = new_rot;
			}

			next.push_back(updated);
		}

		if (!commit_transform_batch(handle, world, {.data = targets.data(), .size = targets.size()}, {.data = previous.data(), .size = previous.size()}, {.data = next.data(), .size = next.size()}))
			return false;

		char  toast[64] = {};
		char* cur		= toast;
		char* end		= toast + sizeof(toast);

		char_util::append(cur, end, desc.duplicate ? "Mirror-duplicated " : "Mirrored ");
		char_util::append_u64(cur, end, targets.size());
		char_util::append(cur, end, " entities (");
		char_util::append(cur, end, get_axis_label(desc.axis));
		char_util::append(cur, end, ")");
		editor_world->get_input_controller().show_toast(toast);
		return true;
	}

	bool editor_commands_world_view_t::randomize_selection(editor_world_handle_t handle, const editor_randomize_desc_t& desc)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(handle);

		if (editor_world == nullptr || !editor_world->is_editor_control_enabled())
			return false;

		editor_world_edit_context_t& context = editor_world->get_edit_context();
		world_t&					 world	 = editor_world->get_world();

		if (context.get_edit_type() != editor_world_edit_type_e::full_control)
			return false;

		editor_world->get_input_controller().deactivate();

		frame_vector_t<entity_id_t> entities = {};
		entities.resize(context.get_selected_entities().size);
		entities.resize(context.collect_selected_mutable_root_entities(world, {.data = entities.data(), .size = entities.size()}));

		if (entities.empty())
		{
			editor_world->get_input_controller().show_toast("Select at least 1 entity to randomize");
			return false;
		}

		world.update_world_transforms();

		const vec3f_t scale_lo = vec3f_t::max(vec3f_t::min(desc.scale_min, desc.scale_max), {0.001f, 0.001f, 0.001f});
		const vec3f_t scale_hi = vec3f_t::max(vec3f_t::max(desc.scale_min, desc.scale_max), {0.001f, 0.001f, 0.001f});

		frame_vector_t<component_transform_t> previous = {};
		frame_vector_t<component_transform_t> next	   = {};
		previous.reserve(entities.size());
		next.reserve(entities.size());

		for (entity_id_t entity : entities)
		{
			const component_transform_t prev = {
				.pos   = world.get_entity_pos_local(entity),
				.rot   = world.get_entity_rot_local(entity),
				.scale = world.get_entity_scale_local(entity),
			};

			previous.push_back(prev);

			const entity_guid_t guid  = world.get_entity_guid(entity);
			u64					state = static_cast<u64>(guid) ^ (static_cast<u64>(desc.seed) * 0xD1B54A32D192ED03ull);

			const vec3f_t pos_delta = {
				random_signed(state) * desc.pos_range.x,
				random_signed(state) * desc.pos_range.y,
				random_signed(state) * desc.pos_range.z,
			};

			const f32 rot_x = random_signed(state) * desc.rot_range_degrees.x;
			const f32 rot_y = random_signed(state) * desc.rot_range_degrees.y;
			const f32 rot_z = random_signed(state) * desc.rot_range_degrees.z;

			vec3f_t scale_factor = vec3f_t::one;

			if (desc.uniform_scale)
			{
				const f32 factor = math::lerp(scale_lo.x, scale_hi.x, random_unit(state));
				scale_factor	 = {factor, factor, factor};
			}
			else
			{
				scale_factor = {
					math::lerp(scale_lo.x, scale_hi.x, random_unit(state)),
					math::lerp(scale_lo.y, scale_hi.y, random_unit(state)),
					math::lerp(scale_lo.z, scale_hi.z, random_unit(state)),
				};
			}

			component_transform_t updated = prev;
			updated.scale				  = prev.scale * scale_factor;

			const quat_t delta_rot = quat_t::from_euler(rot_x, rot_y, rot_z);

			if (desc.local_space)
			{
				updated.pos = prev.pos + pos_delta;
				updated.rot = (prev.rot * delta_rot).normalized();
			}
			else
			{
				const vec3f_t	  new_abs_pos = world.get_entity_pos_last_abs(entity) + pos_delta;
				const quat_t	  new_abs_rot = (delta_rot * world.get_entity_rot_last_abs(entity)).normalized();
				const entity_id_t parent	  = world.get_entity_parent(entity);

				if (parent != NULL_ENTITY_ID)
				{
					const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
					updated.pos					 = world_t::abs_pos_to_local(new_abs_pos, parent_matrix);
					updated.rot					 = world_t::abs_rot_to_local(new_abs_rot, world.get_entity_rot_last_abs(parent));
				}
				else
				{
					updated.pos = new_abs_pos;
					updated.rot = new_abs_rot;
				}
			}

			next.push_back(updated);
		}

		if (!commit_transform_batch(handle, world, {.data = entities.data(), .size = entities.size()}, {.data = previous.data(), .size = previous.size()}, {.data = next.data(), .size = next.size()}))
			return false;

		char  toast[64] = {};
		char* cur		= toast;
		char* end		= toast + sizeof(toast);

		char_util::append(cur, end, "Randomized ");
		char_util::append_u64(cur, end, entities.size());
		char_util::append(cur, end, " entities (seed ");
		char_util::append_u64(cur, end, desc.seed);
		char_util::append(cur, end, ")");
		editor_world->get_input_controller().show_toast(toast);
		return true;
	}
}
