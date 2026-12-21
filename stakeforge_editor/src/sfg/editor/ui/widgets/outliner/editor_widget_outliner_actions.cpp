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
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/ui/widgets/outliner/editor_widget_outliner_internal.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_entity_create_menu.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/popups/editor_popup_color_wheel.hpp"
#include "editor/commands/editor_command_primitive_spawn.hpp"
#include "editor/commands/editor_commands_entity.hpp"
#include "editor/commands/editor_commands_world_edit_context.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		editor_action_menu_row_desc_t ENTITY_EMPTY_ACTION_MENU_ROWS[] = {
			{.text = "Create", .children = editor_entity_create_menu_t::get_rows().data, .child_count = static_cast<u16>(editor_entity_create_menu_t::get_rows().size)},
		};

		editor_action_menu_row_desc_t ENTITY_ROW_ACTION_MENU_ROWS[] = {
			{.text = "Create", .children = editor_entity_create_menu_t::get_rows(false).data, .child_count = static_cast<u16>(editor_entity_create_menu_t::get_rows(false).size)},
			{.text = "Rename", .shortcut = "F2", .command = entity_action_menu_rename},
			{.text = "Duplicate Entity", .shortcut = "CTRL+D", .command = entity_action_menu_duplicate},
			{.text = "Delete Entity", .shortcut = "DEL", .command = entity_action_menu_delete},
		};

		editor_action_menu_row_desc_t FOLDER_ROW_ACTION_MENU_ROWS[] = {
			{.text = "Create", .children = editor_entity_create_menu_t::get_rows().data, .child_count = static_cast<u16>(editor_entity_create_menu_t::get_rows().size)},
			{.text = "Rename", .shortcut = "F2", .command = entity_action_menu_rename_folder},
			{.text = "Change Color", .command = entity_action_menu_change_folder_color},
			{.text = "Unassign Entities", .command = entity_action_menu_unassign_folder},
			{.text = "Delete", .shortcut = "DEL", .command = entity_action_menu_delete_folder},
		};
	}

	bool editor_widget_outliner_t::assign_payload_entities_to_folder(const vector_t<editor_entity_payload_t>& entities, editor_world_folder_handle_t folder)
	{
		if (entities.empty())
			return false;

		editor_world_t*				  editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		world_t&					  world		   = editor_world->get_world();
		frame_vector_t<entity_id_t>	  moved_entities;
		frame_vector_t<entity_guid_t> moved_guids;
		moved_entities.reserve(entities.size());
		moved_guids.reserve(entities.size());
		for (const editor_entity_payload_t& payload_entity : entities)
		{
			if (!(payload_entity.world == _edit_world) || payload_entity.entity == NULL_ENTITY_ID || !world.is_alive(payload_entity.entity))
				return false;
			if (!editor_world->get_edit_context().is_entity_mutation_allowed(world, payload_entity.entity))
				continue;
			moved_entities.push_back(payload_entity.entity);
			moved_guids.push_back(world.get_entity_guid(payload_entity.entity));
		}
		if (moved_entities.empty())
			return false;

		if (!editor_commands_entity_t::reparent(_edit_world, moved_entities, NULL_ENTITY_ID))
			return false;

		if (!editor_commands_world_edit_context_t::assign_entities_to_folder(_edit_world, folder, {.data = moved_guids.data(), .size = moved_guids.size()}))
			return false;

		editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().set_folder_folded(folder, false);
		refresh_entities();
		return true;
	}

	bool editor_widget_outliner_t::deassign_payload_entities_from_folder(const vector_t<editor_entity_payload_t>& entities)
	{
		if (entities.empty())
			return false;

		editor_world_t*				  editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		world_t&					  world		   = editor_world->get_world();
		frame_vector_t<entity_guid_t> moved_guids;
		moved_guids.reserve(entities.size());
		for (const editor_entity_payload_t& payload_entity : entities)
		{
			if (!(payload_entity.world == _edit_world) || payload_entity.entity == NULL_ENTITY_ID || !world.is_alive(payload_entity.entity))
				return false;
			if (!editor_world->get_edit_context().is_entity_mutation_allowed(world, payload_entity.entity))
				continue;
			moved_guids.push_back(world.get_entity_guid(payload_entity.entity));
		}
		if (moved_guids.empty())
			return false;

		if (!editor_commands_world_edit_context_t::deassign_entities_from_folder(_edit_world, {.data = moved_guids.data(), .size = moved_guids.size()}))
			return false;

		refresh_entities();
		return true;
	}

	bool editor_widget_outliner_t::assign_payload_folder_to_folder(editor_world_folder_handle_t folder, editor_world_folder_handle_t parent)
	{
		editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		if (!metadata.can_assign_folder(folder, parent))
			return false;

		if (!editor_commands_world_edit_context_t::assign_folder_to_folder(_edit_world, folder, parent))
			return false;

		if (!parent.is_null())
			metadata.set_folder_folded(parent, false);
		refresh_entities();
		return true;
	}

	void editor_widget_outliner_t::toggle_entity_disabled(entity_id_t entity)
	{
		editor_world_t*				editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		const bool					was_enabled	 = editor_world->get_world().is_entity_enabled(entity);
		editor_panel_world_t* const world_panel	 = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));

		if (world_panel != nullptr && world_panel->is_sequencer_open())
		{
			editor_widget_sequencer_t& seq = world_panel->get_sequencer();

			if (seq.has_active_sequence() && seq.is_auto_key_enabled() && seq.get_edit_world() == _edit_world)
				seq.capture_base_enabled_value(entity, was_enabled);
		}

		editor_world->get_input_controller().toggle_entity_enabled(entity, true);

		if (world_panel != nullptr && world_panel->is_sequencer_open())
		{
			editor_widget_sequencer_t& seq = world_panel->get_sequencer();

			if (seq.has_active_sequence() && seq.is_auto_key_enabled() && seq.get_edit_world() == _edit_world)
				seq.key_entity_enabled(entity);
		}

		refresh_entities();
	}

	void editor_widget_outliner_t::toggle_folder_disabled(editor_world_folder_handle_t folder)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		editor_world->get_input_controller().toggle_folder_enabled(folder);
		refresh_entities();
	}

	void editor_widget_outliner_t::toggle_entity_locked(entity_id_t entity)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		editor_world->get_input_controller().toggle_entity_locked(entity, true);
		refresh_entities();
	}

	void editor_widget_outliner_t::toggle_folder_locked(editor_world_folder_handle_t folder)
	{
		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		editor_world->get_input_controller().toggle_folder_locked(folder);
		refresh_entities();
	}

	void editor_widget_outliner_t::start_entity_payload(entity_id_t entity)
	{
		collect_payload_entities(entity);
		if (_payload_entities.empty())
			return;

		editor_payload_controller_t& payload_controller = editor_payload_controller_t::get();
		if (payload_controller.is_payload_active())
			return;

		if (_payload_entities.size() == 1)
		{
			_payload_entity		 = _payload_entities.front();
			const world_t& world = editor_world_controller_t::get().get_editor_world(_payload_entity.world)->get_world();
			const char*	   name	 = world.get_entity_name(_payload_entity.entity);
			payload_controller.create_payload(name != nullptr ? name : "Entity", editor_payload_type_e::entity, &_payload_entity);
			return;
		}

		string_t text = std::to_string(_payload_entities.size());
		text += " entities";
		payload_controller.create_payload(text.c_str(), editor_payload_type_e::entity_multi, &_payload_entities);
	}

	void editor_widget_outliner_t::start_folder_payload(editor_world_folder_handle_t folder)
	{
		editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		if (!metadata.is_folder_valid(folder))
			return;

		editor_payload_controller_t& payload_controller = editor_payload_controller_t::get();
		if (payload_controller.is_payload_active())
			return;

		_payload_folder = folder;
		payload_controller.create_payload(metadata.get_folder(folder).name, editor_payload_type_e::folder, &_payload_folder);
	}

	bool editor_widget_outliner_t::reparent_payload_entities(const vector_t<editor_entity_payload_t>& entities, entity_id_t parent)
	{
		if (!can_reparent_entities(entities, parent))
			return false;

		frame_vector_t<entity_id_t> moved_entities;
		moved_entities.reserve(entities.size());
		for (const editor_entity_payload_t& payload_entity : entities)
			moved_entities.push_back(payload_entity.entity);

		if (!editor_commands_entity_t::reparent(_edit_world, moved_entities, parent))
			return false;

		if (parent != NULL_ENTITY_ID && !is_entity_expanded(parent))
		{
			world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
			editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().set_entity_folded(world.get_entity_guid(parent), false);
		}
		refresh_entities();
		return true;
	}

	void editor_widget_outliner_t::duplicate_selected_entities()
	{
		SFG_ASSERT(editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().get_selected_entities().size != 0);
		frame_vector_t<entity_id_t> entities;
		append_selected_root_entities(entities);
		frame_vector_t<entity_id_t> duplicates;
		editor_commands_entity_t::duplicate(_edit_world, entities, duplicates);
		refresh_entities();
	}

	void editor_widget_outliner_t::destroy_selected_items()
	{
		editor_world_t*				 editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		world_t&					 world		  = editor_world->get_world();
		editor_world_edit_context_t& metadata	  = editor_world->get_edit_context();

		frame_vector_t<editor_world_folder_handle_t> root_folders = {};
		append_selected_root_folders(root_folders);

		frame_vector_t<entity_id_t> candidate_entities = {};
		append_selected_root_entities(candidate_entities);

		vector_t<editor_world_folder_handle_t> folder_tree = {};

		for (editor_world_folder_handle_t root_folder : root_folders)
		{
			folder_tree.resize(0);
			metadata.collect_folder_tree(root_folder, folder_tree);

			for (editor_world_folder_handle_t folder_handle : folder_tree)
			{
				for (entity_guid_t guid : metadata.get_folder(folder_handle).entity_guids)
				{
					const entity_id_t entity = world.find_by_guid(guid);

					if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
						continue;

					if (!metadata.is_entity_mutation_allowed(world, entity))
						continue;

					if (std::find(candidate_entities.begin(), candidate_entities.end(), entity) == candidate_entities.end())
						candidate_entities.push_back(entity);
				}
			}
		}

		frame_vector_t<entity_id_t> entities_to_destroy = {};
		entities_to_destroy.reserve(candidate_entities.size());

		for (entity_id_t entity : candidate_entities)
		{
			bool has_ancestor_selected = false;

			for (entity_id_t parent = world.get_entity_parent(entity); parent != NULL_ENTITY_ID; parent = world.get_entity_parent(parent))
			{
				if (std::find(candidate_entities.begin(), candidate_entities.end(), parent) != candidate_entities.end())
				{
					has_ancestor_selected = true;
					break;
				}
			}

			if (!has_ancestor_selected)
				entities_to_destroy.push_back(entity);
		}

		if (!entities_to_destroy.empty())
			editor_commands_entity_t::destroy(_edit_world, entities_to_destroy);

		for (editor_world_folder_handle_t root_folder : root_folders)
			editor_commands_world_edit_context_t::delete_folder(_edit_world, root_folder);

		_selected_folders.resize(0);
		_action_menu_folder		 = {};
		_edit_folder			 = {};
		_selection_anchor_folder = {};

		if (_selection_anchor_type == editor_outliner_item_type_e::folder)
			_selection_anchor_type = editor_outliner_item_type_e::entity;

		refresh_entities();
	}

	void editor_widget_outliner_t::unassign_selected_folders()
	{
		editor_world_edit_context_t&				 metadata	  = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		frame_vector_t<editor_world_folder_handle_t> root_folders = {};
		append_selected_root_folders(root_folders);

		if (root_folders.empty() && !_action_menu_folder.is_null() && metadata.is_folder_valid(_action_menu_folder))
			root_folders.push_back(_action_menu_folder);

		frame_vector_t<entity_guid_t>		   entity_guids = {};
		vector_t<editor_world_folder_handle_t> folder_tree	= {};

		for (editor_world_folder_handle_t root_folder : root_folders)
		{
			folder_tree.resize(0);
			metadata.collect_folder_tree(root_folder, folder_tree);

			for (editor_world_folder_handle_t folder_handle : folder_tree)
			{
				for (entity_guid_t guid : metadata.get_folder(folder_handle).entity_guids)
					entity_guids.push_back(guid);
			}
		}

		if (entity_guids.empty())
			return;

		editor_commands_world_edit_context_t::deassign_entities_from_folder(_edit_world, {.data = entity_guids.data(), .size = entity_guids.size()});
		refresh_entities();
	}

	void editor_widget_outliner_t::open_empty_action_menu(const vec2f_t& pos)
	{
		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		_action_menu_entity = NULL_ENTITY_ID;
		_action_menu_folder = {};

		editor_action_menu_desc_t desc = {};
		desc.rows					   = ENTITY_EMPTY_ACTION_MENU_ROWS;
		desc.row_count				   = static_cast<u16>(sizeof(ENTITY_EMPTY_ACTION_MENU_ROWS) / sizeof(ENTITY_EMPTY_ACTION_MENU_ROWS[0]));
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_empty_action_menu_command;
		desc.command_user_data		   = this;
		menu->request_action_menu(desc);
	}

	void editor_widget_outliner_t::open_folder_action_menu(const vec2f_t& pos, editor_world_folder_handle_t folder)
	{
		editor_action_menu_controller_t*			 menu		  = editor_action_menu_controller_t::find(*_ui);
		editor_world_t* const						 editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		const editor_world_edit_context_t&			 metadata	  = editor_world->get_edit_context();
		const span_t<const entity_id_t>				 selected	  = metadata.get_selected_entities();
		const bool									 single_only  = _selected_folders.size() == 1 && selected.size == 0;
		bool										 has_entities = false;
		frame_vector_t<editor_world_folder_handle_t> root_folders = {};
		append_selected_root_folders(root_folders);

		vector_t<editor_world_folder_handle_t> folder_tree = {};

		for (editor_world_folder_handle_t root_folder : root_folders)
		{
			folder_tree.resize(0);
			metadata.collect_folder_tree(root_folder, folder_tree);

			for (editor_world_folder_handle_t folder_handle : folder_tree)
			{
				if (!metadata.get_folder(folder_handle).entity_guids.empty())
				{
					has_entities = true;
					break;
				}
			}

			if (has_entities)
				break;
		}

		_action_menu_entity = NULL_ENTITY_ID;
		_action_menu_folder = folder;

		FOLDER_ROW_ACTION_MENU_ROWS[0].disabled = !single_only;
		FOLDER_ROW_ACTION_MENU_ROWS[1].disabled = !single_only;
		FOLDER_ROW_ACTION_MENU_ROWS[2].disabled = !single_only;
		FOLDER_ROW_ACTION_MENU_ROWS[3].disabled = !has_entities;
		FOLDER_ROW_ACTION_MENU_ROWS[4].disabled = false;

		editor_action_menu_desc_t desc = {};
		desc.rows					   = FOLDER_ROW_ACTION_MENU_ROWS;
		desc.row_count				   = static_cast<u16>(sizeof(FOLDER_ROW_ACTION_MENU_ROWS) / sizeof(FOLDER_ROW_ACTION_MENU_ROWS[0]));
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_folder_action_menu_command;
		desc.command_user_data		   = this;
		menu->request_action_menu(desc);
	}

	void editor_widget_outliner_t::open_entity_rename_popup(entity_id_t entity)
	{
		editor_popup_controller_t* popup		= editor_popup_controller_t::find(*_ui);
		editor_world_t*			   editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		world_t&				   world		= editor_world->get_world();

		if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
			return;

		if (!editor_world->get_edit_context().is_entity_mutation_allowed(world, entity))
			return;

		const editor_outliner_row_t* const row = find_row_by_entity(entity);

		if (row == nullptr)
			return;

		const ui::layout_tree_t& tree	   = _ui->get_tree();
		const ui::layout_out_t&	 row_out   = tree.out(row->root);
		const ui::layout_out_t&	 label_out = tree.out(row->label);
		const f32				 scale	   = ui::get_valid_scale(_ui->get_ui_scale());
		const f32				 width	   = (row_out.pos.x + row_out.size.x - label_out.pos.x) / scale;
		const char*				 name	   = world.get_entity_name(entity);

		_edit_entity = entity;

		popup->request_input_popup({
			.submitted	 = on_entity_rename_popup_submitted,
			.cancelled	 = on_entity_rename_popup_cancelled,
			.user_data	 = this,
			.text		 = name != nullptr ? name : "Entity",
			.placeholder = "Entity",
			.pos		 = {label_out.pos.x, row_out.pos.y},
			.width		 = width,
		});
	}

	void editor_widget_outliner_t::open_folder_rename_popup(editor_world_folder_handle_t folder)
	{
		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();

		if (!metadata.is_folder_valid(folder))
			return;

		const editor_outliner_row_t* const row = find_row_by_folder(folder);

		if (row == nullptr)
			return;

		const ui::layout_tree_t& tree = _ui->get_tree();

		const ui::layout_out_t& row_out	  = tree.out(row->root);
		const ui::layout_out_t& label_out = tree.out(row->label);
		const f32				scale	  = ui::get_valid_scale(_ui->get_ui_scale());
		const f32				width	  = (row_out.pos.x + row_out.size.x - label_out.pos.x) / scale;

		_edit_folder = folder;
		popup->request_input_popup({
			.submitted	 = on_folder_rename_popup_submitted,
			.cancelled	 = on_folder_rename_popup_cancelled,
			.user_data	 = this,
			.text		 = metadata.get_folder(folder).name,
			.placeholder = "Folder",
			.pos		 = {label_out.pos.x, row_out.pos.y},
			.width		 = width,
		});
	}

	void editor_widget_outliner_t::open_folder_color_popup(const vec2f_t& pos, editor_world_folder_handle_t folder)
	{
		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		if (!metadata.is_folder_valid(folder))
			return;

		_edit_folder				= folder;
		_folder_edit_color			= metadata.get_folder(folder).color;
		_folder_edit_original_color = _folder_edit_color;
		popup->request_custom_popup({
			.install   = on_folder_color_wheel_popup_install,
			.uninstall = on_folder_color_wheel_popup_uninstall,
			.user_data = this,
			.pos	   = editor_popup_color_wheel_t::calculate_position(*_ui, pos),
		});
	}

	void editor_widget_outliner_t::on_folder_color_wheel_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_outliner_t& panel		  = *static_cast<editor_widget_outliner_t*>(user_data);
		color_t*				  color_field = &panel._folder_edit_color;
		panel._folder_color_popup			  = new editor_popup_color_wheel_t();
		panel._folder_color_popup->init(ui,
										parent,
										{
											.fields			 = {.data = &color_field, .size = 1},
											.edit_begin		 = on_folder_color_wheel_edit_begin,
											.on_data_changed = on_folder_color_wheel_data_changed,
											.user_data		 = &panel,
										});
	}

	void editor_widget_outliner_t::on_folder_color_wheel_popup_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		editor_widget_outliner_t& panel = *static_cast<editor_widget_outliner_t*>(user_data);
		panel._folder_color_popup->uninit();
		delete panel._folder_color_popup;
		panel._folder_color_popup = nullptr;

		if (!panel._edit_folder.is_null())
		{
			const color_t color = panel._folder_edit_color;
			editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_edit_context().set_folder_color(panel._edit_folder, panel._folder_edit_original_color);
			panel._folder_edit_color = color;
			editor_commands_world_edit_context_t::change_folder_color(panel._edit_world, panel._edit_folder, panel._folder_edit_color);
			panel.refresh_entities();
		}
		panel._edit_folder = {};
	}

	void editor_widget_outliner_t::open_entity_action_menu(const vec2f_t& pos, entity_id_t entity)
	{
		editor_action_menu_controller_t* menu			  = editor_action_menu_controller_t::find(*_ui);
		frame_vector_t<entity_id_t>		 mutable_entities = {};
		editor_world_t* const			 editor_world	  = editor_world_controller_t::get().get_editor_world(_edit_world);
		const world_t&					 world			  = editor_world->get_world();
		const span_t<const entity_id_t>	 selected		  = editor_world->get_edit_context().get_selected_entities();

		_action_menu_entity = entity;
		append_selected_root_entities(mutable_entities);

		const bool can_rename					= selected.size == 1 && _selected_folders.empty() && editor_world->get_edit_context().is_entity_mutation_allowed(world, entity);
		ENTITY_ROW_ACTION_MENU_ROWS[0].disabled = !is_create_enabled() || !_selected_folders.empty();
		ENTITY_ROW_ACTION_MENU_ROWS[1].disabled = !can_rename;
		ENTITY_ROW_ACTION_MENU_ROWS[2].disabled = mutable_entities.empty();
		ENTITY_ROW_ACTION_MENU_ROWS[3].disabled = mutable_entities.empty() && _selected_folders.empty();

		editor_action_menu_desc_t desc = {};
		desc.rows					   = ENTITY_ROW_ACTION_MENU_ROWS;
		desc.row_count				   = static_cast<u16>(sizeof(ENTITY_ROW_ACTION_MENU_ROWS) / sizeof(ENTITY_ROW_ACTION_MENU_ROWS[0]));
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_entity_action_menu_command;
		desc.command_user_data		   = this;
		menu->request_action_menu(desc);
	}

}
