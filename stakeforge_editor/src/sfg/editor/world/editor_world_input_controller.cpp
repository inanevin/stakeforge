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

#include "editor/world/editor_world_input_controller.hpp"
#include "editor/world/editor_world_util.hpp"
#include "editor/assets/editor_asset_spawn.hpp"
#include "editor/commands/editor_commands_entity.hpp"
#include "editor/commands/editor_commands_world_view.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/data/char_util.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <cmath>

namespace sfg
{
	editor_world_input_controller_t* editor_world_input_controller_t::s_active_camera_controller = nullptr;
	editor_world_input_controller_t* editor_world_input_controller_t::s_active_drag_controller	 = nullptr;
	window_runtime_t*				 editor_world_input_controller_t::s_event_runtime			 = nullptr;

#define EDITOR_WORLD_INPUT_CAMERA_BOOST_MULTIPLIER	8.0f
#define EDITOR_WORLD_INPUT_CAMERA_SPEED_WHEEL_SCALE 1.15f
#define EDITOR_WORLD_INPUT_RAW_WHEEL_DELTA			120.0f
#define EDITOR_WORLD_INPUT_BOX_SELECT_THRESHOLD_PX	4.0f

	void editor_world_input_controller_t::init(editor_world_t& world, editor_world_handle_t handle)
	{
		_world	= &world;
		_handle = handle;
	}

	void editor_world_input_controller_t::uninit()
	{
		deactivate();

		_drag_callbacks		   = {};
		_toast_fn			   = nullptr;
		_toast_user_data	   = nullptr;
		_world				   = nullptr;
		_handle				   = {};
		_visibility_generation = 0;
		_camera_speed_dirty	   = false;
	}

	void editor_world_input_controller_t::deactivate()
	{
		cancel_box_select();

		if (_world != nullptr)
			_world->get_blockout_tool().cancel_active();

		cancel_pointer_drag();
		cancel_gizmo_action();
		cancel_component_handle_action();
		end_camera_control();

		if (_world != nullptr)
			_world->clear_surface_probe();
	}

	void editor_world_input_controller_t::tick(const vec2f_t& relative_position, bool hovered)
	{
		if (_world->is_placing() && _world->is_editor_control_enabled())
		{
			if (hovered && !_camera_control)
			{
				if (_world->is_placing_assets())
					_world->set_surface_probe(relative_position, true);
				else if (!_world->get_placement_controller().has_asset())
					_world->get_blockout_tool().update_hover(relative_position);
			}

			return;
		}

		if (!_pointer_drag_active && !_gizmo_press_consumed && !_component_handle_press_consumed && !_box_select_active && hovered)
		{
			_world->update_gizmo_hover(relative_position);

			if (_world->is_gizmo_hovered())
				_world->clear_component_handle_hover();
			else
				_world->update_component_handle_hover(relative_position);
		}
	}

