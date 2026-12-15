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

#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"

#include "editor/editor_app.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>

#include <cstdio>
#include <cstring>

namespace sfg
{
	namespace
	{
		enum widget_hierarchy_cmd_e : u16
		{
			whc_none = 0,
			whc_create_container,
			whc_create_rect,
			whc_create_text,
			whc_create_image,
			whc_create_button,
			whc_create_checkbox,
			whc_create_slider,
			whc_create_progress,
			whc_create_scroll,
			whc_rename,
			whc_duplicate,
			whc_move_up,
			whc_move_down,
			whc_toggle_visible,
			whc_delete,
		};

		const editor_action_menu_row_desc_t CREATE_SUBMENU_ROWS[] = {
			{.text = "Panel / Rect", .command = whc_create_rect},
			{.text = "Container", .command = whc_create_container},
			{.text = "Text", .command = whc_create_text},
			{.text = "Image", .command = whc_create_image},
			{.text = "Button", .command = whc_create_button},
			{.text = "Checkbox", .command = whc_create_checkbox},
			{.text = "Slider", .command = whc_create_slider},
			{.text = "Progress Bar", .command = whc_create_progress},
			{.text = "Scroll Area", .command = whc_create_scroll},
		};

		const editor_action_menu_row_desc_t HIERARCHY_EMPTY_MENU_ROWS[] = {
			{.text = "Create", .children = CREATE_SUBMENU_ROWS, .child_count = static_cast<u16>(std::size(CREATE_SUBMENU_ROWS))},
		};

		const editor_action_menu_row_desc_t HIERARCHY_ROW_MENU_ROWS[] = {
			{.text = "Create", .children = CREATE_SUBMENU_ROWS, .child_count = static_cast<u16>(std::size(CREATE_SUBMENU_ROWS))},
			{.text = "Rename", .shortcut = "F2", .command = whc_rename},
			{.text = "Duplicate", .shortcut = "Ctrl+D", .command = whc_duplicate},
			{.text = "Move Up", .command = whc_move_up},
			{.text = "Move Down", .command = whc_move_down},
			{.text = "Toggle Visible", .command = whc_toggle_visible},
			{.text = "Delete", .shortcut = "Del", .command = whc_delete},
		};
	}

	void editor_panel_widget_editor_t::init_hierarchy_pane(ui::ui_context& ui)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		const ui::widget_id_t header = ui.allocate_widget();
		ui.set_widget_debug_name(header, "widget_hierarchy_header");
		tree.attach(_left_pane, header);

		ui::layout_in_t& header_in = tree.in(header);
		header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		header_in.size_mode_y	   = ui::axis_mode_e::fixed;
		header_in.size_value	   = {1.0f, theme.fold_header_height};
		header_in.flow			   = ui::flow_e::row;
		header_in.child_spacing	   = theme.item_spacing;
		header_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		paint.set_rect(header,
					   {
						   .fill_color_a	  = theme.color_frame_light,
						   .fill_color_b	  = theme.color_frame_light,
						   .outline_color	  = theme.color_editor_border,
						   .outline_thickness = theme.outline_thickness,
					   });

		const ui::widget_id_t header_label = ui.allocate_widget();
		ui.set_widget_debug_name(header_label, "widget_hierarchy_title");
		tree.attach(header, header_label);
		tree.draw_order(header_label) = tree.draw_order_const(header) + 1;

		ui::layout_in_t& header_lbl_in = tree.in(header_label);
		header_lbl_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		header_lbl_in.pos_value.y	   = 0.5f;
		header_lbl_in.anchor_y		   = ui::anchor_e::center;

