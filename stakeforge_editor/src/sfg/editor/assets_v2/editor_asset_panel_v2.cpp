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

#include "editor/assets_v2/editor_asset_panel_v2.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		constexpr f32 ASSETS_V2_SPLIT_BORDER_THICKNESS_MULT = 2.0f;

		const editor_dropdown_item_t ASSETS_V2_TYPE_ITEMS[] = {
			{.text = "All", .value = 0},
		};

		const editor_dropdown_item_t ASSETS_V2_ITEM_STYLE_ITEMS[] = {
			{.text = "Grid", .value = 0},
			{.text = "List", .value = 1},
		};
	}

	editor_asset_panel_v2_t::editor_asset_panel_v2_t()
	{
		set_type(editor_panel_type_e::assets_v2);
		set_title(editor_panel_type_to_string(editor_panel_type_e::assets_v2));
		set_icon(ICON_FILE);
	}

	void editor_asset_panel_v2_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::row;
		root_in.child_spacing	 = 0.0f;

		_left_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane, "assets_v2_left_pane");
		tree.attach(_root, _left_pane);

		ui::layout_in_t& left_pane_in = tree.in(_left_pane);
		left_pane_in.flow			  = ui::flow_e::column;
		left_pane_in.child_spacing	  = 0.0f;
		left_pane_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		left_pane_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		left_pane_in.size_value		  = {_pane_split, 1.0f};

		_left_pane_top_row = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_top_row, "assets_v2_left_pane_top_row");
		tree.attach(_left_pane, _left_pane_top_row);

		ui::layout_in_t& top_row_in = tree.in(_left_pane_top_row);
		top_row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_row_in.size_mode_y		= ui::axis_mode_e::fixed;
		top_row_in.size_value		= {1.0f, theme.item_area_height};
		top_row_in.flow				= ui::flow_e::row;
		top_row_in.child_spacing	= theme.item_spacing;
		top_row_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		editor_icon_button_config_t filter_button_config = {};
		filter_button_config.frame_color				 = {0.0f, 0.0f, 0.0f, 0.0f};
		filter_button_config.outline_color				 = vec4f_t::zero;
		filter_button_config.toggled_frame_color		 = theme.color_frame;
		filter_button_config.toggled_outline_color		 = theme.color_outline_light;
		filter_button_config.hover_color				 = theme.color_panel_light;
		filter_button_config.toggled_hover_color		 = theme.color_panel_light;
		filter_button_config.press_color				 = theme.color_frame;
		filter_button_config.icon						 = ICON_FILTER;
		filter_button_config.toggled_icon				 = ICON_FILTER;
		filter_button_config.icon_color					 = theme.color_text0;
		filter_button_config.disabled_color				 = theme.color_text_disabled;
		filter_button_config.tooltip					 = "Filter";
		filter_button_config.size						 = theme.item_height;
		filter_button_config.icon_size					 = theme.text_default_px_size;
		filter_button_config.rounding					 = theme.item_rounding;
		_filter_button.init(ui, _left_pane_top_row, filter_button_config);

		editor_icon_button_config_t import_button_config = filter_button_config;
		import_button_config.icon						 = ICON_IMPORT;
		import_button_config.toggled_icon				 = ICON_IMPORT;
		import_button_config.tooltip					 = "Import";
		_import_button.init(ui, _left_pane_top_row, import_button_config);

		u8*							search_field  = reinterpret_cast<u8*>(&_search_str);
		editor_input_field_config_t search_config = {};
		search_config.placeholder				  = "Search";
		search_config.field						  = {
			.fields = {.data = &search_field, .size = 1},
			.type	= editor_input_field_field_type_e::string,
		};
		_search_input.init(ui, _left_pane_top_row, search_config);

		ui::layout_in_t& search_in = tree.in(_search_input.get_root());
		search_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value		   = {1.0f, 0.5f};
		search_in.anchor_x		   = ui::anchor_e::end;
		search_in.anchor_y		   = ui::anchor_e::center;
		search_in.size_mode_x	   = ui::axis_mode_e::fill;
		search_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_in.size_value	   = {1.0f, theme.item_height};

		_left_pane_body = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_body, "assets_v2_left_pane_body");
		tree.attach(_left_pane, _left_pane_body);

		ui::layout_in_t& left_body_in = tree.in(_left_pane_body);
		left_body_in.flags |= ui::wf_scroll_y;
		left_body_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		left_body_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
		left_body_in.size_mode_y	 = ui::axis_mode_e::fill;
		left_body_in.size_value		 = {1.0f, 1.0f};
		left_body_in.flow			 = ui::flow_e::column;
		left_body_in.child_spacing	 = 0.0f;
		left_body_in.child_margins	 = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, 0.0f};

		ui::vg_rect_paint_t left_body_rect = {};
		left_body_rect.fill_color_a		   = theme.color_frame;
		left_body_rect.fill_color_b		   = theme.color_frame;
		paint.set_rect(_left_pane_body, left_body_rect);

		editor_scrollbar_config_t left_scrollbar_config = {};
		left_scrollbar_config.target					= _left_pane_body;
		left_scrollbar_config.axes						= editor_scrollbar_axis_y;
		_left_scrollbar.init(ui, left_scrollbar_config);

		editor_split_border_t::config_t split_config = {};
		split_config.direction						 = editor_split_border_direction_e::horizontal;
		_split_border.init(ui, _root, split_config);

		ui::layout_in_t& border_in = tree.in(_split_border.get_root());
		border_in.size_mode_x	   = ui::axis_mode_e::fixed;
		border_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		border_in.size_value	   = {theme.border_thickness * ASSETS_V2_SPLIT_BORDER_THICKNESS_MULT, 1.0f};

		_body_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane, "assets_v2_body_pane");
		tree.attach(_root, _body_pane);

		ui::layout_in_t& body_pane_in = tree.in(_body_pane);
		body_pane_in.flow			  = ui::flow_e::column;
		body_pane_in.child_spacing	  = 0.0f;
		body_pane_in.child_margins	  = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};
		body_pane_in.size_mode_x	  = ui::axis_mode_e::fill;
		body_pane_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		body_pane_in.size_value		  = {1.0f, 1.0f};

		_body_pane_top = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_top, "assets_v2_body_pane_top");
		tree.attach(_body_pane, _body_pane_top);

		ui::layout_in_t& body_top_in = tree.in(_body_pane_top);
		body_top_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		body_top_in.size_mode_y		 = ui::axis_mode_e::fixed;
		body_top_in.size_value		 = {1.0f, theme.item_area_height};
		body_top_in.flow			 = ui::flow_e::row;
		body_top_in.child_spacing	 = theme.item_spacing;
		body_top_in.child_margins	 = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		_body_pane_path = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_path, "assets_v2_body_pane_path");
		tree.attach(_body_pane_top, _body_pane_path);

		ui::layout_in_t& path_in = tree.in(_body_pane_path);
		path_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		path_in.pos_value.y		 = 0.5f;
		path_in.anchor_y		 = ui::anchor_e::center;
		path_in.size_mode_x		 = ui::axis_mode_e::fixed;
		path_in.size_mode_y		 = ui::axis_mode_e::fixed;
		path_in.size_value		 = {theme.item_width * 1.5f, theme.text_default_px_size};

		ui.set_widget_text(_body_pane_path, "");
		paint.set_text(_body_pane_path,
					   ui.widget_text(_body_pane_path),
					   ui.widget_text_len(_body_pane_path),
					   {.font = theme.font_default, .color = theme.color_text1, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		_body_pane_top_divider = editor_dividers_t::add_divider_hor(ui, _body_pane, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_body_pane_top_divider, "assets_v2_body_pane_top_divider");

		_body_pane_mid = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_mid, "assets_v2_body_pane_mid");
		tree.attach(_body_pane, _body_pane_mid);

		ui::layout_in_t& body_mid_in = tree.in(_body_pane_mid);
		body_mid_in.flags |= ui::wf_input | ui::wf_scroll_y;
		body_mid_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		body_mid_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		body_mid_in.size_mode_y		= ui::axis_mode_e::fill;
		body_mid_in.size_value		= {1.0f, 1.0f};
		body_mid_in.flow			= ui::flow_e::column;
		body_mid_in.child_spacing	= theme.item_spacing * 0.5f;
		body_mid_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		ui::vg_rect_paint_t body_mid_rect = {};
		body_mid_rect.fill_color_a		  = theme.color_panel;
		body_mid_rect.fill_color_b		  = theme.color_panel;
		paint.set_rect(_body_pane_mid, body_mid_rect);

		_body_pane_divider = editor_dividers_t::add_divider_hor(ui, _body_pane, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_body_pane_divider, "assets_v2_body_pane_divider");

		_body_pane_bottom = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_bottom, "assets_v2_body_pane_bottom");
		tree.attach(_body_pane, _body_pane_bottom);

		ui::layout_in_t& body_bottom_in = tree.in(_body_pane_bottom);
		body_bottom_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		body_bottom_in.size_mode_y		= ui::axis_mode_e::fixed;
		body_bottom_in.size_value		= {1.0f, theme.item_area_height};
		body_bottom_in.flow				= ui::flow_e::row;
		body_bottom_in.child_spacing	= theme.item_spacing;
		body_bottom_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		u8*							asset_search_field	= reinterpret_cast<u8*>(&_asset_search_str);
		editor_input_field_config_t asset_search_config = {};
		asset_search_config.placeholder					= "Search";
		asset_search_config.field						= {
			.fields = {.data = &asset_search_field, .size = 1},
			.type	= editor_input_field_field_type_e::string,
		};
		_asset_search_input.init(ui, _body_pane_bottom, asset_search_config);

		ui::layout_in_t& asset_search_in = tree.in(_asset_search_input.get_root());
		asset_search_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		asset_search_in.pos_value.y		 = 0.5f;
		asset_search_in.anchor_y		 = ui::anchor_e::center;
		asset_search_in.size_mode_x		 = ui::axis_mode_e::fill;
		asset_search_in.size_mode_y		 = ui::axis_mode_e::fixed;
		asset_search_in.size_value		 = {1.0f, theme.item_height};

		_body_pane_controls = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_controls, "assets_v2_body_pane_controls");
		tree.attach(_body_pane_bottom, _body_pane_controls);

		ui::layout_in_t& controls_in = tree.in(_body_pane_controls);
		controls_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		controls_in.pos_value.y		 = 0.5f;
		controls_in.anchor_y		 = ui::anchor_e::center;
		controls_in.size_mode_x		 = ui::axis_mode_e::fixed;
		controls_in.size_mode_y		 = ui::axis_mode_e::fixed;
		controls_in.flow			 = ui::flow_e::row;
		controls_in.child_spacing	 = theme.item_spacing;
		controls_in.anchor_x		 = ui::anchor_e::end;
		controls_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		controls_in.pos_value.x		 = 1.0f;
		controls_in.size_value		 = {theme.item_width * 2.0f + theme.item_height * 2.0f + theme.item_spacing * 3.0f, theme.item_height};

		editor_icon_button_config_t show_file_assets_config = filter_button_config;
		show_file_assets_config.icon						= ICON_FILE;
		show_file_assets_config.toggled_icon				= ICON_FILE;
		show_file_assets_config.tooltip						= "Show File Assets";
		show_file_assets_config.toggle_enabled				= true;
		_show_file_assets_button.init(ui, _body_pane_controls, show_file_assets_config);

		editor_icon_button_config_t asset_favourites_only_config = filter_button_config;
		asset_favourites_only_config.icon						 = ICON_STAR;
		asset_favourites_only_config.toggled_icon				 = ICON_STAR;
		asset_favourites_only_config.icon_color					 = theme.color_accent1;
		asset_favourites_only_config.tooltip					 = "Show Only Favourites";
		asset_favourites_only_config.toggle_enabled				 = true;
		_asset_favourites_only_button.init(ui, _body_pane_controls, asset_favourites_only_config);

		const editor_dropdown_config_t asset_type_config{
			.items		 = ASSETS_V2_TYPE_ITEMS,
			.item_count	 = static_cast<u16>(sizeof(ASSETS_V2_TYPE_ITEMS) / sizeof(ASSETS_V2_TYPE_ITEMS[0])),
			.width		 = editor_dropdown_width_e::fixed,
			.pos_y		 = editor_dropdown_pos_y_e::center,
			.fixed_width = theme.item_width,
		};
		_asset_type_dropdown.init(ui, _body_pane_controls, asset_type_config);

		editor_dropdown_config_t item_style_config = {};
		item_style_config.items					   = ASSETS_V2_ITEM_STYLE_ITEMS;
		item_style_config.item_count			   = static_cast<u16>(sizeof(ASSETS_V2_ITEM_STYLE_ITEMS) / sizeof(ASSETS_V2_ITEM_STYLE_ITEMS[0]));
		item_style_config.width					   = editor_dropdown_width_e::fixed;
		item_style_config.pos_y					   = editor_dropdown_pos_y_e::center;
		item_style_config.fixed_width			   = theme.item_width;
		_item_style_dropdown.init(ui, _body_pane_controls, item_style_config);

		_body_pane_bottom_divider = editor_dividers_t::add_divider_hor(ui, _body_pane, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_body_pane_bottom_divider, "assets_v2_body_pane_bottom_divider");

		editor_scrollbar_config_t right_scrollbar_config = {};
		right_scrollbar_config.target					 = _body_pane_mid;
		right_scrollbar_config.axes						 = editor_scrollbar_axis_y;
		_right_scrollbar.init(ui, right_scrollbar_config);
	}

	void editor_asset_panel_v2_t::uninit()
	{
		_search_input.uninit();
		_filter_button.uninit();
		_import_button.uninit();
		_show_file_assets_button.uninit();
		_asset_favourites_only_button.uninit();
		_asset_search_input.uninit();
		_asset_type_dropdown.uninit();
		_item_style_dropdown.uninit();
		_split_border.uninit();
		_left_scrollbar.uninit();
		_right_scrollbar.uninit();
		_ui->deallocate_widget(_left_pane);
		_ui->deallocate_widget(_body_pane);

		_search_str.resize(0);
		_asset_search_str.resize(0);

		_left_pane				  = NULL_WIDGET;
		_left_pane_top_row		  = NULL_WIDGET;
		_left_pane_body			  = NULL_WIDGET;
		_body_pane				  = NULL_WIDGET;
		_body_pane_top			  = NULL_WIDGET;
		_body_pane_top_divider	  = NULL_WIDGET;
		_body_pane_mid			  = NULL_WIDGET;
		_body_pane_divider		  = NULL_WIDGET;
		_body_pane_bottom		  = NULL_WIDGET;
		_body_pane_bottom_divider = NULL_WIDGET;
		_body_pane_path			  = NULL_WIDGET;
		_body_pane_controls		  = NULL_WIDGET;

		editor_panel_t::uninit();
	}
}