	void editor_world_input_controller_t::pointer_press(const vec2f_t& relative_position, editor_world_input_pointer_button_e button)
	{
		if (!_world->is_editor_control_enabled())
			return;

		SFG_ASSERT(s_event_runtime != nullptr);

		if (_camera_control)
			return;

		if (button == editor_world_input_pointer_button_e::right)
		{
			cancel_box_select();

			if (_pointer_drag_active)
				_world->get_blockout_tool().cancel_active();

			cancel_pointer_drag();
			cancel_component_handle_action();
			begin_camera_control(*s_event_runtime, false);
			return;
		}

		if (_world->is_placing_assets())
		{
			_world->repeat_asset_drop(relative_position);
			return;
		}

		const bool shift_pressed = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (shift_pressed && !_world->is_placing())
		{
			cancel_box_select();
			cancel_component_handle_action();
			begin_camera_control(*s_event_runtime, true);
			return;
		}

		if (_drag_callbacks.begin != nullptr)
		{
			_pointer_drag_active = _drag_callbacks.begin(relative_position, _drag_callbacks.user_data);

			if (_pointer_drag_active)
			{
				_pointer_drag_runtime	 = s_event_runtime;
				s_active_drag_controller = this;
			}

			return;
		}

		const bool alt_pressed = process_t::is_key_down(input_code_e::key_lalt) || process_t::is_key_down(input_code_e::key_ralt);

		if (alt_pressed && !_world->has_custom_gizmo() && _world->get_edit_context().get_edit_type() == editor_world_edit_type_e::full_control)
		{
			_world->update_gizmo_hover(relative_position);

			if (_world->is_gizmo_hovered())
			{
				const span_t<const entity_id_t> selected = _world->get_edit_context().get_selected_entities();

				if (selected.size != 0)
				{
					frame_vector_t<entity_id_t> entities = {};
					entities.resize(selected.size);
					entities.resize(_world->get_edit_context().collect_selected_mutable_root_entities(_world->get_world(), {.data = entities.data(), .size = entities.size()}));

					if (!entities.empty())
					{
						frame_vector_t<entity_id_t> duplicates = {};

						if (editor_commands_entity_t::duplicate(_handle, entities, duplicates))
							_world->update_world_transforms();
					}
				}
			}
		}

		_gizmo_press_consumed = _world->begin_gizmo_action(relative_position);

		if (!_gizmo_press_consumed)
			_component_handle_press_consumed = _world->begin_component_handle_action(relative_position);

		if (!_gizmo_press_consumed && !_component_handle_press_consumed && _world->get_edit_context().get_edit_type() == editor_world_edit_type_e::full_control)
		{
			_box_select_start	= {math::clamp(relative_position.x, 0.0f, 1.0f), math::clamp(relative_position.y, 0.0f, 1.0f)};
			_box_select_current = _box_select_start;
			_box_select_pending = true;
			_box_select_active	= false;
		}
	}

	void editor_world_input_controller_t::pointer_release(const vec2f_t& relative_position, editor_world_input_pointer_button_e button, bool hovered)
	{
		if (!_world->is_editor_control_enabled())
			return;

		if (button == editor_world_input_pointer_button_e::right)
		{
			if (!_camera_pan_control)
				end_camera_control();

			return;
		}

		if (_pointer_drag_active)
		{
			cancel_pointer_drag();
			return;
		}

		if (_camera_pan_control)
		{
			end_camera_control();
			return;
		}

		if (_camera_control)
			return;

		if (_gizmo_press_consumed)
		{
			_world->update_gizmo_action(relative_position);
			_world->end_gizmo_action();
			_world->update_gizmo_hover(relative_position);
			_gizmo_press_consumed = false;
			return;
		}

		if (_component_handle_press_consumed)
		{
			_world->update_component_handle_action(relative_position);
			_world->end_component_handle_action();
			_world->update_component_handle_hover(relative_position);
			_component_handle_press_consumed = false;
			return;
		}

		if (_box_select_active)
		{
			const bool	  incremental_selection = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
			const vec2f_t start					= _box_select_start;
			const vec2f_t end					= {math::clamp(relative_position.x, 0.0f, 1.0f), math::clamp(relative_position.y, 0.0f, 1.0f)};

			cancel_box_select();
			_world->request_box_pick(start, end, incremental_selection);
			return;
		}

		const bool was_box_pending = _box_select_pending;
		cancel_box_select();

		if (was_box_pending && hovered)
		{
			const bool incremental_selection = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

			_world->request_entity_pick(relative_position, incremental_selection);
		}
	}

	void editor_world_input_controller_t::pointer_hover_move(const vec2f_t& relative_position)
	{
		if (_world->is_placing())
			return;

		if (!_pointer_drag_active && !_gizmo_press_consumed && !_component_handle_press_consumed && !_box_select_active)
		{
			_world->update_gizmo_hover(relative_position);

			if (_world->is_gizmo_hovered())
				_world->clear_component_handle_hover();
			else
				_world->update_component_handle_hover(relative_position);
		}
	}

	void editor_world_input_controller_t::pointer_hover_exit()
	{
		if (_world->is_placing())
		{
			_world->clear_surface_probe();
			_world->get_blockout_tool().clear_hover();
		}

		_world->clear_gizmo_hover();
		_world->clear_component_handle_hover();
	}