		ui.set_widget_text(header_label, "Hierarchy");
		paint.set_text(header_label,
					   ui.widget_text(header_label),
					   ui.widget_text_len(header_label),
					   {
						   .font		= theme.font_title_bold,
						   .color		= theme.color_text0,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		const ui::widget_id_t search_row = ui.allocate_widget();
		ui.set_widget_debug_name(search_row, "widget_hierarchy_search_row");
		tree.attach(_left_pane, search_row);

		ui::layout_in_t& search_row_in = tree.in(search_row);
		search_row_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		search_row_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_row_in.size_value	   = {1.0f, theme.item_area_height};
		search_row_in.flow			   = ui::flow_e::row;
		search_row_in.child_margins	   = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		u8* search_ptr = reinterpret_cast<u8*>(&_hierarchy_search_text);

		_hierarchy_search.init(ui,
							   search_row,
							   {
								   .field =
									   {
										   .fields = {.data = &search_ptr, .size = 1},
										   .type   = editor_input_field_field_type_e::string,
									   },
								   .callbacks =
									   {
										   .edited	  = on_hierarchy_search_edited,
										   .user_data = this,
									   },
								   .placeholder = "Search widgets...",
							   });

		ui::layout_in_t& search_in = tree.in(_hierarchy_search.get_root());
		search_in.size_mode_x	   = ui::axis_mode_e::fill;
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value.y	   = 0.5f;
		search_in.anchor_y		   = ui::anchor_e::center;

		_hierarchy_scroll = ui.allocate_widget();
		ui.set_widget_debug_name(_hierarchy_scroll, "widget_hierarchy_scroll");
		tree.attach(_left_pane, _hierarchy_scroll);

		ui::layout_in_t& scroll_in = tree.in(_hierarchy_scroll);
		scroll_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_focusable | ui::wf_scroll_y;
		scroll_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;
		scroll_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		scroll_in.size_mode_y	   = ui::axis_mode_e::fill;
		scroll_in.size_value	   = {1.0f, 1.0f};

		_hierarchy_list = ui.allocate_widget();
		ui.set_widget_debug_name(_hierarchy_list, "widget_hierarchy_list");
		tree.attach(_hierarchy_scroll, _hierarchy_list);
		tree.draw_order(_hierarchy_list) = tree.draw_order_const(_hierarchy_scroll) + 1;

		ui::layout_in_t& list_in = tree.in(_hierarchy_list);
		list_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		list_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		list_in.size_value		 = {1.0f, 1.0f};
		list_in.flow			 = ui::flow_e::column;
		list_in.child_spacing	 = 0.0f;

		_left_scrollbar.init(ui, {.target = _hierarchy_scroll, .axes = editor_scrollbar_axis_y});

		ui::listener_bundle_t scroll_listener = {};
		scroll_listener.on_click			  = on_hierarchy_empty_click;
		scroll_listener.on_wheel			  = on_hierarchy_wheel;
		scroll_listener.on_key				  = on_hierarchy_key;
		scroll_listener.user_data			  = this;
		ui.get_input().set_listener(_hierarchy_scroll, scroll_listener);

		_hierarchy_footer = editor_misc_widgets_t::make_status_footer(ui, _left_pane, "widget_hierarchy_footer");
	}

	void editor_panel_widget_editor_t::collect_hierarchy_items(sid_t first_sibling_guid, u32 depth)
	{
		sid_t cur_guid = first_sibling_guid;

		for (size_t guard = 0; cur_guid != NULL_SID && guard < _widget_def.nodes.size(); ++guard)
		{
			const widget_node_def_t* node = _widget_def.find_node(cur_guid);

			if (node == nullptr)
				break;

			const bool	has_children = node->first_child_guid != NULL_SID;
			auto		exp_it		 = _expanded_nodes.find(node->guid);
			const bool	expanded	 = exp_it != _expanded_nodes.end() ? exp_it->second : true;
			const char* type_name	 = widget_def_t::node_type_to_display_name(node->type);
			const bool	matches		 = _hierarchy_search_text.empty() || string_util::contains_case_insensitive(node->name, std::strlen(node->name), _hierarchy_search_text.c_str(), _hierarchy_search_text.size()) ||
									   string_util::contains_case_insensitive(type_name, std::strlen(type_name), _hierarchy_search_text.c_str(), _hierarchy_search_text.size());

			if (matches)
			{
				_hierarchy_items.push_back({
					.node_guid	  = node->guid,
					.depth		  = depth,
					.type		  = node->type,
					.has_children = has_children,
					.expanded	  = expanded,
					.visible	  = (node->layout.flags & ui::wf_visible) != 0,
				});
			}

			if (has_children && (expanded || !_hierarchy_search_text.empty()))
				collect_hierarchy_items(node->first_child_guid, depth + 1);

			cur_guid = node->next_sibling_guid;
		}
	}

	void editor_panel_widget_editor_t::rebuild_hierarchy()
	{
		clear_hierarchy_rows();
		_hierarchy_dirty = false;
		_hierarchy_items.resize(0);

		collect_hierarchy_items(_widget_def.get_first_root_guid(), 0);

		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_hierarchy_rows.reserve(_hierarchy_items.size());

		ui::widget_id_t selected_row_root = NULL_WIDGET;

		for (u32 idx = 0; idx < static_cast<u32>(_hierarchy_items.size()); ++idx)
		{
			const hierarchy_item_t&	 item = _hierarchy_items[idx];
			const widget_node_def_t* node = _widget_def.find_node(item.node_guid);

			if (node == nullptr)
				continue;

			hierarchy_row_t* row = new hierarchy_row_t();
			row->owner			 = this;
			row->node_guid		 = item.node_guid;
			row->visible_index	 = idx;

			row->root = _ui->allocate_widget();
			_ui->set_widget_debug_name(row->root, "widget_hierarchy_row");
			tree.attach(_hierarchy_list, row->root);

			const f32		 indent = theme.margin_horizontal + static_cast<f32>(item.depth) * theme.indent_horizontal * 1.8f;
			ui::layout_in_t& row_in = tree.in(row->root);
			row_in.flags			= ui::wf_visible | ui::wf_input | ui::wf_focusable;
			row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			row_in.size_mode_y		= ui::axis_mode_e::fixed;
			row_in.size_value		= {1.0f, theme.item_height + 2.0f};
			row_in.flow				= ui::flow_e::row;
			row_in.child_spacing	= 4.0f;
			row_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, indent};

			const bool is_selected = is_node_selected(item.node_guid);

			if (is_selected)
			{
				if (item.node_guid == _selected_node_guid)
					selected_row_root = row->root;

				editor_misc_widgets_t::set_tree_row_background(*_ui, row->root, _hierarchy_focused ? editor_tree_row_style_e::selected_focused : editor_tree_row_style_e::selected_unfocused);
			}
			else
				editor_misc_widgets_t::set_tree_row_background(*_ui, row->root, (idx & 1u) != 0 ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even);

			ui::listener_bundle_t row_listener = {};
			row_listener.on_click			   = on_hierarchy_row_click;
			row_listener.on_double_click	   = on_hierarchy_row_double_click;
			row_listener.on_drag_begin		   = on_hierarchy_row_drag_begin;
			row_listener.on_key				   = on_hierarchy_row_key;
			row_listener.user_data			   = row;
			_ui->get_input().set_listener(row->root, row_listener);

			const u32 child_order = tree.draw_order_const(row->root) + 1;

			row->fold_button = _ui->allocate_widget();
			_ui->set_widget_debug_name(row->fold_button, "widget_hierarchy_fold");
			tree.attach(row->root, row->fold_button);
			tree.draw_order(row->fold_button) = child_order;

			ui::layout_in_t& fold_in = tree.in(row->fold_button);
			fold_in.flags			 = item.has_children ? static_cast<u16>(ui::wf_visible | ui::wf_input) : ui::wf_visible;
			fold_in.size_mode_x		 = ui::axis_mode_e::fixed;
			fold_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
			fold_in.size_value		 = {14.0f, 1.0f};

			if (item.has_children)
			{
				ui::listener_bundle_t fold_listener = {};
				fold_listener.on_click				= on_hierarchy_fold_click;
				fold_listener.user_data				= row;
				_ui->get_input().set_listener(row->fold_button, fold_listener);
			}

			row->fold_icon = _ui->allocate_widget();
			_ui->set_widget_debug_name(row->fold_icon, "widget_hierarchy_fold_icon");
			tree.attach(row->fold_button, row->fold_icon);
			tree.draw_order(row->fold_icon) = child_order;

			ui::layout_in_t& fold_icon_in = tree.in(row->fold_icon);
			fold_icon_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
			fold_icon_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			fold_icon_in.pos_value		  = {0.5f, 0.5f};
			fold_icon_in.anchor_x		  = ui::anchor_e::center;
			fold_icon_in.anchor_y		  = ui::anchor_e::center;

			editor_misc_widgets_t::set_tree_fold_icon(*_ui, row->fold_icon, item.has_children, item.expanded, is_selected ? theme.color_text0 : theme.color_text1);

			const ui::widget_id_t label_clip = _ui->allocate_widget();
			_ui->set_widget_debug_name(label_clip, "widget_hierarchy_label_clip");
			tree.attach(row->root, label_clip);

			ui::layout_in_t& clip_in = tree.in(label_clip);
			clip_in.size_mode_x		 = ui::axis_mode_e::fill;
			clip_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
			clip_in.size_value		 = {1.0f, 1.0f};
			clip_in.child_clip_mode	 = ui::clip_mode_e::cpu_rect;

			row->label = _ui->allocate_widget();
			_ui->set_widget_debug_name(row->label, "widget_hierarchy_label");
			tree.attach(label_clip, row->label);
			tree.draw_order(row->label) = child_order;

			ui::layout_in_t& label_in = tree.in(row->label);
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;

			string_t display_text = widget_def_t::node_type_to_short_tag(item.type);
			display_text += " ";
			display_text += node->name[0] != '\0' ? node->name : "unnamed";

			_ui->set_widget_text(row->label, display_text.c_str());
			paint.set_text(row->label,
						   _ui->widget_text(row->label),
						   _ui->widget_text_len(row->label),
						   {
							   .font		= theme.font_default,
							   .color		= item.visible ? (is_selected ? theme.color_text0 : theme.color_text_label) : theme.color_text_disabled,
							   .point_size	= theme.text_default_px_size,
							   .spacing		= 0,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });

			row->vis_button = new editor_icon_button_t();

			row->vis_button->init(*_ui,
								  row->root,
								  {
									  .icon_color = item.visible ? theme.color_text1 : theme.color_text_disabled,
									  .icon		  = item.visible ? ICON_EYE : ICON_EYE_CROSS,
									  .tooltip	  = item.visible ? "Hide widget" : "Show widget",
									  .on_clicked = on_hierarchy_vis_click,
									  .user_data  = row,
									  .size		  = theme.item_height - 2.0f,
									  .icon_size  = theme.icon_default_px_size,
									  .style	  = editor_icon_button_style_e::toolbar,
								  });

			ui::layout_in_t& vis_in = tree.in(row->vis_button->get_root());
			vis_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			vis_in.pos_value.y		= 0.5f;
			vis_in.anchor_y			= ui::anchor_e::center;

			_hierarchy_rows.push_back(row);
		}

		const u32 total_count	= static_cast<u32>(_widget_def.nodes.size());
		char	  left_buf[64]	= {};
		char	  right_buf[64] = {};
		std::snprintf(left_buf, sizeof(left_buf), "%u %s", total_count, total_count == 1 ? "widget" : "widgets");
		std::snprintf(right_buf, sizeof(right_buf), "%u selected", static_cast<u32>(_selected_node_guids.size()));

		_ui->set_widget_text(_hierarchy_footer.left_label, left_buf);
		_ui->set_widget_text(_hierarchy_footer.right_label, right_buf);

		const ui::vg_text_style_t footer_style{
			.font		 = theme.font_default,
			.color		 = theme.color_text1,
			.point_size	 = theme.text_small_px_size,
			.spacing	 = 0,
			.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
		};

		paint.set_text(_hierarchy_footer.left_label, _ui->widget_text(_hierarchy_footer.left_label), _ui->widget_text_len(_hierarchy_footer.left_label), footer_style);
		paint.set_text(_hierarchy_footer.right_label, _ui->widget_text(_hierarchy_footer.right_label), _ui->widget_text_len(_hierarchy_footer.right_label), footer_style);

		if (_hierarchy_focused && !_hierarchy_search.is_editing() && !_ui->get_input().is_popup_scope_active())
			_ui->get_input().set_focus(selected_row_root != NULL_WIDGET ? selected_row_root : _hierarchy_scroll, false);
	}

