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
#include "editor/ui/widgets/outliner/editor_widget_outliner.hpp"
#include "editor/commands/editor_command_entity_util.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/world/editor_world_util.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/assets/editor_asset_spawn.hpp"
#include "editor/ui/widgets/outliner/editor_widget_outliner_internal.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_entity_create_menu.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/commands/editor_command_primitive_spawn.hpp"
#include "editor/commands/editor_command_prefab_spawn.hpp"
#include "editor/commands/editor_commands_component.hpp"
#include "editor/commands/editor_commands_entity.hpp"
#include "editor/commands/editor_commands_entity_info.hpp"
#include "editor/commands/editor_commands_world_edit_context.hpp"

#include <sfg/core/data/string_util.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

namespace sfg
{
	void editor_widget_outliner_t::on_search_changed(void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		panel._search_str_lower			= panel._search_str;
		string_util::to_lower(panel._search_str_lower);
		panel.refresh_entities();
	}

	void editor_widget_outliner_t::on_empty_action_menu_command(u16 command, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);

		if (editor_entity_create_menu_t::execute(command, panel._edit_world))
			panel.refresh_entities();
	}

	void editor_widget_outliner_t::on_entity_action_menu_command(u16 command, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);

		if (panel.is_create_enabled() && editor_entity_create_menu_t::execute(command, panel._edit_world, panel._action_menu_entity))
		{
			panel.refresh_entities();
			return;
		}

		if (command == entity_action_menu_rename)
		{
			editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*panel._ui);
			menu->close_action_menu();
			panel.open_entity_rename_popup(panel._action_menu_entity);
		}
		else if (command == entity_action_menu_duplicate)
			panel.duplicate_selected_entities();
		else if (command == entity_action_menu_delete)
			panel.destroy_selected_items();
	}

	void editor_widget_outliner_t::on_folder_action_menu_command(u16 command, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);

		if (editor_entity_create_menu_t::execute(command, panel._edit_world, NULL_ENTITY_ID, panel._action_menu_folder))
		{
			panel.refresh_entities();
			return;
		}

		if (command == entity_action_menu_rename_folder)
		{
			editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*panel._ui);
			menu->close_action_menu();
			panel.open_folder_rename_popup(panel._action_menu_folder);
		}
		else if (command == entity_action_menu_change_folder_color)
		{
			editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*panel._ui);
			menu->close_action_menu();
			const vec2f_t pos = panel._ui->get_input().get_mouse_position();
			panel.open_folder_color_popup(pos, panel._action_menu_folder);
		}
		else if (command == entity_action_menu_unassign_folder)
			panel.unassign_selected_folders();
		else if (command == entity_action_menu_delete_folder)
			panel.destroy_selected_items();
	}

	void editor_widget_outliner_t::on_entity_rename_popup_submitted(const char* value, void* user_data)
	{
		editor_widget_outliner_t& panel	 = *static_cast<editor_widget_outliner_t*>(user_data);
		const entity_id_t		  entity = panel._edit_entity;
		panel._edit_entity				 = NULL_ENTITY_ID;

		if (entity == NULL_ENTITY_ID || panel._edit_world.is_null())
			return;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(panel._edit_world);
		world_t&		world		 = editor_world->get_world();

		if (!world.is_alive(entity) || !editor_world->get_edit_context().is_entity_mutation_allowed(world, entity))
			return;

		const editor_entity_info_data_t previous_info = editor_commands_entity_info_t::read(world, entity);
		editor_entity_info_data_t		post_info	  = previous_info;
		const char*						text		  = value != nullptr && value[0] != '\0' ? value : "Entity";
		const size_t					text_len	  = std::strlen(text);
		const size_t					copy_len	  = text_len < sizeof(post_info.name) - 1 ? text_len : sizeof(post_info.name) - 1;
		SFG_MEMCPY(post_info.name, text, copy_len);
		post_info.name[copy_len] = '\0';

		editor_commands_entity_info_t::edit(panel._edit_world, {.data = &entity, .size = 1}, {.data = &previous_info, .size = 1}, {.data = &post_info, .size = 1}, true);
	}

	void editor_widget_outliner_t::on_entity_rename_popup_cancelled(void* user_data)
	{
		static_cast<editor_widget_outliner_t*>(user_data)->_edit_entity = NULL_ENTITY_ID;
	}

	void editor_widget_outliner_t::on_folder_rename_popup_submitted(const char* value, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		if (!panel._edit_folder.is_null())
		{
			editor_commands_world_edit_context_t::rename_folder(panel._edit_world, panel._edit_folder, value);
			panel.refresh_entities();
		}
		panel._edit_folder = {};
	}

	void editor_widget_outliner_t::on_folder_rename_popup_cancelled(void* user_data)
	{
		static_cast<editor_widget_outliner_t*>(user_data)->_edit_folder = {};
	}

	void editor_widget_outliner_t::on_folder_color_wheel_edit_begin(void*)
	{
	}

	void editor_widget_outliner_t::on_folder_color_wheel_data_changed(void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		if (!panel._edit_folder.is_null())
		{
			editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_edit_context().set_folder_color(panel._edit_folder, panel._folder_edit_color);
			panel.refresh_entities();
		}
	}

	void editor_widget_outliner_t::on_entities_body_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);

		if (panel._edit_world.is_null() || id != panel._entity_list_area)
			return;

		if (btn == ui::mouse_button_e::right)
			panel.open_empty_action_menu(pos);
		else
			panel.clear_selection();
	}

	void editor_widget_outliner_t::on_entities_body_wheel(ui::input_router_t&, ui::widget_id_t, f32 delta, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		panel._scrollbar.scroll_y(delta);
	}

	void editor_widget_outliner_t::on_entities_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action != ui::key_action_e::press)
			return;

		editor_widget_outliner_t& panel		   = *static_cast<editor_widget_outliner_t*>(user_data);
		const bool				  ctrl_pressed = process::is_key_down(static_cast<u16>(input_code::key_lctrl)) || process::is_key_down(static_cast<u16>(input_code::key_rctrl));

		if (ev.key == static_cast<u16>(input_code::key_a) && ctrl_pressed)
		{
			panel.select_all_visible_items();
			return;
		}

		const span_t<const entity_id_t> selected_entities = editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_edit_context().get_selected_entities();

		if (ev.key == static_cast<u16>(input_code::key_f2))
		{
			if (panel._selected_folders.size() == 1 && selected_entities.size == 0)
				panel.open_folder_rename_popup(panel._selected_folders[0]);
			else if (selected_entities.size == 1 && panel._selected_folders.empty())
				panel.open_entity_rename_popup(selected_entities.data[0]);

			return;
		}

		if (selected_entities.size == 0 && panel._selected_folders.empty())
			return;

		if (ev.key == static_cast<u16>(input_code::key_delete) || ev.key == static_cast<u16>(input_code::key_x))
			panel.destroy_selected_items();
		else if (ev.key == static_cast<u16>(input_code::key_d) && ctrl_pressed && selected_entities.size != 0)
			panel.duplicate_selected_entities();
	}

	void editor_widget_outliner_t::on_entities_focus_gain(ui::input_router_t&, ui::widget_id_t, bool, void* user_data)
	{
		static_cast<editor_widget_outliner_t*>(user_data)->set_focus_state(true);
	}

	void editor_widget_outliner_t::on_entities_focus_lost(ui::input_router_t&, ui::widget_id_t, bool, void* user_data)
	{
		static_cast<editor_widget_outliner_t*>(user_data)->set_focus_state(false);
	}

	void editor_widget_outliner_t::on_entity_row_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		panel.set_focus_state(true);

		if (from_nav)
		{
			const editor_outliner_row_t* const row = panel.find_row_by_widget(id, false);

			if (row != nullptr)
				panel.select_row(row->type, row->entity, row->folder_handle, false, false);
		}
	}

	void editor_widget_outliner_t::on_entity_row_focus_lost(ui::input_router_t&, ui::widget_id_t, bool, void* user_data)
	{
		static_cast<editor_widget_outliner_t*>(user_data)->set_focus_state(false);
	}

	void editor_widget_outliner_t::on_entity_tree_tick(ui::ui_context&, ui::widget_id_t, f32, void* user_data)
	{
		editor_widget_outliner_t& panel	  = *static_cast<editor_widget_outliner_t*>(user_data);
		bool					  refresh = panel._entity_generation != editor_command_system_t::get().get_entity_generation();

		if (!panel._edit_world.is_null())
			refresh |= panel._visibility_generation != editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_input_controller().get_visibility_generation();

		if (refresh)
			panel.refresh_entities();
	}

	void editor_widget_outliner_t::on_entity_icon_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_widget_outliner_t&		   panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const editor_outliner_row_t* const row	 = panel.find_row_by_widget(id, true);

		if (row == nullptr)
			return;

		if (btn == ui::mouse_button_e::right)
		{
			if (row->type == editor_outliner_item_type_e::folder)
			{
				if (!panel.is_folder_selected(row->folder_handle))
					panel.select_row(editor_outliner_item_type_e::folder, NULL_ENTITY_ID, row->folder_handle, false, false);

				panel.open_folder_action_menu(pos, row->folder_handle);
				return;
			}

			if (!panel.is_entity_selected(row->entity))
				panel.select_row(editor_outliner_item_type_e::entity, row->entity, {}, false, false);

			panel.open_entity_action_menu(pos, row->entity);
		}
		else if (row->has_children && row->type == editor_outliner_item_type_e::entity)
			panel.toggle_entity_fold(row->entity);
		else if (row->has_children)
		{
			editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_edit_context();
			metadata.set_folder_folded(row->folder_handle, !metadata.get_folder(row->folder_handle).folded);
			panel.refresh_entities();
		}
	}

	void editor_widget_outliner_t::on_entity_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_widget_outliner_t&		   panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const editor_outliner_row_t* const row	 = panel.find_row_by_widget(id, false);

		if (row == nullptr)
			return;

		if (btn == ui::mouse_button_e::right)
		{
			if (row->type == editor_outliner_item_type_e::folder)
			{
				if (!panel.is_folder_selected(row->folder_handle))
					panel.select_row(editor_outliner_item_type_e::folder, NULL_ENTITY_ID, row->folder_handle, false, false);

				panel.open_folder_action_menu(pos, row->folder_handle);
				return;
			}

			if (!panel.is_entity_selected(row->entity))
				panel.select_row(editor_outliner_item_type_e::entity, row->entity, {}, false, false);

			panel.open_entity_action_menu(pos, row->entity);
		}
		else
		{
			const bool shift_pressed = process::is_key_down(static_cast<u16>(input_code::key_lshift)) || process::is_key_down(static_cast<u16>(input_code::key_rshift));
			const bool ctrl_pressed	 = process::is_key_down(static_cast<u16>(input_code::key_lctrl)) || process::is_key_down(static_cast<u16>(input_code::key_rctrl));
			panel.select_row(row->type, row->entity, row->folder_handle, shift_pressed, ctrl_pressed);
		}
	}

	void editor_widget_outliner_t::on_entity_disable_clicked(bool toggled, void* user_data)
	{
		editor_widget_outliner_t&		   panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const ui::widget_id_t			   id	 = panel._ui->get_input().get_hovered();
		const editor_outliner_row_t* const row	 = panel.find_row_by_widget(id, false);

		if (row == nullptr)
			return;

		if (row->type == editor_outliner_item_type_e::entity)
			panel.toggle_entity_disabled(row->entity);
		else
			panel.toggle_folder_disabled(row->folder_handle);
	}

	void editor_widget_outliner_t::on_entity_lock_clicked(bool toggled, void* user_data)
	{
		editor_widget_outliner_t&		   panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const ui::widget_id_t			   id	 = panel._ui->get_input().get_hovered();
		const editor_outliner_row_t* const row	 = panel.find_row_by_widget(id, false);

		if (row == nullptr)
			return;

		if (row->type == editor_outliner_item_type_e::entity)
			panel.toggle_entity_locked(row->entity);
		else
			panel.toggle_folder_locked(row->folder_handle);
	}

	void editor_widget_outliner_t::on_entity_row_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t&, const vec2f_t&, void* user_data)
	{
		if (router.is_pressed(ui::mouse_button_e::left) != id)
			return;

		editor_widget_outliner_t&		   panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const editor_outliner_row_t* const row	 = panel.find_row_by_widget(id, /*match_fold_icon=*/false);
		if (row == nullptr)
			return;

		if (row->type == editor_outliner_item_type_e::folder)
			panel.start_folder_payload(row->folder_handle);
		else
			panel.start_entity_payload(row->entity);
	}

	void editor_widget_outliner_t::on_entity_row_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_outliner_t&		   panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const editor_outliner_row_t* const row	 = panel.find_row_by_widget(id, false);

		if (row == nullptr)
			return;

		if (!row->has_children)
		{
			if (row->type == editor_outliner_item_type_e::entity && row->entity != NULL_ENTITY_ID && !panel._edit_world.is_null())
			{
				editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(panel._edit_world);
				const entity_id_t	  entity	   = row->entity;
				const aabb_t		  bounds	   = editor_world_util_t::get_focus_bounds(editor_world->get_world(), {.data = &entity, .size = 1});

				editor_world->fit_camera_to_bounds(bounds, false);
			}

			return;
		}

		if (row->type == editor_outliner_item_type_e::folder)
		{
			editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_edit_context();
			metadata.set_folder_folded(row->folder_handle, !metadata.get_folder(row->folder_handle).folded);
			panel.refresh_entities();
			return;
		}

		panel.toggle_entity_fold(row->entity);
	}

	bool editor_widget_outliner_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		if (payload.type != editor_payload_type_e::entity && payload.type != editor_payload_type_e::entity_multi && payload.type != editor_payload_type_e::folder && payload.type != editor_payload_type_e::asset &&
			payload.type != editor_payload_type_e::asset_multi)
			return false;

		SFG_ASSERT(payload.user_ptr != nullptr);

		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const ui::layout_out_t&	  out	= panel._ui->get_tree().out(panel._entity_list_area);
		const vec2f_t&			  mouse = panel._ui->get_input().get_mouse_position();

		if (!rectf_t{out.pos.x, out.pos.y, out.size.x, out.size.y}.contains(mouse))
			return false;

		const editor_outliner_row_t* const row	   = panel.find_row_by_pos(mouse);
		const entity_id_t				   parent  = row != nullptr && row->type == editor_outliner_item_type_e::entity ? row->entity : NULL_ENTITY_ID;
		const editor_world_folder_handle_t folder  = row != nullptr && row->type == editor_outliner_item_type_e::folder ? row->folder_handle : editor_world_folder_handle_t{};
		bool							   changed = false;

		if (payload.type == editor_payload_type_e::asset || payload.type == editor_payload_type_e::asset_multi)
		{
			return editor_asset_spawn_t::spawn_from_payload({
				.payload = &payload,
				.world	 = panel._edit_world,
				.parent	 = parent,
			});
		}
		else if (payload.type == editor_payload_type_e::folder)
		{
			if (row != nullptr && row->type != editor_outliner_item_type_e::folder)
				return false;

			const editor_world_folder_handle_t payload_folder = *static_cast<const editor_world_folder_handle_t*>(payload.user_ptr);
			changed											  = panel.assign_payload_folder_to_folder(payload_folder, folder);
		}
		else if (payload.type == editor_payload_type_e::entity)
		{
			const editor_entity_payload_t& entity = *static_cast<const editor_entity_payload_t*>(payload.user_ptr);
			panel._payload_entities.resize(0);
			panel._payload_entities.push_back(entity);
			changed = !folder.is_null() ? panel.assign_payload_entities_to_folder(panel._payload_entities, folder) : panel.reparent_payload_entities(panel._payload_entities, parent);

			if (changed && folder.is_null())
				panel.deassign_payload_entities_from_folder(panel._payload_entities);
		}
		else
		{
			const vector_t<editor_entity_payload_t>& entities = *static_cast<const vector_t<editor_entity_payload_t>*>(payload.user_ptr);
			changed											  = !folder.is_null() ? panel.assign_payload_entities_to_folder(entities, folder) : panel.reparent_payload_entities(entities, parent);

			if (changed && folder.is_null())
				panel.deassign_payload_entities_from_folder(entities);
		}

		return changed;
	}

	void editor_widget_outliner_t::on_command_system_event(editor_command_system_t& system, const editor_command_t& command, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);

		switch (command.type)
		{
		case editor_command_type_e::entity_info_paste: {
			const editor_command_paste_entity_info_payload_t& payload = system.get_payload_as<editor_command_paste_entity_info_payload_t>(command);

			if (!(payload.world == panel._edit_world))
				return;

			if (!panel._search_str_lower.empty())
			{
				panel.refresh_entities();

				return;
			}

			frame_vector_t<entity_id_t> entities = {};
			const world_t&				world	 = editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			const bool					resolved = editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.entity_guids, entities);

			SFG_ASSERT(resolved);

			for (u32 i = 0; i < payload.count; ++i)
				panel.refresh_entity_name(entities[i]);

			break;
		}

		case editor_command_type_e::entity_info_edit: {
			const editor_command_edit_entity_info_payload_t& payload = system.get_payload_as<editor_command_edit_entity_info_payload_t>(command);

			if (!(payload.world == panel._edit_world))
				return;

			if (!panel._search_str_lower.empty())
			{
				panel.refresh_entities();

				return;
			}

			frame_vector_t<entity_id_t> entities = {};
			const world_t&				world	 = editor_world_controller_t::get().get_editor_world(payload.world)->get_world();
			const bool					resolved = editor_command_entity_util_t::resolve_entities(world, system.get_aux_data(), payload.entity_guids, entities);

			SFG_ASSERT(resolved);

			for (u32 i = 0; i < payload.count; ++i)
				panel.refresh_entity_name(entities[i]);

			break;
		}

		case editor_command_type_e::prefab_spawn: {
			const editor_command_prefab_spawn_payload_t& payload = system.get_payload_as<editor_command_prefab_spawn_payload_t>(command);

			if (!(payload.world == panel._edit_world))
				return;

			panel.refresh_entities();
			break;
		}

		case editor_command_type_e::primitive_spawn: {
			const editor_command_primitive_spawn_payload_t& payload = system.get_payload_as<editor_command_primitive_spawn_payload_t>(command);

			if (!(payload.world == panel._edit_world))
				return;

			panel.refresh_entities();
			break;
		}

		case editor_command_type_e::component_add: {
			const editor_command_add_component_payload_t& payload = system.get_payload_as<editor_command_add_component_payload_t>(command);

			if (!(payload.world == panel._edit_world))
				return;

			const bool type_search = panel._search_str_lower.find("t:") != string_t::npos;

			if (type_search || payload.component_type == type_id_t<component_prefab_reference_t>::value)
				panel.refresh_entities();

			break;
		}

		case editor_command_type_e::component_remove: {
			const editor_command_remove_component_payload_t& payload = system.get_payload_as<editor_command_remove_component_payload_t>(command);

			if (!(payload.world == panel._edit_world))
				return;

			const bool type_search = panel._search_str_lower.find("t:") != string_t::npos;

			if (type_search || payload.component_type == type_id_t<component_prefab_reference_t>::value)
				panel.refresh_entities();

			break;
		}

		default:
			break;
		}
	}

	void editor_widget_outliner_t::on_selection_changed(editor_world_edit_context_t& controller, void* user_data)
	{
		editor_widget_outliner_t&		panel	 = *static_cast<editor_widget_outliner_t*>(user_data);
		bool							changed	 = false;
		const span_t<const entity_id_t> selected = controller.get_selected_entities();

		if (!panel._updating_selection)
		{
			panel._selected_folders.resize(0);
			panel._selection_anchor_type   = editor_outliner_item_type_e::entity;
			panel._selection_anchor_entity = controller.get_entity_anchor();
			panel._selection_anchor_folder = {};
		}

		for (size_t i = 0; i < selected.size; ++i)
			changed |= panel.reveal_entity(selected.data[i]);

		if (changed)
			panel.refresh_entities();

		for (const editor_outliner_row_t& row : panel._outliner_rows)
			panel.update_outliner_row_background(row);

		panel.refresh_footer();
	}

}