	void editor_world_input_controller_t::pointer_drag(const vec2f_t& relative_position)
	{
		if (_pointer_drag_active)
		{
			_drag_callbacks.update(relative_position, _drag_callbacks.user_data);
			return;
		}

		if (_gizmo_press_consumed)
		{
			_world->update_gizmo_action(relative_position);
			return;
		}

		if (_component_handle_press_consumed)
		{
			_world->update_component_handle_action(relative_position);
			return;
		}

		if (_box_select_pending)
		{
			_box_select_current = {math::clamp(relative_position.x, 0.0f, 1.0f), math::clamp(relative_position.y, 0.0f, 1.0f)};

			if (!_box_select_active)
			{
				const vec2u16_t res = _world->get_render_resolution();

				const vec2f_t delta_px = {
					(_box_select_current.x - _box_select_start.x) * static_cast<f32>(res.x),
					(_box_select_current.y - _box_select_start.y) * static_cast<f32>(res.y),
				};

				if (delta_px.magnitude_sqr() >= EDITOR_WORLD_INPUT_BOX_SELECT_THRESHOLD_PX * EDITOR_WORLD_INPUT_BOX_SELECT_THRESHOLD_PX)
				{
					_box_select_active = true;
					_world->clear_gizmo_hover();
					_world->clear_component_handle_hover();
				}
			}
		}
	}

	void editor_world_input_controller_t::cancel_pointer_drag()
	{
		if (!_pointer_drag_active)
			return;

		_pointer_drag_active	 = false;
		_pointer_drag_runtime	 = nullptr;
		s_active_drag_controller = nullptr;
		_drag_callbacks.end(_drag_callbacks.user_data);
	}

	void editor_world_input_controller_t::cancel_box_select()
	{
		_box_select_start	= vec2f_t::zero;
		_box_select_current = vec2f_t::zero;
		_box_select_pending = false;
		_box_select_active	= false;
	}

	void editor_world_input_controller_t::focus_lost()
	{
		deactivate();
	}