	void editor_panel_widget_editor_t::refresh_hierarchy_selection_visuals()
	{
		if (_ui == nullptr || _hierarchy_dirty)
			return;

		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		for (size_t i = 0; i < _hierarchy_rows.size() && i < _hierarchy_items.size(); ++i)
		{
			const hierarchy_row_t*	row			= _hierarchy_rows[i];
			const hierarchy_item_t& item		= _hierarchy_items[i];
			const bool				is_selected = is_node_selected(item.node_guid);

			if (is_selected)
				editor_misc_widgets_t::set_tree_row_background(*_ui, row->root, _hierarchy_focused ? editor_tree_row_style_e::selected_focused : editor_tree_row_style_e::selected_unfocused);
			else
				editor_misc_widgets_t::set_tree_row_background(*_ui, row->root, (row->visible_index & 1u) != 0 ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even);

			editor_misc_widgets_t::set_tree_fold_icon(*_ui, row->fold_icon, item.has_children, item.expanded, is_selected ? theme.color_text0 : theme.color_text1);

			paint.set_text(row->label,
						   _ui->widget_text(row->label),
						   _ui->widget_text_len(row->label),
						   {
							   .font		= theme.font_default,
							   .color		= item.visible ? (is_selected ? theme.color_text0 : theme.color_text_label) : theme.color_text_disabled,
							   .point_size	= theme.text_default_px_size,
							   .spacing		= 0,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
		}

		char right_buf[64] = {};
		std::snprintf(right_buf, sizeof(right_buf), "%u selected", static_cast<u32>(_selected_node_guids.size()));
		_ui->set_widget_text(_hierarchy_footer.right_label, right_buf);

		const ui::vg_text_style_t footer_style{
			.font		 = theme.font_default,
			.color		 = theme.color_text1,
			.point_size	 = theme.text_small_px_size,
			.spacing	 = 0,
			.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
		};

		paint.set_text(_hierarchy_footer.right_label, _ui->widget_text(_hierarchy_footer.right_label), _ui->widget_text_len(_hierarchy_footer.right_label), footer_style);
	}

	void editor_panel_widget_editor_t::clear_hierarchy_rows()
	{
		for (hierarchy_row_t* row : _hierarchy_rows)
		{
			row->vis_button->uninit();
			delete row->vis_button;
			_ui->deallocate_widget(row->root);
			delete row;
		}

		_hierarchy_rows.resize(0);
	}

	void editor_panel_widget_editor_t::open_hierarchy_context_menu(const vec2f_t& pos, sid_t target_node_guid)
	{
		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_context_node_guid = target_node_guid;

		const editor_action_menu_row_desc_t* rows  = target_node_guid != NULL_SID ? HIERARCHY_ROW_MENU_ROWS : HIERARCHY_EMPTY_MENU_ROWS;
		const u16							 count = target_node_guid != NULL_SID ? static_cast<u16>(std::size(HIERARCHY_ROW_MENU_ROWS)) : static_cast<u16>(std::size(HIERARCHY_EMPTY_MENU_ROWS));

		menu->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = rows,
			.command_fn		   = on_hierarchy_context_command,
			.command_user_data = this,
			.pos			   = pos,
			.row_count		   = count,
		});
	}

