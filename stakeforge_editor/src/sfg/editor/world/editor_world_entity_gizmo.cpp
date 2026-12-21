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

#include "editor/world/editor_world_entity_gizmo.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/commands/editor_command_component_edit.hpp"
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
	void editor_world_entity_gizmo_t::init(world_t& world, const editor_world_edit_context_t& context)
	{
		_world	 = &world;
		_context = &context;

		if (context.get_edit_type() == editor_world_edit_type_e::full_control)
		{
			_initial_absolute.reserve(256);
			_initial_parent_inverse.reserve(256);
			_initial_local_rotations.reserve(256);
			_initial_local_positions.reserve(256);
			_initial_local_scales.reserve(256);
			_entities.reserve(256);
		}
	}

	void editor_world_entity_gizmo_t::uninit()
	{
		clear_action();
		_world	 = nullptr;
		_context = nullptr;
	}

	editor_gizmo_callbacks_t editor_world_entity_gizmo_t::get_callbacks()
	{
		return {
			.get_target = [](void* user_data, editor_gizmo_target_t& target) { return static_cast<editor_world_entity_gizmo_t*>(user_data)->get_target(target); },
			.begin		= [](void* user_data) { return static_cast<editor_world_entity_gizmo_t*>(user_data)->begin(); },
			.update		= [](void* user_data, const mat4x3_t& delta) { static_cast<editor_world_entity_gizmo_t*>(user_data)->update(delta); },
			.commit		= [](void* user_data) { static_cast<editor_world_entity_gizmo_t*>(user_data)->commit(); },
			.cancel		= [](void* user_data) { static_cast<editor_world_entity_gizmo_t*>(user_data)->cancel(); },
			.user_data	= this,
		};
	}

	bool editor_world_entity_gizmo_t::get_target(editor_gizmo_target_t& target) const
	{
		const entity_id_t anchor = _context->get_mutable_entity_anchor(*_world);

		if (anchor == NULL_ENTITY_ID)
			return false;

		const ecs_component_table_t&		transform_table = _world->get_component_table(type_id_t<component_system_transform_t>::value);
		const component_system_transform_t& transform		= transform_table.get_as_const<component_system_transform_t>(anchor);
		vec3f_t								scale			= vec3f_t::one;
		mat4x3_t							matrix			= mat4x3_t::identity;

		_world->calculate_entity_abs_transform(anchor, target.position, target.rotation, scale, matrix);
		target.prev_position = transform.prev_abs_pos;
		target.prev_rotation = transform.prev_abs_rot;

		const span_t<const entity_id_t> selected = _context->get_selected_entities();

		if (_context->get_transform_pivot() == editor_transform_pivot_e::center && selected.size > 1)
		{
			frame_vector_t<entity_id_t> roots = {};
			roots.resize(selected.size);
			roots.resize(_context->collect_selected_mutable_root_entities(*_world, {.data = roots.data(), .size = roots.size()}));

			if (roots.size() > 1)
			{
				vec3f_t pos_sum		 = vec3f_t::zero;
				vec3f_t prev_pos_sum = vec3f_t::zero;

				for (const entity_id_t entity : roots)
				{
					vec3f_t	 entity_pos	   = vec3f_t::zero;
					quat_t	 entity_rot	   = quat_t::identity;
					vec3f_t	 entity_scale  = vec3f_t::one;
					mat4x3_t entity_matrix = mat4x3_t::identity;

					_world->calculate_entity_abs_transform(entity, entity_pos, entity_rot, entity_scale, entity_matrix);
					pos_sum += entity_pos;
					prev_pos_sum += transform_table.get_as_const<component_system_transform_t>(entity).prev_abs_pos;
				}

				const f32 inv_count	 = 1.0f / static_cast<f32>(roots.size());
				target.position		 = pos_sum * inv_count;
				target.prev_position = prev_pos_sum * inv_count;
			}
		}

		target.generation = _context->get_selection_generation();
		return true;
	}

	bool editor_world_entity_gizmo_t::begin()
	{
		world_t&						   world   = *_world;
		const editor_world_edit_context_t& context = *_context;

		_initial_absolute.resize(0);
		_initial_parent_inverse.resize(0);
		_initial_local_rotations.resize(0);
		_initial_local_positions.resize(0);
		_initial_local_scales.resize(0);
		_entities.resize(0);

		const span_t<const entity_id_t> selected = context.get_selected_entities();
		_entities.resize(selected.size);
		_entities.resize(context.collect_selected_mutable_root_entities(world, {.data = _entities.data(), .size = _entities.size()}));

		for (entity_id_t entity : _entities)
		{
			_initial_local_rotations.push_back(world.get_entity_rot_local(entity));
			_initial_local_positions.push_back(world.get_entity_pos_local(entity));
			_initial_local_scales.push_back(world.get_entity_scale_local(entity));
			_initial_absolute.push_back(world.calculate_entity_abs_matrix(entity));
			_initial_parent_inverse.push_back(world.calculate_entity_parent_abs_matrix(entity).inverse());
		}

		SFG_ASSERT(!_entities.empty());
		return true;
	}

	void editor_world_entity_gizmo_t::update(const mat4x3_t& delta)
	{
		world_t& world = *_world;

		for (size_t i = 0; i < _entities.size(); ++i)
		{
			vec3f_t position = vec3f_t::zero;
			quat_t	rotation = quat_t::identity;
			vec3f_t scale	 = vec3f_t::one;

			(_initial_parent_inverse[i] * delta * _initial_absolute[i]).decompose(position, rotation, scale);

			world.set_entity_pos_local(_entities[i], position);
			world.set_entity_rot_local(_entities[i], rotation);
			world.set_entity_scale_local(_entities[i], scale);
			world.mark_entity_teleported(_entities[i]);
		}

		world.update_world_transforms();
	}

	void editor_world_entity_gizmo_t::commit()
	{
		world_t& world = *_world;

		frame_vector_t<ostream_t> previous_streams = {};
		frame_vector_t<ostream_t> post_streams	   = {};
		previous_streams.reserve(_entities.size());
		post_streams.reserve(_entities.size());

		for (size_t i = 0; i < _entities.size(); ++i)
		{
			component_transform_t previous = {
				.pos   = _initial_local_positions[i],
				.rot   = _initial_local_rotations[i],
				.scale = _initial_local_scales[i],
			};

			ostream_t previous_stream = {};

			if (!reflection_registry_t::get().type_to_stream(type_id_t<component_transform_t>::value, &previous, nullptr, previous_stream))
			{
				SFG_ERR("failed to serialize previous gizmo transform for entity {0}", _entities[i]);
				cancel();
				return;
			}

			component_transform_t current = {
				.pos   = world.get_entity_pos_local(_entities[i]),
				.rot   = world.get_entity_rot_local(_entities[i]),
				.scale = world.get_entity_scale_local(_entities[i]),
			};

			ostream_t post_stream = {};

			if (!reflection_registry_t::get().type_to_stream(type_id_t<component_transform_t>::value, &current, nullptr, post_stream))
			{
				SFG_ERR("failed to serialize current gizmo transform for entity {0}", _entities[i]);
				cancel();
				return;
			}

			previous_streams.push_back(std::move(previous_stream));
			post_streams.push_back(std::move(post_stream));
		}

		if (!editor_command_component_edit_t::edit(_context->get_world(),
												   {.data = _entities.data(), .size = _entities.size()},
												   type_id_t<component_transform_t>::value,
												   {.data = previous_streams.data(), .size = previous_streams.size()},
												   {.data = post_streams.data(), .size = post_streams.size()}))
		{
			cancel();
			return;
		}

		editor_panel_world_t* const world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));

		if (world_panel != nullptr && world_panel->is_sequencer_open())
		{
			editor_widget_sequencer_t& seq = world_panel->get_sequencer();

			if (seq.has_active_sequence() && seq.is_auto_key_enabled() && seq.get_edit_world() == _context->get_world())
			{
				for (size_t i = 0; i < _entities.size(); ++i)
				{
					const entity_id_t entity	= _entities[i];
					const vec3f_t	  cur_pos	= world.get_entity_pos_local(entity);
					const quat_t	  cur_rot	= world.get_entity_rot_local(entity);
					const vec3f_t	  cur_scale = world.get_entity_scale_local(entity);

					const bool pos_changed	 = !cur_pos.equals(_initial_local_positions[i], 0.0001f);
					const bool rot_changed	 = math::abs(cur_rot.dot(_initial_local_rotations[i])) < 0.99999f;
					const bool scale_changed = !cur_scale.equals(_initial_local_scales[i], 0.0001f);

					if (pos_changed)
						seq.capture_base_transform_value(entity, sequence_track_kind_e::transform_pos, {_initial_local_positions[i].x, _initial_local_positions[i].y, _initial_local_positions[i].z, 0.0f});

					if (rot_changed)
						seq.capture_base_transform_value(entity, sequence_track_kind_e::transform_rot, {_initial_local_rotations[i].x, _initial_local_rotations[i].y, _initial_local_rotations[i].z, _initial_local_rotations[i].w});

					if (scale_changed)
						seq.capture_base_transform_value(entity, sequence_track_kind_e::transform_scale, {_initial_local_scales[i].x, _initial_local_scales[i].y, _initial_local_scales[i].z, 0.0f});

					if (pos_changed || rot_changed || scale_changed)
						seq.key_entity_transform(entity, pos_changed, rot_changed, scale_changed);
				}
			}
		}

		clear_action();
	}

	void editor_world_entity_gizmo_t::cancel()
	{
		world_t& world = *_world;

		for (size_t i = 0; i < _entities.size(); ++i)
		{
			world.set_entity_pos_local(_entities[i], _initial_local_positions[i]);
			world.set_entity_rot_local(_entities[i], _initial_local_rotations[i]);
			world.set_entity_scale_local(_entities[i], _initial_local_scales[i]);
			world.mark_entity_teleported(_entities[i]);
		}

		world.update_world_transforms();
		clear_action();
	}

	void editor_world_entity_gizmo_t::clear_action()
	{
		_initial_absolute.resize(0);
		_initial_parent_inverse.resize(0);
		_initial_local_rotations.resize(0);
		_initial_local_positions.resize(0);
		_initial_local_scales.resize(0);
		_entities.resize(0);
	}
}