	bool editor_world_input_controller_t::key_press(u16 key)
	{
		if (!_world->is_editor_control_enabled())
			return false;

		if (key == static_cast<u16>(input_code_e::key_escape) && _world->is_placing_assets())
		{
			_world->end_asset_placement();
			return true;
		}

		if (_world->get_edit_context().get_edit_type() == editor_world_edit_type_e::full_control && _world->get_blockout_tool().key_press(key))
			return true;

		if (key == static_cast<u16>(input_code_e::key_escape))
		{
			cancel_box_select();
			cancel_pointer_drag();

			if (_gizmo_press_consumed)
				cancel_gizmo_action();

			if (_component_handle_press_consumed)
				cancel_component_handle_action();

			return true;
		}

		const bool ctrl_pressed = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		const bool shift_pressed = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (ctrl_pressed && !shift_pressed && key == static_cast<u16>(input_code_e::key_g))
		{
			_world->align_camera_to_selection();
			return true;
		}

		if (!ctrl_pressed && !shift_pressed && key == static_cast<u16>(input_code_e::key_g) && _world->get_edit_context().get_edit_type() != editor_world_edit_type_e::view_only)
		{
			editor_world_edit_context_t& context   = _world->get_edit_context();
			const bool					 game_view = !context.is_game_view_enabled();

			cancel_gizmo_action();
			cancel_component_handle_action();
			context.set_game_view_enabled(game_view);
			show_toast(game_view ? "Game View: ON" : "Game View: OFF");
			return true;
		}

		if (ctrl_pressed && !shift_pressed && key == static_cast<u16>(input_code_e::key_f))
		{
			editor_commands_world_view_t::snap_selection_to_camera(_handle);
			return true;
		}

		if (key == static_cast<u16>(input_code_e::key_r) && !ctrl_pressed && _world->get_camera_type() == editor_world_camera_type_e::orbit)
		{
			pass_camera_input({.reset_target = true});
			return true;
		}

		const bool is_delete = key == static_cast<u16>(input_code_e::key_delete) || (!ctrl_pressed && key == static_cast<u16>(input_code_e::key_x));

		if (is_delete || (key == static_cast<u16>(input_code_e::key_d) && ctrl_pressed))
		{
			cancel_gizmo_action();
			cancel_component_handle_action();

			const span_t<const entity_id_t> selected = _world->get_edit_context().get_selected_entities();

			if (selected.size == 0)
				return true;

			frame_vector_t<entity_id_t> entities = {};

			entities.resize(selected.size);
			entities.resize(_world->get_edit_context().collect_selected_mutable_root_entities(_world->get_world(), {.data = entities.data(), .size = entities.size()}));

			if (is_delete)
				editor_commands_entity_t::destroy(_handle, entities);
			else
			{
				frame_vector_t<entity_id_t> duplicates = {};

				editor_commands_entity_t::duplicate(_handle, entities, duplicates);
			}

			return true;
		}

		if (key == static_cast<u16>(input_code_e::key_f) && !ctrl_pressed)
		{
			focus_selection();
			return true;
		}

		editor_world_edit_context_t& context = _world->get_edit_context();

		if (key == static_cast<u16>(input_code_e::key_alpha1))
		{
			cancel_gizmo_action();
			context.set_transform_control_type(editor_transform_control_type_e::move);
		}
		else if (key == static_cast<u16>(input_code_e::key_alpha2))
		{
			cancel_gizmo_action();
			context.set_transform_control_type(editor_transform_control_type_e::rotate);
		}
		else if (key == static_cast<u16>(input_code_e::key_alpha3) && _world->is_gizmo_scale_allowed())
		{
			cancel_gizmo_action();
			context.set_transform_control_type(editor_transform_control_type_e::scale);
		}
		else if (key == static_cast<u16>(input_code_e::key_alpha4))
		{
			cancel_gizmo_action();
			context.set_transform_locality(context.get_transform_locality() == editor_transform_locality_e::world ? editor_transform_locality_e::local : editor_transform_locality_e::world);
		}
		else if (key == static_cast<u16>(input_code_e::key_alpha5))
		{
			context.set_transform_snapping(context.get_transform_snapping() == editor_transform_snapping_e::default_ ? editor_transform_snapping_e::none : editor_transform_snapping_e::default_);

			editor_settings_t& settings								   = editor_settings_t::get();
			settings.configurable.world_view_settings.snapping_enabled = context.get_transform_snapping() == editor_transform_snapping_e::default_;

			if (!settings.save())
				SFG_ERR("failed to save world view settings");
		}
		else if (key == static_cast<u16>(input_code_e::key_alpha6) && context.get_edit_type() == editor_world_edit_type_e::full_control)
		{
			cancel_gizmo_action();
			context.set_transform_pivot(context.get_transform_pivot() == editor_transform_pivot_e::center ? editor_transform_pivot_e::anchor : editor_transform_pivot_e::center);
		}
		else
			return false;

		return true;
	}

	void editor_world_input_controller_t::wheel(f32 delta)
	{
		if (delta == 0.0f || !_world->is_editor_control_enabled())
			return;

		if (is_camera_move_input_active())
		{
			editor_settings_t& settings = editor_settings_t::get();
			const f32		   factor	= std::pow(EDITOR_WORLD_INPUT_CAMERA_SPEED_WHEEL_SCALE, delta);
			const f32		   speed	= math::clamp(settings.configurable.world_view_settings.camera_speed * factor, editor_world_view_settings_t::CAMERA_SPEED_MIN, editor_world_view_settings_t::CAMERA_SPEED_MAX);

			settings.configurable.world_view_settings.camera_speed = speed;
			_camera_speed_dirty									   = true;

			char  toast[48] = {};
			char* cur		= toast;
			char* end		= toast + sizeof(toast);

			char_util::append(cur, end, "Camera Speed: ");
			char_util::append_double(cur, end, speed, speed < 1.0f ? 2 : 1);
			show_toast(toast);
			return;
		}

		pass_camera_input({.wheel_delta = delta});
	}