	void editor_panel_widget_editor_t::handle_hierarchy_context_command(u16 command)
	{
		switch (static_cast<widget_hierarchy_cmd_e>(command))
		{
		case whc_create_container:
			create_node(widget_node_type_e::container, _context_node_guid);
			return;
		case whc_create_rect:
			create_node(widget_node_type_e::rect, _context_node_guid);
			return;
		case whc_create_text:
			create_node(widget_node_type_e::text, _context_node_guid);
			return;
		case whc_create_image:
			create_node(widget_node_type_e::image, _context_node_guid);
			return;
		case whc_create_button:
			create_node(widget_node_type_e::button, _context_node_guid);
			return;
		case whc_create_checkbox:
			create_node(widget_node_type_e::checkbox, _context_node_guid);
			return;
		case whc_create_slider:
			create_node(widget_node_type_e::slider, _context_node_guid);
			return;
		case whc_create_progress:
			create_node(widget_node_type_e::progress_bar, _context_node_guid);
			return;
		case whc_create_scroll:
			create_node(widget_node_type_e::scroll_area, _context_node_guid);
			return;
		case whc_rename:
			request_rename_node(_context_node_guid);
			return;
		case whc_duplicate:
			if (is_node_selected(_context_node_guid) && _selected_node_guids.size() > 1)
				duplicate_selected_nodes();
			else
				duplicate_node(_context_node_guid);
			return;
		case whc_move_up:
			move_node_sibling(_context_node_guid, -1);
			return;
		case whc_move_down:
			move_node_sibling(_context_node_guid, 1);
			return;
		case whc_toggle_visible:
			toggle_selected_visibility(_context_node_guid);
			return;
		case whc_delete:
			if (is_node_selected(_context_node_guid) && _selected_node_guids.size() > 1)
				delete_selected_nodes();
			else
				delete_node(_context_node_guid);
			return;
		default:
			return;
		}
	}

