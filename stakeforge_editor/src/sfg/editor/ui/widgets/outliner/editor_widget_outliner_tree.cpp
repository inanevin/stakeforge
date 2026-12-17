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
#include "editor/ui/widgets/outliner/editor_widget_outliner_internal.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/commands/editor_commands_entity.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/data/string_util.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	void editor_widget_outliner_t::refresh_entities()
	{
		vector_t<editor_outliner_row_t>& rows = _outliner_rows;

		_visible_entity_count = 0;

		if (_edit_world.is_null())
		{
			_outliner_items.resize(0);
			_visibility_generation = 0;

			for (editor_outliner_row_t& row : rows)
				set_outliner_row_visible(row, false);

			refresh_footer();
			return;
		}

		editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);

		_entity_generation	   = editor_command_system_t::get().get_entity_generation();
		_visibility_generation = editor_world->get_input_controller().get_visibility_generation();

		collect_entities(editor_world->get_world(), editor_world->get_edit_context());
		prune_selection();

		const bool search_active = !_search_str_lower.empty();
		u16		   hidden_depth	 = UINT16_MAX;

		editor_world_edit_context_t&			metadata	   = editor_world->get_edit_context();
		const vector_t<editor_outliner_item_t>& items		   = _outliner_items;
		frame_vector_t<u8>						search_visible = {};

		if (search_active)
		{
			const size_t type_prefix = _search_str_lower.find("t:");
			const bool	 type_search = type_prefix != string_t::npos;
			const char*	 query		 = _search_str_lower.c_str();

			if (type_search)
				query += type_prefix + 2;

			const size_t								 query_size		   = std::strlen(query);
			frame_vector_t<sid_t>						 matching_type_ids = {};
			frame_vector_t<const ecs_component_table_t*> matching_tables   = {};

			if (type_search && query_size != 0)
			{
				const reflection_registry_t& registry = reflection_registry_t::get();
				matching_type_ids.reserve(registry.get_types().size() + registry.get_game_plugin_types().size());

				for (const vector_t<reflected_type_t>* types : {&registry.get_types(), &registry.get_game_plugin_types()})
				{
					for (const reflected_type_t& type : *types)
					{
						const bool component = type.flags.is_set(reflected_type_flag_component | reflected_type_flag_tag_component | reflected_type_flag_system_component);

						if (!component)
							continue;

						if (type.display_name == nullptr)
							continue;

						if (string_util::contains_case_insensitive(type.display_name, std::strlen(type.display_name), query, query_size))
							matching_type_ids.push_back(type.type_id);
					}
				}

				matching_tables.reserve(matching_type_ids.size());

				for (sid_t type_id : matching_type_ids)
				{
					const ecs_component_table_t* table = editor_world->get_world().find_component_table(type_id);

					if (table != nullptr)
						matching_tables.push_back(table);
				}
			}

			search_visible.reserve(items.size());

			for (size_t i = 0; i < items.size(); ++i)
				search_visible.push_back(0);

			for (size_t i = 0; i < items.size(); ++i)
			{
				const editor_outliner_item_t& item = items[i];

				bool matches = query_size == 0;

				if (!type_search)
					matches = string_util::contains_case_insensitive(item.name, std::strlen(item.name), query, query_size);
				else if (item.type == editor_outliner_item_type_e::entity)
				{
					for (const ecs_component_table_t* table : matching_tables)
					{
						if (table->has(item.entity))
						{
							matches = true;
							break;
						}
					}
				}

				search_visible[i] = matches;
			}
		}

		for (size_t i = 0; i < items.size(); ++i)
		{
			const editor_outliner_item_t& item = items[i];

			if (search_active && !search_visible[i])
				continue;

			if (hidden_depth != UINT16_MAX)
			{
				if (item.depth > hidden_depth)
					continue;

				hidden_depth = UINT16_MAX;
			}

			const bool			   is_expanded	 = item.type == editor_outliner_item_type_e::folder ? !metadata.get_folder(item.folder_handle).folded : metadata.is_entity_expanded(item.entity_guid);
			const bool			   is_folded	 = item.has_children && !search_active && !is_expanded;
			const u32			   visible_index = _visible_entity_count++;
			editor_outliner_row_t& row			 = get_or_create_outliner_row(visible_index);
			row.is_alt							 = (visible_index & 1u) != 0;

			if (search_active)
			{
				editor_outliner_item_t flat_item = item;
				flat_item.depth					 = 0;
				flat_item.has_children			 = false;
				update_outliner_row(row, flat_item, false);
			}
			else
				update_outliner_row(row, item, is_folded);

			if (is_folded)
				hidden_depth = item.depth;
		}

		for (size_t i = _visible_entity_count; i < rows.size(); ++i)
			set_outliner_row_visible(rows[i], false);

		refresh_footer();
	}

	void editor_widget_outliner_t::refresh_entity_name(entity_id_t entity)
	{
		if (!_search_str_lower.empty())
		{
			refresh_entities();
			return;
		}

		world_t&	world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		const char* name  = world.get_entity_name(entity);
		const char* text  = name != nullptr ? name : "Entity";

		editor_outliner_item_t* desc = nullptr;

		for (editor_outliner_item_t& cached_entity : _outliner_items)
		{
			if (cached_entity.entity == entity)
			{
				cached_entity.name = text;
				desc			   = &cached_entity;
				break;
			}
		}

		if (desc == nullptr)
			return;

		const size_t row_index = find_visible_entity_index(entity);

		if (row_index == SIZE_MAX)
			return;

		const bool is_folded = desc->has_children && !is_entity_expanded(entity);

		update_outliner_row(_outliner_rows[row_index], *desc, is_folded);
	}

	editor_outliner_row_t& editor_widget_outliner_t::get_or_create_outliner_row(size_t index)
	{
		vector_t<editor_outliner_row_t>& rows = _outliner_rows;

		if (index < rows.size())
			return rows[index];

		ui::ui_context&		  ui	= *_ui;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		editor_outliner_row_t row = {};

		row.root = ui.allocate_widget();
		ui.set_widget_debug_name(row.root, "outliner_row");
		tree.attach(_entity_list_area, row.root);
		tree.draw_order(row.root) = tree.draw_order_const(_entity_list_area) + 1;

		ui::layout_in_t& row_in = tree.in(row.root);
		row_in.flags |= ui::wf_input | ui::wf_focusable;

		row_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
		row_in.size_mode_y	 = ui::axis_mode_e::fixed;
		row_in.size_value	 = {1.0f, theme.item_height};
		row_in.flow			 = ui::flow_e::row;
		row_in.child_spacing = theme.item_spacing * 0.5f;

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_click			   = on_entity_row_clicked;
		listener.on_double_click	   = on_entity_row_double_clicked;
		listener.on_drag_begin		   = on_entity_row_drag_begin;
		listener.on_focus_gain		   = on_entity_row_focus_gain;
		listener.on_focus_lose		   = on_entity_row_focus_lost;
		ui.get_input().set_listener(row.root, listener);

		row.fold_icon = ui.allocate_widget();
		ui.set_widget_debug_name(row.fold_icon, "outliner_row_fold_icon_wrapper");
		tree.attach(row.root, row.fold_icon);

		ui::layout_in_t& icon_in = tree.in(row.fold_icon);
		icon_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		icon_in.pos_value.y		 = 0.5f;
		icon_in.anchor_y		 = ui::anchor_e::center;
		icon_in.size_mode_x		 = ui::axis_mode_e::fixed;
		icon_in.size_mode_y		 = ui::axis_mode_e::fixed;
		icon_in.size_value		 = {theme.item_height, theme.item_height};

		ui::listener_bundle_t icon_listener = {};
		icon_listener.user_data				= this;
		icon_listener.on_click				= on_entity_icon_clicked;
		ui.get_input().set_listener(row.fold_icon, icon_listener);

		row.fold_icon_text = ui.allocate_widget();
		ui.set_widget_debug_name(row.fold_icon_text, "outliner_row_fold_icon");
		tree.attach(row.fold_icon, row.fold_icon_text);
		tree.draw_order(row.fold_icon_text) = tree.draw_order_const(row.root) + 1;

		ui::layout_in_t& icon_text_in = tree.in(row.fold_icon_text);
		icon_text_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		icon_text_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		icon_text_in.pos_value		  = {0.5f, 0.5f};
		icon_text_in.anchor_x		  = ui::anchor_e::center;
		icon_text_in.anchor_y		  = ui::anchor_e::center;
		icon_text_in.size_mode_x	  = ui::axis_mode_e::fixed;
		icon_text_in.size_mode_y	  = ui::axis_mode_e::fixed;

		row.type_icon = ui.allocate_widget();
		ui.set_widget_debug_name(row.type_icon, "outliner_row_type_icon_wrapper");
		tree.attach(row.root, row.type_icon);

		ui::layout_in_t& type_icon_in = tree.in(row.type_icon);
		type_icon_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		type_icon_in.pos_value.y	  = 0.5f;
		type_icon_in.anchor_y		  = ui::anchor_e::center;
		type_icon_in.size_mode_x	  = ui::axis_mode_e::fixed;
		type_icon_in.size_mode_y	  = ui::axis_mode_e::fixed;
		type_icon_in.size_value		  = {theme.item_height, theme.item_height};

		row.type_icon_text = ui.allocate_widget();
		ui.set_widget_debug_name(row.type_icon_text, "outliner_row_type_icon");
		tree.attach(row.type_icon, row.type_icon_text);
		tree.draw_order(row.type_icon_text) = tree.draw_order_const(row.root) + 1;

		ui::layout_in_t& type_icon_text_in = tree.in(row.type_icon_text);
		type_icon_text_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		type_icon_text_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		type_icon_text_in.pos_value		   = {0.5f, 0.5f};
		type_icon_text_in.anchor_x		   = ui::anchor_e::center;
		type_icon_text_in.anchor_y		   = ui::anchor_e::center;
		type_icon_text_in.size_mode_x	   = ui::axis_mode_e::fixed;
		type_icon_text_in.size_mode_y	   = ui::axis_mode_e::fixed;

		row.label = ui.allocate_widget();
		ui.set_widget_debug_name(row.label, "outliner_row_label");
		tree.attach(row.root, row.label);
		tree.draw_order(row.label) = tree.draw_order_const(row.root) + 1;

		ui::layout_in_t& label_in = tree.in(row.label);
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;
		label_in.size_mode_x	  = ui::axis_mode_e::fill;
		label_in.size_mode_y	  = ui::axis_mode_e::fixed;

		row.actions = ui.allocate_widget();
		ui.set_widget_debug_name(row.actions, "outliner_row_actions");
		tree.attach(row.root, row.actions);
		tree.draw_order(row.actions) = tree.draw_order_const(row.root) + 1;

		ui::layout_in_t& actions_in = tree.in(row.actions);
		actions_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		actions_in.pos_value.x		= 1.0f;
		actions_in.anchor_x			= ui::anchor_e::end;
		actions_in.size_mode_x		= ui::axis_mode_e::sum_children;
		actions_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		actions_in.size_value		= {0.0f, 1.0f};
		actions_in.flow				= ui::flow_e::row;
		actions_in.child_spacing	= 0.0f;

		editor_icon_button_config_t lock_button_config = {};
		lock_button_config.frame_color				   = vec4f_t::zero;
		lock_button_config.outline_color			   = vec4f_t::zero;
		lock_button_config.toggled_frame_color		   = theme.color_frame_light;
		lock_button_config.toggled_outline_color	   = theme.color_outline_light;
		lock_button_config.hover_color				   = theme.color_panel_light;
		lock_button_config.toggled_hover_color		   = theme.color_panel_light;
		lock_button_config.press_color				   = theme.color_frame_light;
		lock_button_config.icon						   = ICON_LOCK;
		lock_button_config.toggled_icon				   = ICON_LOCK;
		lock_button_config.icon_color				   = theme.color_text2;
		lock_button_config.toggled_icon_color		   = theme.color_accent2;
		lock_button_config.disabled_color			   = theme.color_text_disabled;
		lock_button_config.tooltip					   = "Toggle Selection Lock";
		lock_button_config.size						   = theme.item_height;
		lock_button_config.icon_size				   = theme.icon_default_px_size;
		lock_button_config.rounding					   = theme.item_rounding;
		lock_button_config.toggle_enabled			   = true;
		lock_button_config.on_clicked				   = on_entity_lock_clicked;
		lock_button_config.user_data				   = this;

		row.lock_button = new editor_icon_button_t();
		row.lock_button->init(ui, row.actions, lock_button_config);
		const ui::widget_id_t lock_button_root = row.lock_button->get_root();
		ui.set_widget_debug_name(lock_button_root, "outliner_row_lock_button");
		tree.draw_order(lock_button_root)						 = tree.draw_order_const(row.actions);
		tree.draw_order(tree.node(lock_button_root).first_child) = tree.draw_order_const(lock_button_root) + 1;

		editor_icon_button_config_t disable_button_config = {};
		disable_button_config.frame_color				  = vec4f_t::zero;
		disable_button_config.outline_color				  = vec4f_t::zero;
		disable_button_config.toggled_frame_color		  = theme.color_frame_light;
		disable_button_config.toggled_outline_color		  = theme.color_outline_light;
		disable_button_config.hover_color				  = theme.color_panel_light;
		disable_button_config.toggled_hover_color		  = theme.color_panel_light;
		disable_button_config.press_color				  = theme.color_frame_light;
		disable_button_config.icon						  = ICON_EYE;
		disable_button_config.toggled_icon				  = ICON_EYE_CROSS;
		disable_button_config.icon_color				  = theme.color_text1;
		disable_button_config.disabled_color			  = theme.color_text_disabled;
		disable_button_config.tooltip					  = "Toggle Disable";
		disable_button_config.size						  = theme.item_height;
		disable_button_config.icon_size					  = theme.icon_default_px_size;
		disable_button_config.rounding					  = theme.item_rounding;
		disable_button_config.toggle_enabled			  = true;
		disable_button_config.on_clicked				  = on_entity_disable_clicked;
		disable_button_config.user_data					  = this;

		row.disable_button = new editor_icon_button_t();
		row.disable_button->init(ui, row.actions, disable_button_config);
		const ui::widget_id_t disable_button_root = row.disable_button->get_root();
		ui.set_widget_debug_name(disable_button_root, "outliner_row_disable_button");
		tree.draw_order(disable_button_root)						= tree.draw_order_const(row.actions);
		tree.draw_order(tree.node(disable_button_root).first_child) = tree.draw_order_const(disable_button_root) + 1;

		rows.push_back(row);
		return rows.back();
	}

	void editor_widget_outliner_t::update_outliner_row(editor_outliner_row_t& row, const editor_outliner_item_t& item, bool is_folded)
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		row.color		  = item.color;
		row.entity		  = item.entity;
		row.folder_handle = item.folder_handle;
		row.depth		  = item.depth;
		row.type		  = item.type;
		row.has_children  = item.has_children;
		row.disabled	  = item.disabled;
		row.locked		  = item.locked;

		set_outliner_row_visible(row, true);
		update_outliner_row_background(row);

		ui::layout_in_t& row_in		  = tree.in(row.root);
		row_in.child_margins		  = {0.0f, theme.item_height * 2.0f, 0.0f, theme.margin_horizontal + static_cast<f32>(item.depth) * theme.indent_horizontal * ENTITIES_INDENT_MULT};
		ui::layout_in_t& fold_icon_in = tree.in(row.fold_icon);

		if (item.has_children)
			fold_icon_in.flags |= ui::wf_input;
		else
			fold_icon_in.flags &= ~ui::wf_input;

		const vec4f_t folder_color		= item.disabled ? theme.color_text_disabled : item.color.to_vector();
		const vec4f_t entity_text_color = item.disabled ? theme.color_text_disabled : (item.has_prefab_reference ? theme.color_accent2 : theme.color_text0);
		const vec4f_t label_color		= item.type == editor_outliner_item_type_e::folder ? folder_color : entity_text_color;
		const vec4f_t fold_icon_color	= item.disabled ? theme.color_text_disabled : (item.type == editor_outliner_item_type_e::entity && item.has_prefab_reference ? theme.color_accent2 : theme.color_text1);

		editor_misc_widgets_t::set_tree_fold_icon(*_ui, row.fold_icon_text, item.has_children, !is_folded, fold_icon_color);

		const char* type_icon	  = item.type == editor_outliner_item_type_e::entity && item.has_prefab_reference ? ICON_CUBE : item.type_icon;
		const bool	has_type_icon = type_icon != nullptr;

		tree.set_visible(row.type_icon, has_type_icon, false);

		if (has_type_icon)
		{
			_ui->set_widget_text(row.type_icon_text, type_icon);

			paint.set_text(row.type_icon_text,
						   _ui->widget_text(row.type_icon_text),
						   _ui->widget_text_len(row.type_icon_text),
						   {.font = theme.font_icons, .color = label_color, .point_size = theme.icon_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});
		}

		_ui->set_widget_text(row.label, item.name);

		paint.set_text(row.label,
					   _ui->widget_text(row.label),
					   _ui->widget_text_len(row.label),
					   {.font		 = item.type == editor_outliner_item_type_e::folder ? theme.font_default : theme.font_default,
						.color		 = label_color,
						.point_size	 = theme.text_default_px_size,
						.spacing	 = 0,
						.raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		row.lock_button->set_toggled(item.locked);
		row.disable_button->set_disabled(!item.mutation_allowed);
		row.disable_button->set_toggled(item.disabled);
	}

	void editor_widget_outliner_t::draw_outliner_folder_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		editor_widget_outliner_t&	 panel = *static_cast<editor_widget_outliner_t*>(user_data);
		const editor_outliner_row_t* row   = panel.find_row_by_widget(id, false);

		if (row == nullptr)
			return;

		ui::ui_context&			ui	  = *panel._ui;
		const editor_theme_t&	theme = editor_theme_t::get();
		const ui::layout_out_t& out	  = ui.get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const u32					draw_order = ui.get_tree().draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
		const ui::input_router_t&	input	   = ui.get_input();
		const bool					hovered	   = input.get_hovered() == id;
		const bool					pressed	   = input.is_pressed(ui::mouse_button_e::left) == id;
		const bool					selected   = panel.is_folder_selected(row->folder_handle);
		const f32					scale	   = ui::get_valid_scale(ui.get_ui_scale());
		const vec4f_t				base_color = row->disabled ? theme.color_text_disabled : row->color.to_vector();

		if (selected && panel._focused)
		{
			const ui::vg_rect_paint_t row_rect{
				.fill_color_a = hovered || pressed ? theme.color_tree_selected_hover : theme.color_tree_selected_a,
				.fill_color_b = theme.color_tree_selected_b,
				.gradient	  = ui::vg_gradient_e::horizontal,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);
		}
		else if (selected)
		{
			const ui::vg_rect_paint_t row_rect{
				.fill_color_a = theme.color_tree_unfocused_a,
				.fill_color_b = theme.color_tree_unfocused_b,
				.gradient	  = ui::vg_gradient_e::horizontal,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);
		}
		else if (pressed || hovered || row->is_alt)
		{
			const vec4f_t& fill = pressed ? theme.color_light : (hovered ? theme.color_panel_light : theme.color_tree_row_alt);

			const ui::vg_rect_paint_t row_rect{
				.fill_color_a = fill,
				.fill_color_b = fill,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);
		}

		const ui::vg_rect_paint_t accent_rect{
			.fill_color_a = base_color,
			.fill_color_b = base_color,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + theme.tree_accent_width * scale, out.pos.y + out.size.y}, accent_rect, state, draw_order);

		const ui::vg_rect_paint_t border_rect{
			.fill_color_a = theme.color_tree_row_border,
			.fill_color_b = theme.color_tree_row_border,
		};

		canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, border_rect, state, draw_order);
	}

	void editor_widget_outliner_t::update_outliner_row_background(const editor_outliner_row_t& row)
	{
		if (row.type == editor_outliner_item_type_e::folder)
		{
			_ui->get_paint().set_custom(row.root, draw_outliner_folder_row, this);
			return;
		}

		const bool				selected = is_entity_selected(row.entity);
		editor_tree_row_style_e style	 = row.is_alt ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even;

		if (selected)
			style = _focused ? editor_tree_row_style_e::selected_focused : editor_tree_row_style_e::selected_unfocused;

		editor_misc_widgets_t::set_tree_row_background(*_ui, row.root, style);
	}

	void editor_widget_outliner_t::set_outliner_row_visible(const editor_outliner_row_t& row, bool visible)
	{
		ui::layout_tree_t& tree	  = _ui->get_tree();
		ui::layout_in_t&   row_in = tree.in(row.root);

		if (visible)
			row_in.flags |= ui::wf_visible | ui::wf_input | ui::wf_focusable;
		else
			row_in.flags = 0;

		tree.set_visible(row.actions, visible, false);
		tree.set_visible(row.lock_button->get_root(), visible, visible);
		tree.set_visible(row.disable_button->get_root(), visible, visible);
	}

	void editor_widget_outliner_t::set_focus_state(bool focused)
	{
		if (_focused == focused)
			return;

		_focused = focused;
		for (const editor_outliner_row_t& row : _outliner_rows)
			update_outliner_row_background(row);
	}

}