	void editor_world_input_controller_t::toggle_entity_enabled(entity_id_t entity, bool recurse_children)
	{
		world_t&					 world	 = _world->get_world();
		editor_world_edit_context_t& context = _world->get_edit_context();

		if (world.get_component_table<component_prefab_reference_t>().has(entity))
			return;

		editor_property_edit_t edit{.kind = editor_property_kind_e::enabled, .entities = {.data = &entity, .size = 1}, .begin = true};
		context.notify_property_edit(edit);
		world.set_entity_enabled(entity, !world.is_entity_enabled(entity), recurse_children);
		edit.begin = false;
		context.notify_property_edit(edit);

		++_visibility_generation;
	}

	void editor_world_input_controller_t::toggle_folder_enabled(editor_world_folder_handle_t folder)
	{
		editor_world_edit_context_t& context = _world->get_edit_context();
		world_t&					 world	 = _world->get_world();

		SFG_ASSERT(context.is_folder_valid(folder));

		const auto& links			= world.get_component_table<component_prefab_reference_t>();
		const bool	target_disabled = !context.get_folder(folder).disabled;
		const bool	target_enabled	= !target_disabled;

		frame_vector_t<editor_world_folder_handle_t> folder_handles = {};
		context.collect_folder_tree(folder, folder_handles);

		for (editor_world_folder_handle_t folder_handle : folder_handles)
		{
			context.set_folder_disabled(folder_handle, target_disabled);

			for (entity_guid_t guid : context.get_folder(folder_handle).entity_guids)
			{
				const entity_id_t entity = world.find_by_guid(guid);

				if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
					continue;

				if (links.has(entity))
					continue;

				world.set_entity_enabled(entity, target_enabled, true);
			}
		}

		++_visibility_generation;
	}

	void editor_world_input_controller_t::toggle_entity_locked(entity_id_t entity, bool recurse_children)
	{
		world_t&					 world	 = _world->get_world();
		editor_world_edit_context_t& context = _world->get_edit_context();

		if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
			return;

		const bool					 target_locked	 = !context.is_entity_locked(world.get_entity_guid(entity));
		const ecs_component_table_t& hierarchy_table = world.get_component_table(type_id_t<component_hierarchy_t>::value);
		frame_vector_t<entity_id_t>	 pending		 = {};

		pending.reserve(16);
		pending.push_back(entity);

		while (!pending.empty())
		{
			const entity_id_t current = pending.back();
			pending.pop_back();

			if (!world.is_alive(current))
				continue;

			context.set_entity_locked(world.get_entity_guid(current), target_locked);

			if (!recurse_children)
				continue;

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID; child = hierarchy_table.get_as_const<component_hierarchy_t>(child).next_sibling)
				pending.push_back(child);
		}

		if (target_locked)
		{
			const span_t<const entity_id_t> selected = context.get_selected_entities();

			if (selected.size != 0)
			{
				frame_vector_t<entity_id_t> remaining = {};
				remaining.reserve(selected.size);

				for (size_t i = 0; i < selected.size; ++i)
				{
					if (!context.is_entity_locked(world, selected.data[i]))
						remaining.push_back(selected.data[i]);
				}

				if (remaining.size() != selected.size)
				{
					cancel_gizmo_action();
					cancel_component_handle_action();
					const entity_id_t anchor = !remaining.empty() && !context.is_entity_locked(world, context.get_entity_anchor()) ? context.get_entity_anchor() : (remaining.empty() ? NULL_ENTITY_ID : remaining.back());
					context.apply_entity_selection({.data = remaining.data(), .size = remaining.size()}, anchor);
				}
			}
		}