	void editor_panel_widget_editor_t::request_rename_node(sid_t node_guid)
	{
		const widget_node_def_t* node = _widget_def.find_node(node_guid);

		if (node == nullptr)
			return;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		vec2f_t pos	  = _ui->get_tree().out(_hierarchy_scroll).pos + vec2f_t{16.0f, 16.0f};
		f32		width = 180.0f;

		for (const hierarchy_row_t* row : _hierarchy_rows)
		{
			if (row->node_guid == node_guid)
			{
				const ui::layout_out_t& row_out	  = _ui->get_tree().out(row->root);
				const ui::layout_out_t& label_out = _ui->get_tree().out(row->label);
				pos								  = {label_out.pos.x, row_out.pos.y};
				width							  = math::max(140.0f, row_out.size.x - (label_out.pos.x - row_out.pos.x) - 24.0f);
				break;
			}
		}

		_rename_node_guid = node_guid;

		if (editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui); menu != nullptr)
			menu->close_action_menu();

		popup->request_input_popup({
			.submitted	 = on_rename_submitted,
			.user_data	 = this,
			.text		 = node->name,
			.placeholder = "Widget name",
			.pos		 = pos,
			.width		 = width,
		});
	}

	void editor_panel_widget_editor_t::on_hierarchy_search_edited(void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->_hierarchy_dirty = true;
	}

	void editor_panel_widget_editor_t::on_hierarchy_row_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		hierarchy_row_t& row = *static_cast<hierarchy_row_t*>(user_data);

		if (btn == ui::mouse_button_e::right)
		{
			if (!row.owner->is_node_selected(row.node_guid))
				row.owner->select_node(row.node_guid, true);

			row.owner->open_hierarchy_context_menu(pos, row.node_guid);
			return;
		}

		if (btn != ui::mouse_button_e::left)
			return;

		const bool ctrl	 = process::is_key_down(static_cast<u16>(input_code::key_lctrl)) || process::is_key_down(static_cast<u16>(input_code::key_rctrl));
		const bool shift = process::is_key_down(static_cast<u16>(input_code::key_lshift)) || process::is_key_down(static_cast<u16>(input_code::key_rshift));

		if (shift)
			row.owner->select_node_range(row.node_guid, true);
		else if (ctrl)
			row.owner->toggle_node_selection(row.node_guid, true);
		else
			row.owner->select_node(row.node_guid, true);
	}

	void editor_panel_widget_editor_t::on_hierarchy_row_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		hierarchy_row_t&		 row  = *static_cast<hierarchy_row_t*>(user_data);
		const widget_node_def_t* node = row.owner->_widget_def.find_node(row.node_guid);

		if (node != nullptr && node->first_child_guid != NULL_SID)
		{
			auto	   it							  = row.owner->_expanded_nodes.find(row.node_guid);
			const bool expanded						  = it != row.owner->_expanded_nodes.end() ? it->second : true;
			row.owner->_expanded_nodes[row.node_guid] = !expanded;
			row.owner->_hierarchy_dirty				  = true;
		}
	}

	void editor_panel_widget_editor_t::on_hierarchy_fold_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		hierarchy_row_t& row					  = *static_cast<hierarchy_row_t*>(user_data);
		auto			 it						  = row.owner->_expanded_nodes.find(row.node_guid);
		const bool		 expanded				  = it != row.owner->_expanded_nodes.end() ? it->second : true;
		row.owner->_expanded_nodes[row.node_guid] = !expanded;
		row.owner->_hierarchy_dirty				  = true;
	}

	void editor_panel_widget_editor_t::on_hierarchy_vis_click(bool toggled, void* user_data)
	{
		hierarchy_row_t& row = *static_cast<hierarchy_row_t*>(user_data);
		row.owner->toggle_node_visibility(row.node_guid);
	}

	void editor_panel_widget_editor_t::on_hierarchy_empty_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (btn == ui::mouse_button_e::right)
			panel.open_hierarchy_context_menu(pos, NULL_SID);
		else if (btn == ui::mouse_button_e::left)
			panel.select_node(NULL_SID, true);
	}

	void editor_panel_widget_editor_t::on_hierarchy_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->_left_scrollbar.scroll_y(delta);
	}

	void editor_panel_widget_editor_t::on_hierarchy_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action != ui::key_action_e::press)
			return;

		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);
		const bool					  ctrl	= process::is_key_down(static_cast<u16>(input_code::key_lctrl)) || process::is_key_down(static_cast<u16>(input_code::key_rctrl));

		if (ctrl && ev.key == static_cast<u16>(input_code::key_a))
		{
			panel.select_all_nodes();
			return;
		}

		if (panel._selected_node_guids.empty())
			return;

		if (ev.key == static_cast<u16>(input_code::key_delete))
			panel.delete_selected_nodes();
		else if (ev.key == static_cast<u16>(input_code::key_f2) && panel._selected_node_guid != NULL_SID)
			panel.request_rename_node(panel._selected_node_guid);
		else if (ctrl && ev.key == static_cast<u16>(input_code::key_d))
			panel.duplicate_selected_nodes();
	}

	void editor_panel_widget_editor_t::on_hierarchy_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		hierarchy_row_t& row = *static_cast<hierarchy_row_t*>(user_data);
		on_hierarchy_key(router, id, ev, row.owner);
	}

	void editor_panel_widget_editor_t::on_hierarchy_context_command(u16 command, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_hierarchy_context_command(command);
	}

	void editor_panel_widget_editor_t::on_rename_submitted(const char* value, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);
		panel.rename_node(panel._rename_node_guid, value);
		panel._rename_node_guid = NULL_SID;
	}

	void editor_panel_widget_editor_t::on_hierarchy_row_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		hierarchy_row_t&		 row  = *static_cast<hierarchy_row_t*>(user_data);
		const widget_node_def_t* node = row.owner->_widget_def.find_node(row.node_guid);

		if (node == nullptr)
			return;

		row.owner->_drag_payload_node_guid = row.node_guid;
		editor_app_t::get().create_payload(node->name[0] != '\0' ? node->name : "Widget", editor_payload_type_e::widget_node, row.owner);
	}

	bool editor_panel_widget_editor_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (payload.type != editor_payload_type_e::widget_node || payload.user_ptr != &panel || panel._drag_payload_node_guid == NULL_SID)
			return false;

		const sid_t dragged_guid	  = panel._drag_payload_node_guid;
		panel._drag_payload_node_guid = NULL_SID;

		if (panel._ui == nullptr || panel._hierarchy_scroll == NULL_WIDGET)
			return false;

		const vec2f_t			mouse	   = panel._ui->get_input().get_mouse_position();
		const ui::layout_out_t& scroll_out = panel._ui->get_tree().out(panel._hierarchy_scroll);

		if (mouse.x < scroll_out.pos.x || mouse.x > scroll_out.pos.x + scroll_out.size.x || mouse.y < scroll_out.pos.y || mouse.y > scroll_out.pos.y + scroll_out.size.y)
			return false;

		for (const hierarchy_row_t* row : panel._hierarchy_rows)
		{
			const ui::layout_out_t& out = panel._ui->get_tree().out(row->root);

			if (mouse.x >= out.pos.x && mouse.x <= out.pos.x + out.size.x && mouse.y >= out.pos.y && mouse.y <= out.pos.y + out.size.y)
			{
				panel.reparent_selected_nodes(dragged_guid, row->node_guid);
				return true;
			}
		}

		panel.reparent_selected_nodes(dragged_guid, NULL_SID);
		return true;
	}
}