		++_visibility_generation;
	}

	void editor_world_input_controller_t::toggle_folder_locked(editor_world_folder_handle_t folder)
	{
		editor_world_edit_context_t& context = _world->get_edit_context();
		world_t&					 world	 = _world->get_world();

		SFG_ASSERT(context.is_folder_valid(folder));

		const bool									 target_locked	 = !context.get_folder(folder).locked;
		const ecs_component_table_t&				 hierarchy_table = world.get_component_table(type_id_t<component_hierarchy_t>::value);
		frame_vector_t<editor_world_folder_handle_t> folder_handles	 = {};
		frame_vector_t<entity_id_t>					 pending		 = {};

		context.collect_folder_tree(folder, folder_handles);
		pending.reserve(32);

		for (editor_world_folder_handle_t folder_handle : folder_handles)
		{
			context.set_folder_locked(folder_handle, target_locked);

			for (entity_guid_t guid : context.get_folder(folder_handle).entity_guids)
			{
				const entity_id_t entity = world.find_by_guid(guid);

				if (entity != NULL_ENTITY_ID && world.is_alive(entity))
					pending.push_back(entity);
			}
		}

		while (!pending.empty())
		{
			const entity_id_t current = pending.back();
			pending.pop_back();

			if (!world.is_alive(current))
				continue;

			context.set_entity_locked(world.get_entity_guid(current), target_locked);

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID; child = hierarchy_table.get_as_const<component_hierarchy_t>(child).next_sibling)
				pending.push_back(child);
		}

		if (target_locked)
		{
			const span_t<const entity_id_t> selected = context.get_selected_entities();

			if (selected.size != 0)
			{
				frame_vector_t<entity_id_t> remaining = {};
				remaining.reserve(selected.size);

				for (size_t i = 0; i < selected.size; ++i)
				{
					if (!context.is_entity_locked(world, selected.data[i]))
						remaining.push_back(selected.data[i]);
				}

				if (remaining.size() != selected.size)
				{
					cancel_gizmo_action();
					cancel_component_handle_action();
					const entity_id_t anchor = !remaining.empty() && !context.is_entity_locked(world, context.get_entity_anchor()) ? context.get_entity_anchor() : (remaining.empty() ? NULL_ENTITY_ID : remaining.back());
					context.apply_entity_selection({.data = remaining.data(), .size = remaining.size()}, anchor);
				}
			}
		}

		++_visibility_generation;
	}

	void editor_world_input_controller_t::payload_hover(const editor_payload_t& payload, const vec2f_t& relative_position)
	{
		if (payload.type != editor_payload_type_e::asset && payload.type != editor_payload_type_e::asset_multi)
		{
			_world->clear_surface_probe();
			return;
		}

		const bool material = editor_asset_spawn_t::is_material_payload(payload);
		sid_t	   guid		= NULL_SID;

		if (!material && payload.user_ptr != nullptr)
		{
			if (payload.type == editor_payload_type_e::asset)
				guid = *static_cast<const sid_t*>(payload.user_ptr);
			else
			{
				const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(payload.user_ptr);

				if (!guids.empty())
					guid = guids.front();
			}
		}

		if (_world->is_placing_assets())
			_world->end_asset_placement();

		_world->get_blockout_tool().clear_hover();
		_world->get_placement_controller().preview_asset(guid);
		_world->set_surface_probe(relative_position, true, material);
	}

	void editor_world_input_controller_t::payload_hover_end()
	{
		if (!_world->is_placing_assets())
			_world->get_placement_controller().preview_asset(NULL_SID);

		_world->clear_surface_probe();
	}

	bool editor_world_input_controller_t::payload_drop(const editor_payload_t& payload, const vec2f_t& relative_position)
	{
		if (payload.type != editor_payload_type_e::asset && payload.type != editor_payload_type_e::asset_multi)
			return false;

		return _world->request_asset_drop(payload, relative_position);
	}

	bool editor_world_input_controller_t::placement_event(const window_event_t& ev)
	{
		if (_camera_control || !_world->is_editor_control_enabled() || !_world->is_placing())
			return false;

		const bool							 drawing   = _world->get_blockout_tool().is_drawing_active();
		editor_world_placement_controller_t& placement = _world->get_placement_controller();

		if (ev.type == window_event_type_e::key && ev.sub_type == window_event_sub_type_e::press)
		{
			if (ev.button == static_cast<u16>(input_code_e::key_escape))
			{
				if (placement.has_asset() && editor_payload_controller_t::get().is_payload_active())
				{
					editor_payload_controller_t::get().cancel_payload();
					_world->end_asset_placement();
					return true;
				}

				return key_press(ev.button);
			}

			if (ev.button != static_cast<u16>(input_code_e::key_r) || process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl))
				return false;

			if (!drawing)
				placement.toggle_alignment();

			return true;
		}

		if (!process_t::is_key_down(input_code_e::key_lalt) && !process_t::is_key_down(input_code_e::key_ralt))
			return false;

		if (ev.type == window_event_type_e::wheel)
		{
			const f32 delta = ev.flags.is_set(static_cast<u8>(window_event_flags_e::high_freq)) ? static_cast<f32>(ev.value.y) / EDITOR_WORLD_INPUT_RAW_WHEEL_DELTA : static_cast<f32>(ev.value.y);

			if (!drawing)
				placement.rotate(delta, _world->get_edit_context());

			return true;
		}

		if (ev.type == window_event_type_e::mouse && ev.button == static_cast<u16>(input_code_e::mouse_middle) && ev.sub_type == window_event_sub_type_e::press)
		{
			if (!drawing)
				placement.reset_angle();

			return true;
		}

		return false;
	}

	bool editor_world_input_controller_t::on_window_event(window_runtime_t& runtime, const window_event_t& ev)
	{
		s_event_runtime = &runtime;

		if (ev.type == window_event_type_e::focus && ev.sub_type == window_event_sub_type_e::release)
		{
			if (s_active_drag_controller != nullptr && s_active_drag_controller->_pointer_drag_runtime == &runtime)
				s_active_drag_controller->deactivate();

			reset_camera_input(runtime);
			return false;
		}

		editor_world_input_controller_t* const active = s_active_camera_controller;

		if (active == nullptr || active->_camera_runtime != &runtime || !active->_camera_control)
			return false;

		if (ev.type == window_event_type_e::delta)
		{
			if (active->_camera_pan_control)
			{
				const bool shift_pressed = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

				if (!shift_pressed)
					return true;
			}

			active->pass_camera_input({.mouse_delta = {static_cast<f32>(ev.value.x), static_cast<f32>(ev.value.y)}, .pan = active->_camera_pan_control});
			return true;
		}

		if (ev.type == window_event_type_e::wheel)
		{
			const f32 delta = ev.flags.is_set(static_cast<u8>(window_event_flags_e::high_freq)) ? static_cast<f32>(ev.value.y) / EDITOR_WORLD_INPUT_RAW_WHEEL_DELTA : static_cast<f32>(ev.value.y);
			active->wheel(delta);
			return true;
		}

		if (ev.type == window_event_type_e::key)
			return active->pass_camera_key(ev);

		return false;
	}

	void editor_world_input_controller_t::reset_camera_input(window_runtime_t& runtime)
	{
		if (s_active_camera_controller != nullptr && s_active_camera_controller->_camera_runtime == &runtime)
			s_active_camera_controller->end_camera_control();
	}

	void editor_world_input_controller_t::begin_camera_control(window_runtime_t& runtime, bool pan)
	{
		if (!_world->is_editor_control_enabled())
			return;

		if (s_active_camera_controller != nullptr && s_active_camera_controller != this)
			s_active_camera_controller->end_camera_control();

		editor_surface_controller_t::get().begin_editor_camera_cursor_capture(runtime);
		_camera_runtime			   = &runtime;
		_camera_control			   = true;
		_camera_pan_control		   = pan;
		s_active_camera_controller = this;

		pass_camera_input({.reset = true});
	}

	void editor_world_input_controller_t::end_camera_control()
	{
		if (!_camera_control)
			return;

		editor_surface_controller_t::get().end_editor_camera_cursor_capture(*_camera_runtime);
		pass_camera_input({.reset = true});

		_camera_runtime		= nullptr;
		_camera_control		= false;
		_camera_pan_control = false;

		if (s_active_camera_controller == this)
			s_active_camera_controller = nullptr;

		if (_camera_speed_dirty)
		{
			_camera_speed_dirty = false;

			if (!editor_settings_t::get().save())
				SFG_ERR("failed to save world view settings");
		}
	}

	void editor_world_input_controller_t::pass_camera_input(const editor_world_camera_input_t& input)
	{
		_world->pass_camera_input(input);
	}

	bool editor_world_input_controller_t::pass_camera_key(const window_event_t& ev)
	{
		if (ev.sub_type != window_event_sub_type_e::press && ev.sub_type != window_event_sub_type_e::release)
			return false;

		const bool ctrl_pressed	 = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
		const bool shift_pressed = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (ctrl_pressed && !shift_pressed && (ev.button == static_cast<u16>(input_code_e::key_g) || ev.button == static_cast<u16>(input_code_e::key_f)))
		{
			if (ev.sub_type == window_event_sub_type_e::press)
				key_press(ev.button);

			return true;
		}

		if (ev.button == static_cast<u16>(input_code_e::key_r) && _world->get_camera_type() == editor_world_camera_type_e::orbit)
		{
			if (ev.sub_type == window_event_sub_type_e::press)
				key_press(ev.button);

			return true;
		}

		const f32					sign  = ev.sub_type == window_event_sub_type_e::press ? 1.0f : -1.0f;
		editor_world_camera_input_t input = {};

		if (ev.button == static_cast<u16>(input_code_e::key_w))
			input.direction_delta.z = sign;
		else if (ev.button == static_cast<u16>(input_code_e::key_s))
			input.direction_delta.z = -sign;
		else if (ev.button == static_cast<u16>(input_code_e::key_d))
			input.direction_delta.x = sign;
		else if (ev.button == static_cast<u16>(input_code_e::key_a))
			input.direction_delta.x = -sign;
		else if (ev.button == static_cast<u16>(input_code_e::key_e))
			input.direction_delta.y = sign;
		else if (ev.button == static_cast<u16>(input_code_e::key_q))
			input.direction_delta.y = -sign;
		else if (ev.button == static_cast<u16>(input_code_e::key_lshift) || ev.button == static_cast<u16>(input_code_e::key_rshift))
		{
			input.set_move_speed_multiplier = true;
			input.move_speed_multiplier		= ev.sub_type == window_event_sub_type_e::press ? EDITOR_WORLD_INPUT_CAMERA_BOOST_MULTIPLIER : 1.0f;
		}
		else
			return false;

		pass_camera_input(input);
		return true;
	}

	void editor_world_input_controller_t::cancel_gizmo_action()
	{
		_world->cancel_gizmo_action();
		_world->clear_gizmo_hover();

		_gizmo_press_consumed = false;
	}

	void editor_world_input_controller_t::cancel_component_handle_action()
	{
		_world->cancel_component_handle_action();
		_world->clear_component_handle_hover();

		_component_handle_press_consumed = false;
	}

	void editor_world_input_controller_t::focus_selection()
	{
		const aabb_t bounds = editor_world_util_t::get_focus_bounds(_world->get_world(), _world->get_edit_context().get_selected_entities());
		_world->fit_camera_to_bounds(bounds, false);
	}

	bool editor_world_input_controller_t::is_camera_move_input_active() const
	{
		if (!_camera_control || _camera_pan_control || _world->get_camera_type() != editor_world_camera_type_e::fly)
			return false;

		return process_t::is_key_down(input_code_e::key_w) || process_t::is_key_down(input_code_e::key_a) || process_t::is_key_down(input_code_e::key_s) || process_t::is_key_down(input_code_e::key_d) || process_t::is_key_down(input_code_e::key_q) ||
			   process_t::is_key_down(input_code_e::key_e);
	}

	void editor_world_input_controller_t::show_toast(const char* text, f32 hold_seconds) const
	{
		if (_toast_fn != nullptr)
			_toast_fn(text, hold_seconds, _toast_user_data);
	}
}
