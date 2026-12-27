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

#include "editor/ui/panels/editor_panel_assets.hpp"
#include "editor/assets/editor_asset_creator.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_modal_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/animation_library/editor_panel_animation_library.hpp"
#include "editor/ui/panels/editor_panel_animation.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/ui/panels/editor_panel_ragdoll_viewer.hpp"
#include "editor/ui/panels/editor_panel_skeleton_viewer.hpp"
#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widget_thumbnail.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_hash_map.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace sfg
{
	namespace
	{
		constexpr f32 ASSETS_SPLIT_BORDER_THICKNESS_MULT = 2.0f;
		constexpr f32 ASSETS_FOLDER_INDENT_MULT			 = 2.0f;
		constexpr f32 ASSETS_PANE_SPLIT_MIN				 = 0.12f;
		constexpr f32 ASSETS_PANE_SPLIT_MAX				 = 0.7f;
		constexpr u32 ASSETS_IMPORT_FILE_MAX			 = 256;

		enum assets_folder_menu_cmd_e : u16
		{
			assets_cmd_create_folder = 1,
			assets_cmd_import,
			assets_cmd_rename_folder,
			assets_cmd_duplicate_folder,
			assets_cmd_delete_folder,
			assets_cmd_toggle_favourite,
			assets_cmd_open_folder_os,
			assets_cmd_create_asset_first = 100,
		};

		enum assets_item_menu_cmd_e : u16
		{
			assets_item_cmd_rename = 1,
			assets_item_cmd_duplicate,
			assets_item_cmd_delete,
			assets_item_cmd_toggle_favourite,
			assets_item_cmd_create_ragdoll,
			assets_item_cmd_open_os,
		};

		const editor_dropdown_item_t ASSETS_ITEM_STYLE_ITEMS[] = {
			{.text = "Grid", .value = 0},
			{.text = "List", .value = 1},
		};

		void copy_title(char (&dst)[64], const char* src)
		{
			if (src == nullptr)
			{
				dst[0] = '\0';
				return;
			}

			size_t i = 0;

			for (; i + 1 < sizeof(dst) && src[i] != '\0'; ++i)
				dst[i] = src[i];

			dst[i] = '\0';
		}

		void make_default_asset_name(const char* title, char (&out_name)[64])
		{
			if (title == nullptr)
			{
				out_name[0] = '\0';
				return;
			}

			size_t out_len = 0;

			for (size_t i = 0; title[i] != '\0' && out_len + 1 < sizeof(out_name); ++i)
			{
				const unsigned char c = static_cast<unsigned char>(title[i]);

				if (std::isalnum(c))
					out_name[out_len++] = static_cast<char>(std::tolower(c));
				else if (out_len > 0 && out_name[out_len - 1] != '_')
					out_name[out_len++] = '_';
			}

			while (out_len > 0 && out_name[out_len - 1] == '_')
				--out_len;

			out_name[out_len] = '\0';
		}

		string_t get_leaf_name(const string_t& relative_path)
		{
			const size_t slash = relative_path.rfind('/');

			if (slash == string_t::npos)
				return relative_path;

			return relative_path.substr(slash + 1);
		}

		string_t get_asset_display_name(const editor_asset_t& asset)
		{
			if (asset.runtime.relative_path.empty())
				return "asset";

			return file_system_t::get_filename_from_path(asset.runtime.relative_path);
		}

		bool is_hidden_folder_name(const string_t& name)
		{
			return !name.empty() && name[0] == '_';
		}

		bool contains_lowercase(const string_t& text, const string_t& needle_lower)
		{
			if (needle_lower.empty())
				return true;

			string_t lower = text;
			string_util::to_lower(lower);
			return lower.find(needle_lower) != string_t::npos;
		}
	}

	editor_panel_assets_t::editor_panel_assets_t()
	{
		set_type(EDITOR_PANEL_TYPE_ASSETS);
		refresh_title();
		set_icon(ICON_FILE);
	}

	void editor_panel_assets_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::row;
		root_in.child_spacing	 = 0.0f;

		_left_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane, "assets_left_pane");
		tree.attach(_root, _left_pane);

		ui::layout_in_t& left_pane_in = tree.in(_left_pane);
		left_pane_in.flow			  = ui::flow_e::column;
		left_pane_in.child_spacing	  = 0.0f;
		left_pane_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		left_pane_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		left_pane_in.size_value		  = {_pane_split, 1.0f};

		_left_pane_top_row = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_top_row, "assets_left_pane_top_row");
		tree.attach(_left_pane, _left_pane_top_row);

		ui::layout_in_t& top_row_in = tree.in(_left_pane_top_row);
		top_row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_row_in.size_mode_y		= ui::axis_mode_e::fixed;
		top_row_in.size_value		= {1.0f, theme.item_area_height};
		top_row_in.flow				= ui::flow_e::row;
		top_row_in.child_spacing	= theme.item_spacing;
		top_row_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		editor_icon_button_config_t toolbar_button_config = {};
		toolbar_button_config.style						  = editor_icon_button_style_e::rail;
		toolbar_button_config.size						  = theme.item_height;
		toolbar_button_config.icon_size					  = theme.icon_default_px_size;
		toolbar_button_config.user_data					  = this;

		editor_icon_button_config_t folder_favourites_only_config = toolbar_button_config;
		folder_favourites_only_config.style						  = editor_icon_button_style_e::rail_toggle;
		folder_favourites_only_config.icon						  = ICON_STAR;
		folder_favourites_only_config.toggled_icon				  = ICON_STAR;
		folder_favourites_only_config.tooltip					  = "Show Only Favourite Folders";
		folder_favourites_only_config.toggle_enabled			  = true;
		folder_favourites_only_config.toggled					  = _folder_favourites_only;
		folder_favourites_only_config.on_clicked				  = on_folder_favourites_only_pressed;
		_folder_favourites_only_button.init(ui, _left_pane_top_row, folder_favourites_only_config);

		editor_icon_button_config_t import_button_config = toolbar_button_config;
		import_button_config.icon						 = ICON_IMPORT;
		import_button_config.toggled_icon				 = ICON_IMPORT;
		import_button_config.tooltip					 = "Import";
		import_button_config.on_clicked					 = on_import_button_pressed;
		_import_button.init(ui, _left_pane_top_row, import_button_config);

		u8*							search_field  = reinterpret_cast<u8*>(&_search_str);
		editor_input_field_config_t search_config = {};
		search_config.placeholder				  = "Search";
		search_config.field						  = {
			.fields = {.data = &search_field, .size = 1},
			.type	= editor_input_field_field_type_e::string,
		};
		search_config.callbacks.edited	  = on_search_changed;
		search_config.callbacks.user_data = this;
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
		ui.set_widget_debug_name(_left_pane_body, "assets_left_pane_body");
		tree.attach(_left_pane, _left_pane_body);

		ui::layout_in_t& left_body_in = tree.in(_left_pane_body);
		left_body_in.flags |= ui::wf_input | ui::wf_scroll_y;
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
		split_config.on_drag						 = on_split_border_drag;
		split_config.user_data						 = this;
		_split_border.init(ui, _root, split_config);

		ui::layout_in_t& border_in = tree.in(_split_border.get_root());
		border_in.size_mode_x	   = ui::axis_mode_e::fixed;
		border_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		border_in.size_value	   = {theme.border_thickness * ASSETS_SPLIT_BORDER_THICKNESS_MULT, 1.0f};

		_body_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane, "assets_body_pane");
		tree.attach(_root, _body_pane);

		ui::layout_in_t& body_pane_in = tree.in(_body_pane);
		body_pane_in.flow			  = ui::flow_e::column;
		body_pane_in.child_spacing	  = 0.0f;
		body_pane_in.child_margins	  = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};
		body_pane_in.size_mode_x	  = ui::axis_mode_e::fill;
		body_pane_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		body_pane_in.size_value		  = {1.0f, 1.0f};

		_body_pane_top = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_top, "assets_body_pane_top");
		tree.attach(_body_pane, _body_pane_top);

		ui::layout_in_t& body_top_in = tree.in(_body_pane_top);
		body_top_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		body_top_in.size_mode_y		 = ui::axis_mode_e::fixed;
		body_top_in.size_value		 = {1.0f, theme.item_area_height};
		body_top_in.flow			 = ui::flow_e::row;
		body_top_in.child_spacing	 = theme.item_spacing;
		body_top_in.child_margins	 = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		_body_pane_path = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_path, "assets_body_pane_path");
		tree.attach(_body_pane_top, _body_pane_path);

		ui::layout_in_t& path_in = tree.in(_body_pane_path);
		path_in.size_mode_x		 = ui::axis_mode_e::fill;
		path_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		path_in.size_value		 = {1.0f, 1.0f};
		path_in.flow			 = ui::flow_e::row;
		path_in.child_spacing	 = theme.item_spacing;
		path_in.child_clip_mode	 = ui::clip_mode_e::cpu_rect;

		_body_pane_item_count = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_item_count, "assets_body_pane_item_count");
		tree.attach(_body_pane_top, _body_pane_item_count);

		ui::layout_in_t& count_in = tree.in(_body_pane_item_count);
		count_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		count_in.pos_value.y	  = 0.5f;
		count_in.anchor_y		  = ui::anchor_e::center;

		ui.set_widget_text(_body_pane_item_count, "0 items");

		paint.set_text(_body_pane_item_count,
					   ui.widget_text(_body_pane_item_count),
					   ui.widget_text_len(_body_pane_item_count),
					   {.font = theme.font_default_mono, .color = theme.color_text2, .point_size = theme.text_small_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		_body_pane_top_divider = editor_dividers_t::add_divider_hor(ui, _body_pane, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_body_pane_top_divider, "assets_body_pane_top_divider");

		_body_pane_mid = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_mid, "assets_body_pane_mid");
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
		ui.set_widget_debug_name(_body_pane_divider, "assets_body_pane_divider");

		_body_pane_bottom = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_bottom, "assets_body_pane_bottom");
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
		asset_search_config.callbacks.edited	= on_asset_search_changed;
		asset_search_config.callbacks.user_data = this;
		_asset_search_input.init(ui, _body_pane_bottom, asset_search_config);

		ui::layout_in_t& asset_search_in = tree.in(_asset_search_input.get_root());
		asset_search_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		asset_search_in.pos_value.y		 = 0.5f;
		asset_search_in.anchor_y		 = ui::anchor_e::center;
		asset_search_in.size_mode_x		 = ui::axis_mode_e::fill;
		asset_search_in.size_mode_y		 = ui::axis_mode_e::fixed;
		asset_search_in.size_value		 = {1.0f, theme.item_height};

		_body_pane_controls = ui.allocate_widget();
		ui.set_widget_debug_name(_body_pane_controls, "assets_body_pane_controls");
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

		editor_icon_button_config_t show_file_assets_config = toolbar_button_config;
		show_file_assets_config.style						= editor_icon_button_style_e::rail_toggle;
		show_file_assets_config.icon						= ICON_FILE;
		show_file_assets_config.toggled_icon				= ICON_FILE;
		show_file_assets_config.tooltip						= "Show Source Files";
		show_file_assets_config.toggle_enabled				= true;
		show_file_assets_config.toggled						= _show_file_assets;
		show_file_assets_config.on_clicked					= on_show_file_assets_pressed;
		_show_file_assets_button.init(ui, _body_pane_controls, show_file_assets_config);

		editor_icon_button_config_t asset_favourites_only_config = toolbar_button_config;
		asset_favourites_only_config.style						 = editor_icon_button_style_e::rail_toggle;
		asset_favourites_only_config.icon						 = ICON_STAR;
		asset_favourites_only_config.toggled_icon				 = ICON_STAR;
		asset_favourites_only_config.tooltip					 = "Show Only Favourites";
		asset_favourites_only_config.toggle_enabled				 = true;
		asset_favourites_only_config.toggled					 = _asset_favourites_only;
		asset_favourites_only_config.on_clicked					 = on_asset_favourites_only_pressed;
		_asset_favourites_only_button.init(ui, _body_pane_controls, asset_favourites_only_config);

		const editor_dropdown_config_t asset_type_config{
			.selected		 = get_selected_asset_type,
			.pressed		 = on_asset_type_pressed,
			.build_title	 = build_asset_type_title,
			.on_open		 = on_asset_type_dropdown_open,
			.user_data		 = this,
			.title_user_data = this,
			.width			 = editor_dropdown_width_e::fixed,
			.pos_y			 = editor_dropdown_pos_y_e::center,
			.fixed_width	 = theme.item_width,
		};
		_asset_type_dropdown.init(ui, _body_pane_controls, asset_type_config);

		editor_dropdown_config_t item_style_config = {};
		item_style_config.items					   = ASSETS_ITEM_STYLE_ITEMS;
		item_style_config.item_count			   = static_cast<u16>(sizeof(ASSETS_ITEM_STYLE_ITEMS) / sizeof(ASSETS_ITEM_STYLE_ITEMS[0]));
		item_style_config.selected				   = get_selected_item_style;
		item_style_config.pressed				   = on_item_style_pressed;
		item_style_config.user_data				   = this;
		item_style_config.width					   = editor_dropdown_width_e::fixed;
		item_style_config.pos_y					   = editor_dropdown_pos_y_e::center;
		item_style_config.fixed_width			   = theme.item_width;
		_item_style_dropdown.init(ui, _body_pane_controls, item_style_config);

		_body_pane_bottom_divider = editor_dividers_t::add_divider_hor(ui, _body_pane, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_body_pane_bottom_divider, "assets_body_pane_bottom_divider");

		editor_scrollbar_config_t right_scrollbar_config = {};
		right_scrollbar_config.target					 = _body_pane_mid;
		right_scrollbar_config.axes						 = editor_scrollbar_axis_y;
		_right_scrollbar.init(ui, right_scrollbar_config);

		ui::listener_bundle_t body_pane_listener = {};
		body_pane_listener.user_data			 = this;
		body_pane_listener.on_click				 = on_body_pane_clicked;
		body_pane_listener.on_wheel				 = on_pane_wheel;
		body_pane_listener.on_key				 = on_pane_key;
		body_pane_listener.on_focus_gain		 = on_focus_gain;
		body_pane_listener.on_focus_lose		 = on_focus_lose;
		ui.get_input().set_listener(_body_pane_mid, body_pane_listener);

		ui::listener_bundle_t left_pane_listener = body_pane_listener;
		left_pane_listener.on_click				 = on_left_pane_clicked;
		ui.get_input().set_listener(_left_pane_body, left_pane_listener);
		ui.set_pre_layout_tick(_body_pane_mid, on_body_pane_tick, this);

		_selected_folder_guid	 = NULL_SID;
		_folder_selection_anchor = NULL_SID;

		editor_payload_controller_t::get().register_listener(on_payload_drop, on_payload_tick, on_payload_end, this);
		_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);
		_folders_dirty	 = true;
		_grid_dirty		 = true;

		refresh_folder_rows();
	}

	void editor_panel_assets_t::uninit()
	{
		editor_payload_controller_t::get().unregister_listener(this);

		if (!_action_listener.is_null())
		{
			editor_asset_manager_t::get().get_operations().remove_action_listener(_action_listener);
			_action_listener = {};
		}

		clear_asset_grid(false);

		_action_menu_rows.clear();
		_create_menu_rows.clear();
		_create_menu_subrows.clear();
		_create_menu_entries.clear();
		_asset_type_filter_ids.clear();
		_body_pane_path_widgets.clear();
		_folder_rows.clear();
		_expanded_folder_guids.clear();
		_selected_folder_guids.clear();
		_selected_asset_guids.clear();
		_selected_source_guids.clear();
		_payload_asset_guids.clear();
		_payload_folder_guids.clear();
		_pending_prefabs.clear();
		_payload_asset_guid		   = NULL_SID;
		_payload_folder_guid	   = NULL_SID;
		_drop_target_folder_guid   = NULL_SID;
		_rename_target_guid		   = NULL_SID;
		_pending_focus_asset_guid  = NULL_SID;
		_pending_scroll_asset_guid = NULL_SID;
		_drop_target_root		   = false;
		_pending_create_entry	   = -1;
		_pending_import_command	   = 0;
		_pending_create_folder	   = false;
		_pending_rename_folder	   = false;
		_pending_rename_asset	   = false;
		clear_pending_import();

		_search_input.uninit();
		_folder_favourites_only_button.uninit();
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
		_search_str_lower.resize(0);
		_asset_search_str.resize(0);
		_asset_search_str_lower.resize(0);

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
		_body_pane_item_count	  = NULL_WIDGET;
		_body_pane_controls		  = NULL_WIDGET;

		editor_panel_t::uninit();
	}

	void editor_panel_assets_t::serialize(nlohmann::json& j) const
	{
		j							= nlohmann::json::object();
		j["pane_split"]				= _pane_split;
		j["show_file_assets"]		= _show_file_assets;
		j["folder_favourites_only"] = _folder_favourites_only;
		j["asset_favourites_only"]	= _asset_favourites_only;
		j["favourite_folders"]		= _favourite_folder_guids;
		j["favourite_assets"]		= _favourite_asset_guids;
		j["item_style"]				= _item_style == item_style_e::list ? "list" : "grid";
	}

	void editor_panel_assets_t::deserialize(const nlohmann::json& j)
	{
		_pane_split				= math::clamp(j.value<f32>("pane_split", _pane_split), ASSETS_PANE_SPLIT_MIN, ASSETS_PANE_SPLIT_MAX);
		_show_file_assets		= j.value<bool>("show_file_assets", false);
		_folder_favourites_only = j.value<bool>("folder_favourites_only", false);
		_asset_favourites_only	= j.value<bool>("asset_favourites_only", false);
		_favourite_folder_guids = j.value<vector_t<sid_t>>("favourite_folders", {});
		_favourite_asset_guids	= j.value<vector_t<sid_t>>("favourite_assets", {});

		const string_t item_style = j.value<string_t>("item_style", "grid");

		if (item_style == "list")
			_item_style = item_style_e::list;
		else
			_item_style = item_style_e::grid;
	}

	// -----------------------------------------------------------------------------
	// folder tree
	// -----------------------------------------------------------------------------

	void editor_panel_assets_t::refresh_folder_rows()
	{
		_folders_dirty			  = false;
		_visible_folder_row_count = 0;

		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		const auto&					  folders = manager.get_folders();

		struct root_folder_t
		{
			sid_t	 guid = NULL_SID;
			string_t name = {};
		};

		frame_vector_t<root_folder_t> root_folders = {};

		for (const auto& pair : folders)
		{
			const editor_asset_folder_t& folder = pair.second;

			if (folder.is_engine_asset || folder.parent_folder_guid != NULL_SID)
				continue;

			string_t name = get_leaf_name(folder.relative_path);

			if (is_hidden_folder_name(name))
				continue;

			root_folders.push_back({.guid = pair.first, .name = std::move(name)});
		}

		std::sort(root_folders.begin(), root_folders.end(), [](const root_folder_t& a, const root_folder_t& b) { return a.name < b.name; });

		for (const root_folder_t& root_folder : root_folders)
			append_folder_rows(root_folder.guid, root_folder.name.c_str(), 0);

		for (size_t i = _visible_folder_row_count; i < _folder_rows.size(); ++i)
			set_folder_row_visible(_folder_rows[i], false);

		for (size_t i = 0; i < _selected_folder_guids.size();)
		{
			if (find_visible_folder_index(_selected_folder_guids[i]) == SIZE_MAX)
				_selected_folder_guids.erase(_selected_folder_guids.begin() + static_cast<ptrdiff_t>(i));
			else
				++i;
		}

		_selected_folder_guid = _selected_folder_guids.empty() ? NULL_SID : _selected_folder_guids.back();

		if (find_visible_folder_index(_folder_selection_anchor) == SIZE_MAX)
			_folder_selection_anchor = _selected_folder_guid;

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
			update_folder_row_background(_folder_rows[i]);

		update_current_directory_label();
		_grid_dirty = true;
		refresh_asset_grid(true);
	}

	bool editor_panel_assets_t::append_folder_rows(sid_t folder_guid, const char* display_name, u16 depth)
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		const auto&					  folders = manager.get_folders();

		struct child_folder_t
		{
			sid_t	 guid = NULL_SID;
			string_t name = {};
		};

		frame_vector_t<child_folder_t> children = {};

		for (const auto& pair : folders)
		{
			const editor_asset_folder_t& folder = pair.second;

			if (folder.is_engine_asset || folder.parent_folder_guid != folder_guid)
				continue;

			string_t name = get_leaf_name(folder.relative_path);

			if (is_hidden_folder_name(name))
				continue;

			children.push_back({.guid = pair.first, .name = std::move(name)});
		}

		std::sort(children.begin(), children.end(), [](const child_folder_t& a, const child_folder_t& b) { return a.name < b.name; });

		const bool	 search_active = !_search_str_lower.empty();
		const bool	 filter_active = search_active || _folder_favourites_only;
		const bool	 is_favourite  = is_folder_favourite(folder_guid);
		const bool	 name_matches  = !search_active || contains_lowercase(display_name, _search_str_lower);
		const bool	 self_matches  = name_matches && (!_folder_favourites_only || is_favourite);
		const bool	 has_children  = !children.empty();
		const bool	 expanded	   = is_folder_expanded(folder_guid);
		const bool	 folded		   = !filter_active && !expanded;
		const size_t my_slot	   = _visible_folder_row_count++;
		bool		 any_child	   = false;

		if (!folded)
		{
			for (const child_folder_t& child : children)
				any_child |= append_folder_rows(child.guid, child.name.c_str(), static_cast<u16>(depth + 1));
		}

		const bool should_emit = !filter_active || self_matches || any_child;

		if (!should_emit)
		{
			--_visible_folder_row_count;
			return false;
		}

		folder_row_t& row = get_or_create_folder_row(my_slot);
		row.is_alt		  = (my_slot & 1u) != 0;
		update_folder_row(row, folder_guid, display_name, depth, has_children, folded, is_favourite);

		return true;
	}

	editor_panel_assets_t::folder_row_t& editor_panel_assets_t::get_or_create_folder_row(size_t index)
	{
		while (_folder_rows.size() <= index)
		{
			ui::ui_context_t&	  ui	= *_ui;
			ui::layout_tree_t&	  tree	= ui.get_tree();
			ui::paint_layer_t&	  paint = ui.get_paint();
			const editor_theme_t& theme = editor_theme_t::get();

			folder_row_t row = {};

			row.root = ui.allocate_widget();
			ui.set_widget_debug_name(row.root, "assets_folder_row");
			tree.attach(_left_pane_body, row.root);
			tree.draw_order(row.root) = tree.draw_order(_left_pane_body) + 1;

			ui::layout_in_t& row_in = tree.in(row.root);
			row_in.flags |= ui::wf_input | ui::wf_focusable;
			row_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
			row_in.size_mode_y	 = ui::axis_mode_e::fixed;
			row_in.size_value	 = {1.0f, theme.item_height};
			row_in.flow			 = ui::flow_e::row;
			row_in.child_spacing = theme.item_spacing * 0.5f;

			ui::listener_bundle_t listener = {};
			listener.user_data			   = this;
			listener.on_click			   = on_folder_row_clicked;
			listener.on_double_click	   = on_folder_row_double_clicked;
			listener.on_drag_begin		   = on_folder_row_drag_begin;
			listener.on_key				   = on_pane_key;
			listener.on_focus_gain		   = on_folder_row_focus_gain;
			listener.on_focus_lose		   = on_focus_lose;
			ui.get_input().set_listener(row.root, listener);

			row.icon = ui.allocate_widget();
			ui.set_widget_debug_name(row.icon, "assets_folder_row_icon_wrapper");
			tree.attach(row.root, row.icon);
			tree.draw_order(row.icon) = tree.draw_order(row.root) + 1;

			ui::layout_in_t& icon_in = tree.in(row.icon);
			icon_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			icon_in.pos_value.y		 = 0.5f;
			icon_in.anchor_y		 = ui::anchor_e::center;
			icon_in.size_mode_x		 = ui::axis_mode_e::fixed;
			icon_in.size_mode_y		 = ui::axis_mode_e::fixed;
			icon_in.size_value		 = {theme.item_height, theme.item_height};

			ui::listener_bundle_t icon_listener = {};
			icon_listener.user_data				= this;
			icon_listener.on_click				= on_folder_icon_clicked;
			ui.get_input().set_listener(row.icon, icon_listener);

			row.icon_text = ui.allocate_widget();
			ui.set_widget_debug_name(row.icon_text, "assets_folder_row_icon");
			tree.attach(row.icon, row.icon_text);
			tree.draw_order(row.icon_text) = tree.draw_order(row.icon) + 1;

			ui::layout_in_t& icon_text_in = tree.in(row.icon_text);
			icon_text_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
			icon_text_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			icon_text_in.pos_value		  = {0.5f, 0.5f};
			icon_text_in.anchor_x		  = ui::anchor_e::center;
			icon_text_in.anchor_y		  = ui::anchor_e::center;
			icon_text_in.size_mode_x	  = ui::axis_mode_e::fixed;
			icon_text_in.size_mode_y	  = ui::axis_mode_e::fixed;

			row.folder_icon = ui.allocate_widget();
			ui.set_widget_debug_name(row.folder_icon, "assets_folder_row_type_icon_wrapper");
			tree.attach(row.root, row.folder_icon);

			ui::layout_in_t& folder_icon_in = tree.in(row.folder_icon);
			folder_icon_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			folder_icon_in.pos_value.y		= 0.5f;
			folder_icon_in.anchor_y			= ui::anchor_e::center;
			folder_icon_in.size_mode_x		= ui::axis_mode_e::fixed;
			folder_icon_in.size_mode_y		= ui::axis_mode_e::fixed;
			folder_icon_in.size_value		= {theme.item_height, theme.item_height};

			row.folder_icon_text = ui.allocate_widget();
			ui.set_widget_debug_name(row.folder_icon_text, "assets_folder_row_type_icon");
			tree.attach(row.folder_icon, row.folder_icon_text);
			tree.draw_order(row.folder_icon_text) = tree.draw_order(row.root) + 1;

			ui::layout_in_t& folder_icon_text_in = tree.in(row.folder_icon_text);
			folder_icon_text_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
			folder_icon_text_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			folder_icon_text_in.pos_value		 = {0.5f, 0.5f};
			folder_icon_text_in.anchor_x		 = ui::anchor_e::center;
			folder_icon_text_in.anchor_y		 = ui::anchor_e::center;
			folder_icon_text_in.size_mode_x		 = ui::axis_mode_e::fixed;
			folder_icon_text_in.size_mode_y		 = ui::axis_mode_e::fixed;

			ui.set_widget_text(row.folder_icon_text, ICON_FOLDER);

			paint.set_text(row.folder_icon_text,
						   ui.widget_text(row.folder_icon_text),
						   ui.widget_text_len(row.folder_icon_text),
						   {.font = theme.font_icons, .color = theme.color_text0, .point_size = theme.icon_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});

			row.label = ui.allocate_widget();
			ui.set_widget_debug_name(row.label, "assets_folder_row_label");
			tree.attach(row.root, row.label);
			tree.draw_order(row.label) = tree.draw_order(row.root) + 1;

			ui::layout_in_t& label_in = tree.in(row.label);
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;
			label_in.size_mode_x	  = ui::axis_mode_e::fill;
			label_in.size_mode_y	  = ui::axis_mode_e::fixed;

			row.star_frame = ui.allocate_widget();
			ui.set_widget_debug_name(row.star_frame, "assets_folder_row_star");
			tree.attach(row.root, row.star_frame);
			tree.draw_order(row.star_frame) = tree.draw_order(row.root) + 1;

			ui::layout_in_t& star_in = tree.in(row.star_frame);
			star_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
			star_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			star_in.pos_value		 = {1.0f, 0.5f};
			star_in.anchor_x		 = ui::anchor_e::end;
			star_in.anchor_y		 = ui::anchor_e::center;
			star_in.size_mode_x		 = ui::axis_mode_e::fixed;
			star_in.size_mode_y		 = ui::axis_mode_e::fixed;
			star_in.size_value		 = {theme.item_height, theme.item_height};

			const ui::widget_id_t star_icon = editor_icon_widgets_t::add_icon(ui, row.star_frame, ICON_STAR, theme.icon_default_px_size, theme.color_accent1);
			tree.draw_order(star_icon)		= tree.draw_order(row.star_frame);

			_folder_rows.push_back(row);
		}

		return _folder_rows[index];
	}

	void editor_panel_assets_t::update_folder_row(folder_row_t& row, sid_t folder_guid, const char* name, u16 depth, bool has_children, bool is_folded, bool is_favourite)
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		row.folder_guid	 = folder_guid;
		row.depth		 = depth;
		row.has_children = has_children;
		row.is_favourite = is_favourite;

		set_folder_row_visible(row, true);
		update_folder_row_background(row);

		ui::layout_in_t& row_in = tree.in(row.root);
		row_in.child_margins	= {0.0f, theme.item_height, 0.0f, theme.margin_horizontal + static_cast<f32>(depth) * theme.indent_horizontal * ASSETS_FOLDER_INDENT_MULT};

		ui::layout_in_t& icon_in = tree.in(row.icon);

		if (has_children)
			icon_in.flags |= ui::wf_input;
		else
			icon_in.flags &= ~ui::wf_input;

		editor_misc_widgets_t::set_tree_fold_icon(*_ui, row.icon_text, has_children, !is_folded, theme.color_text1);

		_ui->set_widget_text(row.label, name);
		paint.set_text(row.label,
					   _ui->widget_text(row.label),
					   _ui->widget_text_len(row.label),
					   {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_panel_assets_t::update_folder_row_background(const folder_row_t& row)
	{
		const bool selected	   = is_folder_selected(row.folder_guid);
		const bool drop_target = _drop_target_folder_guid != NULL_SID && row.folder_guid == _drop_target_folder_guid;

		if (drop_target)
		{
			const editor_theme_t& theme = editor_theme_t::get();

			ui::vg_rect_paint_t row_rect = {};
			row_rect.fill_color_a		 = selected ? theme.color_tree_selected_hover : theme.color_panel_light;
			row_rect.fill_color_b		 = row_rect.fill_color_a;
			row_rect.outline_thickness	 = theme.border_thickness;
			row_rect.outline_color		 = theme.color_accent0;
			_ui->get_paint().set_rect(row.root, row_rect);
			return;
		}

		editor_tree_row_style_e style = row.is_alt ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even;

		if (selected)
			style = _focused ? editor_tree_row_style_e::selected_focused : editor_tree_row_style_e::selected_unfocused;

		editor_misc_widgets_t::set_tree_row_background(*_ui, row.root, style);
	}

	void editor_panel_assets_t::set_folder_row_visible(const folder_row_t& row, bool visible)
	{
		ui::layout_tree_t& tree	  = _ui->get_tree();
		ui::layout_in_t&   row_in = tree.in(row.root);

		if (visible)
			row_in.flags |= ui::wf_visible | ui::wf_input | ui::wf_focusable;
		else
			row_in.flags = 0;

		tree.set_visible(row.star_frame, visible && row.is_favourite);
	}

	bool editor_panel_assets_t::is_folder_expanded(sid_t folder_guid) const
	{
		return std::find(_expanded_folder_guids.begin(), _expanded_folder_guids.end(), folder_guid) != _expanded_folder_guids.end();
	}

	void editor_panel_assets_t::toggle_folder_fold(sid_t folder_guid)
	{
		const auto it = std::find(_expanded_folder_guids.begin(), _expanded_folder_guids.end(), folder_guid);

		if (it != _expanded_folder_guids.end())
			_expanded_folder_guids.erase(it);
		else
			_expanded_folder_guids.push_back(folder_guid);

		refresh_folder_rows();
	}

	bool editor_panel_assets_t::is_folder_favourite(sid_t folder_guid) const
	{
		return folder_guid != NULL_SID && std::find(_favourite_folder_guids.begin(), _favourite_folder_guids.end(), folder_guid) != _favourite_folder_guids.end();
	}

	bool editor_panel_assets_t::is_asset_favourite(sid_t asset_guid) const
	{
		return asset_guid != NULL_SID && std::find(_favourite_asset_guids.begin(), _favourite_asset_guids.end(), asset_guid) != _favourite_asset_guids.end();
	}

	void editor_panel_assets_t::toggle_selected_folders_favourite()
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		frame_vector_t<sid_t>		  guids	  = {};

		for (sid_t folder_guid : _selected_folder_guids)
		{
			const editor_asset_folder_t* folder = manager.find_folder(folder_guid);

			if (folder != nullptr && !folder->is_engine_asset)
				guids.push_back(folder_guid);
		}

		if (guids.empty())
			return;

		bool all_favourites = true;

		for (sid_t folder_guid : guids)
		{
			if (!is_folder_favourite(folder_guid))
			{
				all_favourites = false;
				break;
			}
		}

		for (sid_t folder_guid : guids)
		{
			const auto it = std::find(_favourite_folder_guids.begin(), _favourite_folder_guids.end(), folder_guid);

			if (all_favourites)
			{
				if (it != _favourite_folder_guids.end())
					_favourite_folder_guids.erase(it);
			}
			else if (it == _favourite_folder_guids.end())
				_favourite_folder_guids.push_back(folder_guid);
		}

		if (_folder_favourites_only)
			refresh_folder_rows();
		else
			refresh_folder_favourite_icons();
	}

	void editor_panel_assets_t::toggle_selected_assets_favourite()
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		frame_vector_t<sid_t>		  guids	  = {};

		for (sid_t asset_guid : _selected_asset_guids)
		{
			const editor_asset_t* asset = manager.find_asset(asset_guid);

			if (asset != nullptr && !asset->runtime.is_engine_asset)
				guids.push_back(asset_guid);
		}

		if (guids.empty())
			return;

		bool all_favourites = true;

		for (sid_t asset_guid : guids)
		{
			if (!is_asset_favourite(asset_guid))
			{
				all_favourites = false;
				break;
			}
		}

		for (sid_t asset_guid : guids)
		{
			const auto it = std::find(_favourite_asset_guids.begin(), _favourite_asset_guids.end(), asset_guid);

			if (all_favourites)
			{
				if (it != _favourite_asset_guids.end())
					_favourite_asset_guids.erase(it);
			}
			else if (it == _favourite_asset_guids.end())
				_favourite_asset_guids.push_back(asset_guid);
		}

		if (_asset_favourites_only)
			refresh_asset_grid(true);
		else
			refresh_asset_favourite_icons();
	}

	void editor_panel_assets_t::refresh_folder_favourite_icons()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
		{
			_folder_rows[i].is_favourite = is_folder_favourite(_folder_rows[i].folder_guid);
			tree.set_visible(_folder_rows[i].star_frame, _folder_rows[i].is_favourite);
		}
	}

	void editor_panel_assets_t::refresh_asset_favourite_icons()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		for (const asset_grid_item_t& item : _asset_grid_items)
		{
			if (item.star_frame == NULL_WIDGET)
				continue;

			const bool is_favourite = item.kind == grid_item_kind_e::asset && is_asset_favourite(item.guid);
			tree.set_visible(item.star_frame, is_favourite);
		}
	}

	bool editor_panel_assets_t::is_folder_selected(sid_t folder_guid) const
	{
		return std::find(_selected_folder_guids.begin(), _selected_folder_guids.end(), folder_guid) != _selected_folder_guids.end();
	}

	size_t editor_panel_assets_t::find_visible_folder_index(sid_t folder_guid) const
	{
		for (size_t i = 0; i < _visible_folder_row_count; ++i)
		{
			if (_folder_rows[i].folder_guid == folder_guid)
				return i;
		}

		return SIZE_MAX;
	}

	const editor_panel_assets_t::folder_row_t* editor_panel_assets_t::find_folder_row_by_widget(ui::widget_id_t id) const
	{
		for (size_t i = 0; i < _visible_folder_row_count; ++i)
		{
			if (_folder_rows[i].root == id)
				return &_folder_rows[i];
		}

		return nullptr;
	}

	const editor_panel_assets_t::folder_row_t* editor_panel_assets_t::find_folder_row_by_icon(ui::widget_id_t id) const
	{
		for (size_t i = 0; i < _visible_folder_row_count; ++i)
		{
			if (_folder_rows[i].icon == id)
				return &_folder_rows[i];
		}

		return nullptr;
	}

	const editor_panel_assets_t::folder_row_t* editor_panel_assets_t::find_folder_row_by_pos(const vec2f_t& pos) const
	{
		const ui::layout_tree_t& tree	  = _ui->get_tree();
		const ui::layout_out_t&	 body_out = tree.out(_left_pane_body);

		if (!rectf_t{body_out.pos.x, body_out.pos.y, body_out.size.x, body_out.size.y}.contains(pos))
			return nullptr;

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
		{
			const ui::layout_out_t& row_out = tree.out(_folder_rows[i].root);

			if (rectf_t{row_out.pos.x, row_out.pos.y, row_out.size.x, row_out.size.y}.contains(pos))
				return &_folder_rows[i];
		}

		return nullptr;
	}

	void editor_panel_assets_t::select_folder(sid_t folder_guid, bool extend_range, bool toggle)
	{
		const size_t clicked_index = find_visible_folder_index(folder_guid);

		if (clicked_index == SIZE_MAX)
			return;

		clear_item_selection();

		if (extend_range)
		{
			const size_t anchor_index = find_visible_folder_index(_folder_selection_anchor);

			if (anchor_index != SIZE_MAX)
			{
				const size_t start = math::min(anchor_index, clicked_index);
				const size_t end   = math::max(anchor_index, clicked_index);
				_selected_folder_guids.resize(0);

				for (size_t i = start; i <= end; ++i)
					_selected_folder_guids.push_back(_folder_rows[i].folder_guid);
			}
			else
			{
				_selected_folder_guids.resize(0);
				_selected_folder_guids.push_back(folder_guid);
				_folder_selection_anchor = folder_guid;
			}
		}
		else if (toggle)
		{
			const auto it = std::find(_selected_folder_guids.begin(), _selected_folder_guids.end(), folder_guid);

			if (it != _selected_folder_guids.end())
				_selected_folder_guids.erase(it);
			else
				_selected_folder_guids.push_back(folder_guid);

			_folder_selection_anchor = folder_guid;
		}
		else
		{
			_selected_folder_guids.resize(0);
			_selected_folder_guids.push_back(folder_guid);
			_folder_selection_anchor = folder_guid;
		}

		const sid_t prev_folder = _selected_folder_guid;
		_selected_folder_guid	= _selected_folder_guids.empty() ? NULL_SID : _selected_folder_guids.back();

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
			update_folder_row_background(_folder_rows[i]);

		update_current_directory_label();

		if (prev_folder != _selected_folder_guid)
			refresh_asset_grid(false);
	}

	void editor_panel_assets_t::select_all_visible_folders()
	{
		clear_item_selection();
		_selected_folder_guids.resize(0);

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
		{
			if (_folder_rows[i].folder_guid != NULL_SID)
				_selected_folder_guids.push_back(_folder_rows[i].folder_guid);
		}

		const sid_t prev_folder	 = _selected_folder_guid;
		_selected_folder_guid	 = _selected_folder_guids.empty() ? NULL_SID : _selected_folder_guids.back();
		_folder_selection_anchor = _selected_folder_guid;

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
			update_folder_row_background(_folder_rows[i]);

		update_current_directory_label();

		if (prev_folder != _selected_folder_guid)
			refresh_asset_grid(false);
	}

	void editor_panel_assets_t::clear_folder_selection()
	{
		const sid_t prev_folder = _selected_folder_guid;
		_selected_folder_guids.resize(0);
		_selected_folder_guid	 = NULL_SID;
		_folder_selection_anchor = NULL_SID;

		for (size_t i = 0; i < _visible_folder_row_count; ++i)
			update_folder_row_background(_folder_rows[i]);

		update_current_directory_label();

		if (prev_folder != NULL_SID)
		{
			clear_item_selection();
			refresh_asset_grid(false);
		}
	}

	void editor_panel_assets_t::update_current_directory_label()
	{
		ui::ui_context_t&			  ui	   = *_ui;
		ui::layout_tree_t&			  tree	   = ui.get_tree();
		ui::paint_layer_t&			  paint	   = ui.get_paint();
		const editor_asset_manager_t& manager  = editor_asset_manager_t::get();
		const editor_theme_t&		  theme	   = editor_theme_t::get();
		frame_vector_t<string_t>	  segments = {};

		if (_selected_folder_guid != NULL_SID)
		{
			const editor_asset_folder_t* folder = manager.find_folder(_selected_folder_guid);

			if (folder != nullptr && !folder->relative_path.empty())
			{
				if (!folder->is_engine_asset)
					segments.push_back("assets");

				const string_t& rel = folder->relative_path;
				size_t			pos = 0;

				while (pos < rel.size())
				{
					const size_t slash = rel.find('/', pos);

					if (slash == string_t::npos)
					{
						if (pos < rel.size())
							segments.push_back(rel.substr(pos));

						break;
					}

					if (slash > pos)
						segments.push_back(rel.substr(pos, slash - pos));

					pos = slash + 1;
				}
			}
		}

		if (segments.empty())
			segments.push_back("assets");

		for (const ui::widget_id_t widget : _body_pane_path_widgets)
			ui.deallocate_widget(widget);

		_body_pane_path_widgets.resize(0);
		_body_pane_path_widgets.reserve(segments.size() * 2 - 1);

		for (size_t i = 0; i < segments.size(); ++i)
		{
			if (i > 0)
			{
				const ui::widget_id_t sep = ui.allocate_widget();
				ui.set_widget_debug_name(sep, "assets_body_pane_path_sep");
				tree.attach(_body_pane_path, sep);

				ui::layout_in_t& sep_in = tree.in(sep);
				sep_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
				sep_in.pos_value.y		= 0.5f;
				sep_in.anchor_y			= ui::anchor_e::center;

				ui.set_widget_text(sep, ICON_FILLED_CIRCLE);

				paint.set_text(sep,
							   ui.widget_text(sep),
							   ui.widget_text_len(sep),
							   {.font = theme.font_icons, .color = theme.color_text2, .point_size = theme.icon_default_px_size * 0.42f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});

				_body_pane_path_widgets.push_back(sep);
			}

			const bool			  is_leaf = i + 1 == segments.size();
			const ui::widget_id_t label	  = ui.allocate_widget();
			ui.set_widget_debug_name(label, is_leaf ? "assets_body_pane_path_leaf" : "assets_body_pane_path_segment");
			tree.attach(_body_pane_path, label);

			ui::layout_in_t& label_in = tree.in(label);
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;

			ui.set_widget_text(label, segments[i].c_str());

			paint.set_text(label,
						   ui.widget_text(label),
						   ui.widget_text_len(label),
						   {.font		 = is_leaf ? theme.font_title_bold : theme.font_default,
							.color		 = is_leaf ? theme.color_text0 : theme.color_text1,
							.point_size	 = theme.text_default_px_size,
							.spacing	 = 0,
							.raster_mode = editor_text_rasterization_t::get_rasterization_type()});

			_body_pane_path_widgets.push_back(label);
		}
	}

	// -----------------------------------------------------------------------------
	// asset grid / list
	// -----------------------------------------------------------------------------

	void editor_panel_assets_t::refresh_asset_grid(bool preserve_scroll)
	{
		_grid_dirty = false;

		f32 scroll_y = 0.0f;

		if (preserve_scroll)
			scroll_y = _ui->get_tree().in_const(_body_pane_mid).scroll_offset.y;

		clear_asset_grid(!preserve_scroll);

		if (preserve_scroll)
			_right_scrollbar.set_scroll_y_immediate(scroll_y);

		const ui::layout_out_t& body_out = _ui->get_tree().out(_body_pane_mid);

		if (body_out.size.x <= 0.0f)
		{
			_grid_dirty = true;
			return;
		}

		const editor_asset_manager_t& manager	  = editor_asset_manager_t::get();
		const editor_theme_t&		  theme		  = editor_theme_t::get();
		const sid_t					  filter_type = _asset_type_filter;

		struct visible_item_t
		{
			sid_t			 guid			= NULL_SID;
			sid_t			 thumbnail_guid = NULL_SID;
			string_t		 name			= {};
			const char*		 type_text		= nullptr;
			vec4f_t			 color			= {};
			grid_item_kind_e kind			= grid_item_kind_e::asset;
			bool			 is_engine		= false;
		};

		frame_vector_t<visible_item_t> items = {};

		for (const auto& pair : manager.get_assets())
		{
			const editor_asset_t& asset = pair.second;

			if (asset.runtime.is_engine_asset || asset.runtime.parent_folder_guid != _selected_folder_guid)
				continue;

			if (filter_type != NULL_SID && asset.descriptor != filter_type)
				continue;

			if (_asset_favourites_only && !is_asset_favourite(asset.guid))
				continue;

			string_t display_name = get_asset_display_name(asset);

			if (!contains_lowercase(display_name, _asset_search_str_lower))
				continue;

			const editor_asset_descriptor_t* desc = manager.find_descriptor(asset.descriptor);

			items.push_back({
				.guid			= asset.guid,
				.thumbnail_guid = manager.resolve_thumbnail_guid(asset),
				.name			= std::move(display_name),
				.type_text		= desc != nullptr && desc->display_name[0] != '\0' ? desc->display_name : "Asset",
				.color			= desc != nullptr ? desc->color : theme.color_outline_light,
				.kind			= grid_item_kind_e::asset,
				.is_engine		= asset.runtime.is_engine_asset,
			});
		}

		if (_show_file_assets && filter_type == NULL_SID && !_asset_favourites_only)
		{
			for (const auto& pair : manager.get_sources())
			{
				const editor_asset_source_t& source = pair.second;

				if (source.is_engine_asset || source.parent_folder_guid != _selected_folder_guid)
					continue;

				string_t display_name = get_leaf_name(source.relative_path);

				if (!contains_lowercase(display_name, _asset_search_str_lower))
					continue;

				items.push_back({
					.guid			= pair.first,
					.thumbnail_guid = NULL_SID,
					.name			= std::move(display_name),
					.type_text		= "Source",
					.color			= theme.color_outline_light,
					.kind			= grid_item_kind_e::source,
					.is_engine		= source.is_engine_asset,
				});
			}
		}

		std::sort(items.begin(), items.end(), [](const visible_item_t& a, const visible_item_t& b) {
			if (a.kind != b.kind)
				return a.kind < b.kind;

			return a.name < b.name;
		});

		ui::layout_in_t& body_mid_in = _ui->get_tree().in(_body_pane_mid);
		const vec4f_t&	 well_color	 = _item_style == item_style_e::grid ? theme.color_frame_light : theme.color_panel;
		const f32		 scale		 = ui::get_valid_scale(_ui->get_ui_scale());
		const f32		 row_pad	 = math::max(theme.border_thickness, theme.border_thickness / scale) + 1.0f;

		body_mid_in.child_spacing = _item_style == item_style_e::grid ? math::max(0.0f, theme.item_spacing - row_pad * 2.0f) : theme.item_spacing * 0.5f;

		body_mid_in.child_margins = _item_style == item_style_e::grid ? vec4f_t{theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal * 0.5f}
																	  : vec4f_t{theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		_ui->get_paint().set_rect(_body_pane_mid, {.fill_color_a = well_color, .fill_color_b = well_color});

		char count_text[32] = {};
		std::snprintf(count_text, sizeof(count_text), items.size() == 1 ? "%zu item" : "%zu items", items.size());
		_ui->set_widget_text(_body_pane_item_count, count_text);

		_ui->get_paint().set_text(_body_pane_item_count,
								  _ui->widget_text(_body_pane_item_count),
								  _ui->widget_text_len(_body_pane_item_count),
								  {.font = theme.font_default_mono, .color = theme.color_text2, .point_size = theme.text_small_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		const f32	  body_width	= body_out.size.x / scale;
		const f32	  content_width = math::max(0.0f, body_width - theme.margin_horizontal * 1.5f - row_pad * 2.0f);
		const f32	  card_width	= theme.item_height * 6.5f;
		const f32	  thumb_inset	= 2.0f;
		const f32	  inner_width	= card_width - (theme.border_thickness + thumb_inset) * 2.0f;
		const f32	  thumb_height	= inner_width / editor_asset_thumbnailer_t::THUMBNAIL_ASPECT;
		const f32	  footer_height = theme.item_height * 1.9f;
		const vec2f_t item_size		= {card_width, theme.border_thickness * 2.0f + thumb_inset * 2.0f + thumb_height + theme.border_thickness + footer_height};
		const f32	  slot_width	= item_size.x + theme.item_spacing;
		const u32	  column_count	= math::max(1u, static_cast<u32>((content_width + theme.item_spacing) / slot_width));

		u32				column_index = 0;
		ui::widget_id_t row			 = NULL_WIDGET;

		for (const visible_item_t& entry : items)
		{
			if (_item_style == item_style_e::list)
			{
				append_asset_list_item(entry.guid, entry.thumbnail_guid, entry.kind, entry.name.c_str(), entry.type_text, entry.color, entry.is_engine);
				continue;
			}

			if (column_index == 0)
			{
				row = _ui->allocate_widget();
				_ui->set_widget_debug_name(row, "assets_grid_row");
				_ui->get_tree().attach(_body_pane_mid, row);
				_ui->get_tree().draw_order(row) = _ui->get_tree().draw_order(_body_pane_mid) + 1;

				ui::layout_in_t& row_in = _ui->get_tree().in(row);
				row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
				row_in.size_mode_y		= ui::axis_mode_e::fixed;
				row_in.size_value		= {1.0f, item_size.y + row_pad * 2.0f};
				row_in.flow				= ui::flow_e::row;
				row_in.child_spacing	= theme.item_spacing;
				row_in.child_margins	= {row_pad, row_pad, row_pad, row_pad};

				_asset_grid_rows.push_back(row);
			}

			append_asset_grid_item(row, entry.guid, entry.thumbnail_guid, entry.kind, entry.name.c_str(), entry.type_text, entry.color, entry.is_engine, item_size);
			column_index = (column_index + 1) % column_count;
		}

		bool asset_selection_pruned = false;

		for (size_t i = 0; i < _selected_asset_guids.size();)
		{
			if (find_grid_item_index(_selected_asset_guids[i], grid_item_kind_e::asset) == SIZE_MAX)
			{
				_selected_asset_guids.erase(_selected_asset_guids.begin() + static_cast<ptrdiff_t>(i));
				asset_selection_pruned = true;
			}
			else
				++i;
		}

		for (size_t i = 0; i < _selected_source_guids.size();)
		{
			if (find_grid_item_index(_selected_source_guids[i], grid_item_kind_e::source) == SIZE_MAX)
				_selected_source_guids.erase(_selected_source_guids.begin() + static_cast<ptrdiff_t>(i));
			else
				++i;
		}

		if (asset_selection_pruned)
			notify_asset_selection_changed();
	}

	void editor_panel_assets_t::clear_asset_grid(bool reset_scroll)
	{
		editor_tooltip_controller_t* tooltip_controller = editor_tooltip_controller_t::find(*_ui);

		for (asset_grid_item_t& item : _asset_grid_items)
		{
			if (tooltip_controller != nullptr)
				tooltip_controller->clear_tooltip(item.root);

			if (item.thumbnail != nullptr)
			{
				item.thumbnail->uninit();
				delete item.thumbnail;
				item.thumbnail = nullptr;
			}
		}

		if (_item_style == item_style_e::list && _asset_grid_rows.empty())
		{
			for (const asset_grid_item_t& item : _asset_grid_items)
				_ui->deallocate_widget(item.root);
		}
		else
		{
			for (ui::widget_id_t row : _asset_grid_rows)
				_ui->deallocate_widget(row);
		}

		_asset_grid_rows.resize(0);
		_asset_grid_items.resize(0);

		if (reset_scroll)
			_right_scrollbar.set_scroll_y_immediate(0.0f);
	}

	void editor_panel_assets_t::append_asset_grid_item(ui::widget_id_t row, sid_t guid, sid_t thumbnail_guid, grid_item_kind_e kind, const char* name, const char* type_text, const vec4f_t& color, bool is_engine, const vec2f_t& item_size)
	{
		ui::ui_context_t&	  ui	= *_ui;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		asset_grid_item_t item = {};
		item.guid			   = guid;
		item.kind			   = kind;
		item.is_engine		   = is_engine;

		item.root = ui.allocate_widget();
		ui.set_widget_debug_name(item.root, "assets_grid_item");
		tree.attach(row, item.root);
		tree.draw_order(item.root) = tree.draw_order(row) + 1;

		ui::layout_in_t& root_in = tree.in(item.root);
		root_in.flags |= ui::wf_input | ui::wf_focusable;
		root_in.size_mode_x	  = ui::axis_mode_e::fixed;
		root_in.size_mode_y	  = ui::axis_mode_e::fixed;
		root_in.size_value	  = item_size;
		root_in.flow		  = ui::flow_e::column;
		root_in.child_spacing = 0.0f;
		root_in.child_margins = {theme.border_thickness, theme.border_thickness, theme.border_thickness, theme.border_thickness};

		ui::vg_rect_paint_t root_rect = {};
		root_rect.fill_color_a		  = theme.color_panel;
		root_rect.fill_color_b		  = theme.color_panel;
		paint.set_rect(item.root, root_rect);
		paint.set_hover_color(item.root, theme.color_panel_light);
		paint.set_press_color(item.root, theme.color_light);

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_click			   = on_grid_item_clicked;
		listener.on_double_click	   = on_grid_item_double_clicked;
		listener.on_drag_begin		   = on_grid_item_drag_begin;
		listener.on_key				   = on_pane_key;
		listener.on_focus_gain		   = on_grid_item_focus_gain;
		listener.on_focus_lose		   = on_focus_lose;
		ui.get_input().set_listener(item.root, listener);

		editor_tooltip_controller_t* tooltip_controller = editor_tooltip_controller_t::find(ui);

		if (tooltip_controller != nullptr)
		{
			if (kind == grid_item_kind_e::asset)
			{
				char  guid_text[32] = {};
				char* guid_cur		= guid_text;
				char_util::append_u64(guid_cur, guid_text + sizeof(guid_text), guid);

				editor_asset_tooltip_desc_t tooltip = {};
				tooltip.name						= name;
				tooltip.guid						= guid_text;
				tooltip.type						= type_text;
				tooltip.thumbnail					= thumbnail_guid;
				tooltip_controller->set_asset_tooltip(item.root, tooltip);
			}
			else
			{
				editor_tooltip_desc_t tooltip = {};
				tooltip.text				  = name;
				tooltip_controller->set_tooltip(item.root, tooltip);
			}
		}

		const f32			  thumb_inset  = 2.0f;
		const f32			  thumb_height = (item_size.x - (theme.border_thickness + thumb_inset) * 2.0f) / editor_asset_thumbnailer_t::THUMBNAIL_ASPECT;
		const ui::widget_id_t thumb_wrap   = ui.allocate_widget();

		ui.set_widget_debug_name(thumb_wrap, "assets_grid_item_thumbnail_wrap");
		tree.attach(item.root, thumb_wrap);

		ui::layout_in_t& thumb_wrap_in = tree.in(thumb_wrap);
		thumb_wrap_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		thumb_wrap_in.size_mode_y	   = ui::axis_mode_e::fixed;
		thumb_wrap_in.size_value	   = {1.0f, thumb_height + thumb_inset * 2.0f};
		thumb_wrap_in.flow			   = ui::flow_e::column;
		thumb_wrap_in.child_margins	   = {thumb_inset, thumb_inset, thumb_inset, thumb_inset};

		item.thumbnail_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.thumbnail_frame, "assets_grid_item_thumbnail");
		tree.attach(thumb_wrap, item.thumbnail_frame);
		tree.draw_order(item.thumbnail_frame) = tree.draw_order(item.root) + 1;

		ui::layout_in_t& thumbnail_in = tree.in(item.thumbnail_frame);
		thumbnail_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		thumbnail_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		thumbnail_in.size_value		  = {1.0f, 1.0f};

		const ui::vg_rect_paint_t thumbnail_rect{
			.fill_color_a  = vec4f_t::one,
			.fill_color_b  = vec4f_t::one,
			.rounding	   = theme.item_rounding,
			.rounding_segs = 4,
		};
		const ui::ui_render_state_t checker_state{
			.pipeline  = "shaders/editor/editor_ui_texture_repeat.hlsl"_hs,
			.constants = {{
				.handle = "editor/resources/textures/checker.png"_hs,
				.type	= ui::ui_resource_type_e::texture,
			}},
		};
		paint.set_rect(item.thumbnail_frame, thumbnail_rect, checker_state);

		item.thumbnail = new editor_widget_thumbnail_t();
		item.thumbnail->init(ui, item.thumbnail_frame, {.thumbnail = thumbnail_guid});

		item.star_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.star_frame, "assets_grid_item_star");
		tree.attach(item.thumbnail_frame, item.star_frame);
		tree.draw_order(item.star_frame) = tree.draw_order(item.thumbnail->get_root()) + 1;

		ui::layout_in_t& star_in = tree.in(item.star_frame);
		star_in.flags			 = ui::wf_overlay;
		star_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		star_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		star_in.pos_value		 = {1.0f, 1.0f};
		star_in.anchor_x		 = ui::anchor_e::end;
		star_in.anchor_y		 = ui::anchor_e::end;
		star_in.size_mode_x		 = ui::axis_mode_e::fixed;
		star_in.size_mode_y		 = ui::axis_mode_e::fixed;
		star_in.size_value		 = {theme.item_height, theme.item_height};

		const ui::widget_id_t star_icon = editor_icon_widgets_t::add_icon(ui, item.star_frame, ICON_STAR, theme.icon_default_px_size * 1.25f, theme.color_accent1);
		tree.draw_order(star_icon)		= tree.draw_order(item.star_frame);

		const bool is_favourite = kind == grid_item_kind_e::asset && is_asset_favourite(guid);
		tree.set_visible(item.star_frame, is_favourite);

		item.color_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.color_frame, "assets_grid_item_color");
		tree.attach(item.root, item.color_frame);
		tree.draw_order(item.color_frame) = tree.draw_order(item.root) + 1;

		ui::layout_in_t& color_in = tree.in(item.color_frame);
		color_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		color_in.size_mode_y	  = ui::axis_mode_e::fixed;
		color_in.size_value		  = {1.0f, theme.border_thickness};

		ui::vg_rect_paint_t color_rect = {};
		color_rect.fill_color_a		   = color;
		color_rect.fill_color_b		   = color;
		paint.set_rect(item.color_frame, color_rect);

		item.info_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.info_frame, "assets_grid_item_info");
		tree.attach(item.root, item.info_frame);

		ui::layout_in_t& info_in = tree.in(item.info_frame);
		info_in.child_clip_mode	 = ui::clip_mode_e::cpu_rect;
		info_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		info_in.size_mode_y		 = ui::axis_mode_e::fill;
		info_in.size_value		 = {1.0f, 0.0f};
		info_in.flow			 = ui::flow_e::column;
		info_in.child_spacing	 = 2.0f;
		info_in.child_margins	 = {theme.margin_vertical, theme.margin_horizontal * 0.75f, theme.margin_vertical, theme.margin_horizontal * 0.75f};

		item.label = ui.allocate_widget();
		ui.set_widget_debug_name(item.label, "assets_grid_item_label");
		tree.attach(item.info_frame, item.label);
		tree.draw_order(item.label) = tree.draw_order(item.info_frame) + 1;

		ui::layout_in_t& label_in = tree.in(item.label);
		label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_mode_y		  = ui::pos_mode_e::flow;

		ui.set_widget_text(item.label, name);

		paint.set_text(item.label,
					   ui.widget_text(item.label),
					   ui.widget_text_len(item.label),
					   {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		item.type_label = ui.allocate_widget();
		ui.set_widget_debug_name(item.type_label, "assets_grid_item_type_label");
		tree.attach(item.info_frame, item.type_label);
		tree.draw_order(item.type_label) = tree.draw_order(item.info_frame) + 1;

		ui::layout_in_t& type_label_in = tree.in(item.type_label);
		type_label_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		type_label_in.pos_mode_y	   = ui::pos_mode_e::flow;

		ui.set_widget_text(item.type_label, type_text);

		paint.set_text(item.type_label,
					   ui.widget_text(item.type_label),
					   ui.widget_text_len(item.type_label),
					   {.font = theme.font_title, .color = theme.color_text2, .point_size = theme.text_small_title_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		update_asset_item_background(item);
		_asset_grid_items.push_back(item);
	}

	void editor_panel_assets_t::append_asset_list_item(sid_t guid, sid_t thumbnail_guid, grid_item_kind_e kind, const char* name, const char* type_text, const vec4f_t& color, bool is_engine)
	{
		ui::ui_context_t&	  ui	= *_ui;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		asset_grid_item_t item = {};
		item.guid			   = guid;
		item.kind			   = kind;
		item.is_engine		   = is_engine;

		item.root = ui.allocate_widget();
		ui.set_widget_debug_name(item.root, "assets_list_item");
		tree.attach(_body_pane_mid, item.root);
		tree.draw_order(item.root) = tree.draw_order(_body_pane_mid) + 1;

		ui::layout_in_t& root_in = tree.in(item.root);
		root_in.flags |= ui::wf_input | ui::wf_focusable;
		root_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y	  = ui::axis_mode_e::fixed;
		root_in.size_value	  = {1.0f, theme.item_height};
		root_in.flow		  = ui::flow_e::row;
		root_in.child_spacing = theme.item_spacing * 0.5f;
		root_in.child_margins = {0.0f, theme.margin_horizontal, 0.0f, 0.0f};

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_click			   = on_grid_item_clicked;
		listener.on_double_click	   = on_grid_item_double_clicked;
		listener.on_drag_begin		   = on_grid_item_drag_begin;
		listener.on_key				   = on_pane_key;
		listener.on_focus_gain		   = on_grid_item_focus_gain;
		listener.on_focus_lose		   = on_focus_lose;
		ui.get_input().set_listener(item.root, listener);

		editor_tooltip_controller_t* tooltip_controller = editor_tooltip_controller_t::find(ui);

		if (tooltip_controller != nullptr)
		{
			if (kind == grid_item_kind_e::asset)
			{
				char  guid_text[32] = {};
				char* guid_cur		= guid_text;
				char_util::append_u64(guid_cur, guid_text + sizeof(guid_text), guid);

				editor_asset_tooltip_desc_t tooltip = {};
				tooltip.name						= name;
				tooltip.guid						= guid_text;
				tooltip.type						= type_text;
				tooltip.thumbnail					= thumbnail_guid;
				tooltip_controller->set_asset_tooltip(item.root, tooltip);
			}
			else
			{
				editor_tooltip_desc_t tooltip = {};
				tooltip.text				  = name;
				tooltip_controller->set_tooltip(item.root, tooltip);
			}
		}

		item.info_frame = item.root;

		item.color_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.color_frame, "assets_list_item_color");
		tree.attach(item.root, item.color_frame);
		tree.draw_order(item.color_frame) = tree.draw_order(item.root) + 1;

		ui::layout_in_t& color_in = tree.in(item.color_frame);
		color_in.size_mode_x	  = ui::axis_mode_e::fixed;
		color_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		color_in.size_value		  = {theme.border_thickness, 1.0f};

		ui::vg_rect_paint_t color_rect = {};
		color_rect.fill_color_a		   = color;
		color_rect.fill_color_b		   = color;
		paint.set_rect(item.color_frame, color_rect);

		item.thumbnail_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.thumbnail_frame, "assets_list_item_thumbnail");
		tree.attach(item.root, item.thumbnail_frame);
		tree.draw_order(item.thumbnail_frame) = tree.draw_order(item.root) + 1;

		const f32		 list_thumb_h = theme.item_height * 0.85f;
		ui::layout_in_t& thumbnail_in = tree.in(item.thumbnail_frame);
		thumbnail_in.size_mode_x	  = ui::axis_mode_e::fixed;
		thumbnail_in.size_mode_y	  = ui::axis_mode_e::fixed;
		thumbnail_in.size_value		  = {list_thumb_h * editor_asset_thumbnailer_t::THUMBNAIL_ASPECT, list_thumb_h};
		thumbnail_in.anchor_y		  = ui::anchor_e::center;
		thumbnail_in.pos_value.y	  = 0.5f;
		thumbnail_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;

		const ui::vg_rect_paint_t thumbnail_rect{
			.fill_color_a  = vec4f_t::one,
			.fill_color_b  = vec4f_t::one,
			.rounding	   = theme.item_rounding,
			.rounding_segs = 4,
		};
		const ui::ui_render_state_t checker_state{
			.pipeline  = "shaders/editor/editor_ui_texture_repeat.hlsl"_hs,
			.constants = {{
				.handle = "editor/resources/textures/checker.png"_hs,
				.type	= ui::ui_resource_type_e::texture,
			}},
		};
		paint.set_rect(item.thumbnail_frame, thumbnail_rect, checker_state);

		item.thumbnail = new editor_widget_thumbnail_t();
		item.thumbnail->init(ui, item.thumbnail_frame, {.thumbnail = thumbnail_guid});

		item.label = ui.allocate_widget();
		ui.set_widget_debug_name(item.label, "assets_list_item_label");
		tree.attach(item.root, item.label);
		tree.draw_order(item.label) = tree.draw_order(item.root) + 1;

		ui::layout_in_t& label_in = tree.in(item.label);
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;
		label_in.size_mode_x	  = ui::axis_mode_e::fill;
		label_in.size_mode_y	  = ui::axis_mode_e::fixed;
		label_in.size_value		  = {1.0f, theme.text_default_px_size};

		ui.set_widget_text(item.label, name);
		paint.set_text(item.label,
					   ui.widget_text(item.label),
					   ui.widget_text_len(item.label),
					   {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		item.type_label = ui.allocate_widget();
		ui.set_widget_debug_name(item.type_label, "assets_list_item_type_label");
		tree.attach(item.root, item.type_label);
		tree.draw_order(item.type_label) = tree.draw_order(item.root) + 1;

		ui::layout_in_t& type_in = tree.in(item.type_label);
		type_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		type_in.pos_value.y		 = 0.5f;
		type_in.anchor_y		 = ui::anchor_e::center;
		type_in.size_mode_x		 = ui::axis_mode_e::fixed;
		type_in.size_mode_y		 = ui::axis_mode_e::fixed;

		ui.set_widget_text(item.type_label, type_text);
		paint.set_text(item.type_label,
					   ui.widget_text(item.type_label),
					   ui.widget_text_len(item.type_label),
					   {.font = theme.font_title, .color = theme.color_text2, .point_size = theme.text_small_title_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		item.star_frame = ui.allocate_widget();
		ui.set_widget_debug_name(item.star_frame, "assets_list_item_star");
		tree.attach(item.root, item.star_frame);
		tree.draw_order(item.star_frame) = tree.draw_order(item.root) + 1;

		ui::layout_in_t& star_in = tree.in(item.star_frame);
		star_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		star_in.pos_value.y		 = 0.5f;
		star_in.anchor_y		 = ui::anchor_e::center;
		star_in.size_mode_x		 = ui::axis_mode_e::fixed;
		star_in.size_mode_y		 = ui::axis_mode_e::fixed;
		star_in.size_value		 = {theme.item_height, theme.item_height};

		const ui::widget_id_t star_icon = editor_icon_widgets_t::add_icon(ui, item.star_frame, ICON_STAR, theme.icon_default_px_size, theme.color_accent1);
		tree.draw_order(star_icon)		= tree.draw_order(item.star_frame);

		const bool is_favourite = kind == grid_item_kind_e::asset && is_asset_favourite(guid);
		tree.set_visible(item.star_frame, is_favourite);

		update_asset_item_background(item);
		_asset_grid_rows.push_back(item.root);
		_asset_grid_items.push_back(item);
	}

	void editor_panel_assets_t::update_asset_item_background(const asset_grid_item_t& item)
	{
		const editor_theme_t& theme				 = editor_theme_t::get();
		const bool			  selected			 = is_item_selected(item.guid, item.kind);
		const vec4f_t		  selected_color	 = _focused ? theme.color_accent0 : theme.color_outline_light;
		const vec4f_t		  selected_color_dim = _focused ? theme.color_accent0_dim : theme.color_outline_light;

		if (item.info_frame == item.root)
		{
			ui::vg_rect_paint_t root_rect = {};
			root_rect.fill_color_a		  = selected ? selected_color_dim : vec4f_t{0.0f, 0.0f, 0.0f, 0.0f};
			root_rect.fill_color_b		  = selected ? selected_color : vec4f_t{0.0f, 0.0f, 0.0f, 0.0f};
			root_rect.gradient			  = selected ? ui::vg_gradient_e::horizontal : ui::vg_gradient_e::none;
			_ui->get_paint().set_rect(item.root, root_rect);
			_ui->get_paint().set_hover_color(item.root, selected ? selected_color : theme.color_panel_light);
		}
		else
		{
			ui::vg_rect_paint_t root_rect = {};

			if (selected)
			{
				root_rect.fill_color_a		= _focused ? theme.color_tree_selected_a : theme.color_panel_light;
				root_rect.fill_color_b		= _focused ? theme.color_tree_selected_b : theme.color_panel;
				root_rect.outline_color		= _focused ? theme.color_accent0_light : theme.color_panel_light2;
				root_rect.outline_thickness = theme.border_thickness;
				root_rect.gradient			= ui::vg_gradient_e::vertical;
			}
			else
			{
				root_rect.fill_color_a		= theme.color_panel;
				root_rect.fill_color_b		= theme.color_panel;
				root_rect.outline_color		= theme.color_outline_light;
				root_rect.outline_thickness = theme.outline_thickness;
			}

			_ui->get_paint().set_rect(item.root, root_rect);
			_ui->get_paint().set_hover_color(item.root, selected ? (_focused ? theme.color_tree_selected_hover : theme.color_panel_light1) : theme.color_panel_light);
			_ui->get_paint().set_press_color(item.root, theme.color_light);
		}
	}

	void editor_panel_assets_t::update_all_selection_backgrounds()
	{
		for (size_t i = 0; i < _visible_folder_row_count; ++i)
			update_folder_row_background(_folder_rows[i]);

		for (const asset_grid_item_t& item : _asset_grid_items)
			update_asset_item_background(item);
	}

	bool editor_panel_assets_t::is_item_selected(sid_t guid, grid_item_kind_e kind) const
	{
		const vector_t<sid_t>& list = kind == grid_item_kind_e::asset ? _selected_asset_guids : _selected_source_guids;
		return std::find(list.begin(), list.end(), guid) != list.end();
	}

	size_t editor_panel_assets_t::find_grid_item_index(sid_t guid, grid_item_kind_e kind) const
	{
		for (size_t i = 0; i < _asset_grid_items.size(); ++i)
		{
			if (_asset_grid_items[i].guid == guid && _asset_grid_items[i].kind == kind)
				return i;
		}

		return SIZE_MAX;
	}

	const editor_panel_assets_t::asset_grid_item_t* editor_panel_assets_t::find_grid_item_by_widget(ui::widget_id_t id) const
	{
		for (const asset_grid_item_t& item : _asset_grid_items)
		{
			if (item.root == id)
				return &item;
		}

		return nullptr;
	}

	void editor_panel_assets_t::select_grid_item(sid_t guid, grid_item_kind_e kind, bool extend_range, bool toggle)
	{
		const size_t clicked_index = find_grid_item_index(guid, kind);

		if (clicked_index == SIZE_MAX)
			return;

		if (extend_range)
		{
			const size_t anchor_index = find_grid_item_index(_item_selection_anchor_guid, _item_selection_anchor_kind);
			_selected_asset_guids.resize(0);
			_selected_source_guids.resize(0);

			if (anchor_index != SIZE_MAX)
			{
				const size_t start = math::min(anchor_index, clicked_index);
				const size_t end   = math::max(anchor_index, clicked_index);

				for (size_t i = start; i <= end; ++i)
				{
					if (_asset_grid_items[i].kind == grid_item_kind_e::asset)
						_selected_asset_guids.push_back(_asset_grid_items[i].guid);
					else
						_selected_source_guids.push_back(_asset_grid_items[i].guid);
				}
			}
			else
			{
				if (kind == grid_item_kind_e::asset)
					_selected_asset_guids.push_back(guid);
				else
					_selected_source_guids.push_back(guid);

				_item_selection_anchor_guid = guid;
				_item_selection_anchor_kind = kind;
			}
		}
		else if (toggle)
		{
			vector_t<sid_t>& list = kind == grid_item_kind_e::asset ? _selected_asset_guids : _selected_source_guids;
			const auto		 it	  = std::find(list.begin(), list.end(), guid);

			if (it != list.end())
				list.erase(it);
			else
				list.push_back(guid);

			_item_selection_anchor_guid = guid;
			_item_selection_anchor_kind = kind;
		}
		else
		{
			_selected_asset_guids.resize(0);
			_selected_source_guids.resize(0);

			if (kind == grid_item_kind_e::asset)
				_selected_asset_guids.push_back(guid);
			else
				_selected_source_guids.push_back(guid);

			_item_selection_anchor_guid = guid;
			_item_selection_anchor_kind = kind;
		}

		for (const asset_grid_item_t& item : _asset_grid_items)
			update_asset_item_background(item);

		notify_asset_selection_changed();
	}

	void editor_panel_assets_t::clear_item_selection()
	{
		const bool had_asset_selection = !_selected_asset_guids.empty();

		_selected_asset_guids.resize(0);
		_selected_source_guids.resize(0);
		_item_selection_anchor_guid = NULL_SID;

		for (const asset_grid_item_t& item : _asset_grid_items)
			update_asset_item_background(item);

		if (had_asset_selection)
			notify_asset_selection_changed();
	}

	void editor_panel_assets_t::select_all_visible_items()
	{
		_selected_asset_guids.resize(0);
		_selected_source_guids.resize(0);

		for (const asset_grid_item_t& item : _asset_grid_items)
		{
			if (item.kind == grid_item_kind_e::asset)
				_selected_asset_guids.push_back(item.guid);
			else
				_selected_source_guids.push_back(item.guid);
		}

		if (!_asset_grid_items.empty())
		{
			_item_selection_anchor_guid = _asset_grid_items.back().guid;
			_item_selection_anchor_kind = _asset_grid_items.back().kind;
		}
		else
			_item_selection_anchor_guid = NULL_SID;

		for (const asset_grid_item_t& item : _asset_grid_items)
			update_asset_item_background(item);

		notify_asset_selection_changed();
	}

	bool editor_panel_assets_t::is_focus_in_folder_pane() const
	{
		const ui::widget_id_t focused = _ui->get_input().get_focused();

		if (focused == _left_pane_body)
			return true;

		return find_folder_row_by_widget(focused) != nullptr;
	}

	bool editor_panel_assets_t::is_focus_in_asset_items() const
	{
		const ui::widget_id_t focused = _ui->get_input().get_focused();

		if (focused == _body_pane_mid)
			return true;

		return find_grid_item_by_widget(focused) != nullptr;
	}

	void editor_panel_assets_t::scroll_widget_into_view(ui::widget_id_t container, ui::widget_id_t widget, editor_scrollbar_t& scrollbar)
	{
		if (container == NULL_WIDGET || widget == NULL_WIDGET)
			return;

		const ui::layout_tree_t& tree		   = _ui->get_tree();
		const ui::layout_in_t&	 container_in  = tree.in_const(container);
		const ui::layout_out_t&	 container_out = tree.out(container);
		const ui::layout_out_t&	 widget_out	   = tree.out(widget);

		if (container_out.max_scroll.y <= 0.0f || container_out.size.y <= 0.0f || widget_out.size.y <= 0.0f)
			return;

		const f32 scale		  = ui::get_valid_scale(_ui->get_ui_scale());
		const f32 view_top	  = container_out.pos.y;
		const f32 view_bottom = container_out.pos.y + container_out.size.y;
		const f32 item_top	  = widget_out.pos.y;
		const f32 item_bottom = widget_out.pos.y + widget_out.size.y;
		f32		  scroll_y	  = container_in.scroll_offset.y;

		if (item_top < view_top)
			scroll_y += (view_top - item_top) / scale;
		else if (item_bottom > view_bottom)
			scroll_y -= (item_bottom - view_bottom) / scale;
		else
			return;

		scrollbar.set_scroll_y_immediate(math::clamp(scroll_y, -container_out.max_scroll.y, 0.0f));
	}

	void editor_panel_assets_t::start_folder_payload(sid_t folder_guid)
	{
		editor_payload_controller_t& payload_controller = editor_payload_controller_t::get();

		if (payload_controller.is_payload_active())
			return;

		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		_payload_folder_guids.resize(0);

		if (is_folder_selected(folder_guid))
		{
			for (sid_t selected_guid : _selected_folder_guids)
			{
				const editor_asset_folder_t* folder = manager.find_folder(selected_guid);

				if (folder != nullptr && !folder->is_engine_asset)
					_payload_folder_guids.push_back(selected_guid);
			}
		}

		if (_payload_folder_guids.empty())
		{
			const editor_asset_folder_t* folder = manager.find_folder(folder_guid);

			if (folder != nullptr && !folder->is_engine_asset)
				_payload_folder_guids.push_back(folder_guid);
		}

		if (_payload_folder_guids.empty())
			return;

		if (_payload_folder_guids.size() == 1)
		{
			_payload_folder_guid				= _payload_folder_guids.front();
			const editor_asset_folder_t* folder = manager.find_folder(_payload_folder_guid);
			const string_t				 name	= folder != nullptr ? get_leaf_name(folder->relative_path) : "Folder";
			payload_controller.create_payload(name.c_str(), editor_payload_type_e::asset_folder, &_payload_folder_guid);
			return;
		}

		char  text[64] = {};
		char* cur	   = text;
		char_util::append_u64(cur, text + sizeof(text), _payload_folder_guids.size());
		char_util::append(cur, text + sizeof(text), " folders");
		payload_controller.create_payload(text, editor_payload_type_e::asset_folder_multi, &_payload_folder_guids);
	}

	void editor_panel_assets_t::start_asset_payload(sid_t asset_guid)
	{
		editor_payload_controller_t& payload_controller = editor_payload_controller_t::get();

		if (payload_controller.is_payload_active())
			return;

		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		_payload_asset_guids.resize(0);

		if (is_item_selected(asset_guid, grid_item_kind_e::asset))
		{
			for (sid_t selected_guid : _selected_asset_guids)
			{
				if (manager.find_asset(selected_guid) != nullptr)
					_payload_asset_guids.push_back(selected_guid);
			}
		}

		if (_payload_asset_guids.empty() && manager.find_asset(asset_guid) != nullptr)
			_payload_asset_guids.push_back(asset_guid);

		if (_payload_asset_guids.empty())
			return;

		if (_payload_asset_guids.size() == 1)
		{
			_payload_asset_guid			= _payload_asset_guids.front();
			const editor_asset_t* asset = manager.find_asset(_payload_asset_guid);
			const string_t		  name	= asset != nullptr ? get_asset_display_name(*asset) : "Asset";
			payload_controller.create_payload(name.c_str(), editor_payload_type_e::asset, &_payload_asset_guid);
			return;
		}

		char  text[64] = {};
		char* cur	   = text;
		char_util::append_u64(cur, text + sizeof(text), _payload_asset_guids.size());
		char_util::append(cur, text + sizeof(text), " assets");
		payload_controller.create_payload(text, editor_payload_type_e::asset_multi, &_payload_asset_guids);
	}

	void editor_panel_assets_t::update_drop_target_highlight(sid_t target_folder_guid, bool root_highlight)
	{
		if (_drop_target_folder_guid == target_folder_guid && _drop_target_root == root_highlight)
			return;

		const sid_t prev_folder	 = _drop_target_folder_guid;
		const bool	prev_root	 = _drop_target_root;
		_drop_target_folder_guid = target_folder_guid;
		_drop_target_root		 = root_highlight;

		if (prev_folder != _drop_target_folder_guid)
		{
			for (size_t i = 0; i < _visible_folder_row_count; ++i)
			{
				if (_folder_rows[i].folder_guid == prev_folder || _folder_rows[i].folder_guid == _drop_target_folder_guid)
					update_folder_row_background(_folder_rows[i]);
			}
		}

		if (prev_root != _drop_target_root)
		{
			const editor_theme_t& theme			 = editor_theme_t::get();
			ui::vg_rect_paint_t	  left_body_rect = {};
			left_body_rect.fill_color_a			 = theme.color_frame;
			left_body_rect.fill_color_b			 = theme.color_frame;

			if (_drop_target_root)
			{
				left_body_rect.outline_thickness = theme.border_thickness;
				left_body_rect.outline_color	 = theme.color_accent0;
			}

			_ui->get_paint().set_rect(_left_pane_body, left_body_rect);
		}
	}

	bool editor_panel_assets_t::create_prefabs_from_entity_payloads(span_t<const editor_entity_payload_t> entities, sid_t target_folder_guid)
	{
		if (entities.data == nullptr || entities.size == 0 || editor_project_t::get()._runtime.assets_path.empty())
			return false;

		const auto& manager = editor_asset_manager_t::get();
		auto&		worlds	= editor_world_controller_t::get();
		string_t	prefix	= {};

		if (target_folder_guid != NULL_SID)
		{
			const auto* folder = manager.find_folder(target_folder_guid);

			if (folder == nullptr || folder->is_engine_asset)
				return false;

			prefix = folder->relative_path + '/';
		}

		_pending_prefabs.resize(0);
		_pending_prefabs.reserve(entities.size);
		_prefab_folder_guid							 = target_folder_guid;
		frame_hash_map_t<sid_t, bool> conflicts		 = {};
		size_t						  first_conflict = 0;

		for (const editor_entity_payload_t& payload : entities)
		{
			if (!worlds.is_world_valid(payload.world))
				continue;

			const world_t& world = worlds.get_editor_world(payload.world)->get_world();

			if (payload.entity == NULL_ENTITY_ID || !world.is_alive(payload.entity))
				continue;

			const char*			  entity_name = world.get_entity_name(payload.entity);
			const char*			  name		  = entity_name != nullptr && editor_directories_t::is_valid_asset_name(entity_name) ? entity_name : "prefab";
			const editor_asset_t* existing	  = manager.find_asset_by_path(prefix + name + ".sfg_asset");
			sid_t				  target	  = NULL_SID;

			if (existing != nullptr && existing->descriptor == "prefab"_hs && !existing->runtime.is_engine_asset)
			{
				const char* error = nullptr;

				if (!world_cooker_t::can_make_prefab_chain(world, payload.entity, &error))
				{
					editor_notification_controller_t::get().push_log_notification({.message = error, .severity = editor_notification_severity_e::error});
					continue;
				}

				if (conflicts.try_emplace(existing->guid, true).second)
				{
					target = existing->guid;

					if (conflicts.size() == 1)
						first_conflict = _pending_prefabs.size();
				}
			}

			_pending_prefabs.push_back({.name = name, .entity = world.get_entity_guid(payload.entity), .existing = target, .world = payload.world});
		}

		if (conflicts.empty())
			return finish_prefab_drop(false);

		char message[512] = {};

		if (conflicts.size() == 1)
			std::snprintf(message, sizeof(message), "A prefab named '%s' already exists. Overwrite it or create a numbered copy?", _pending_prefabs[first_conflict].name.c_str());
		else
			std::snprintf(message, sizeof(message), "%zu prefabs already exist. Overwrite them or create numbered copies?", conflicts.size());

		const editor_modal_button_desc_t buttons[] = {
			{.text = "Cancel", .callback = [](void* data) { static_cast<editor_panel_assets_t*>(data)->_pending_prefabs.resize(0); }, .user_data = this},
			{.text = conflicts.size() == 1 ? "Create Copy" : "Create Copies", .callback = [](void* data) { static_cast<editor_panel_assets_t*>(data)->finish_prefab_drop(false); }, .user_data = this},
			{.text = "Overwrite", .callback = [](void* data) { static_cast<editor_panel_assets_t*>(data)->finish_prefab_drop(true); }, .user_data = this, .style = editor_widget_button_style_e::accent_subtle},
		};

		editor_modal_controller_t::find(*_ui)->request_modal({
			.title		  = conflicts.size() == 1 ? "Overwrite Prefab" : "Overwrite Prefabs",
			.description  = message,
			.buttons	  = buttons,
			.button_count = static_cast<u16>(sizeof(buttons) / sizeof(buttons[0])),
			.severity	  = editor_modal_severity_e::warning,
		});

		return true;
	}

	bool editor_panel_assets_t::finish_prefab_drop(bool overwrite)
	{
		auto&	 manager	   = editor_asset_manager_t::get();
		auto&	 operations	   = manager.get_operations();
		auto&	 worlds		   = editor_world_controller_t::get();
		auto&	 notifications = editor_notification_controller_t::get();
		string_t prefix		   = {};

		if (_prefab_folder_guid != NULL_SID)
		{
			const auto* folder = manager.find_folder(_prefab_folder_guid);

			if (folder == nullptr || folder->is_engine_asset)
			{
				_pending_prefabs.resize(0);
				notifications.push_log_notification({.message = "The destination folder is no longer available.", .severity = editor_notification_severity_e::error});
				return false;
			}

			prefix = folder->relative_path + '/';
		}

		const string_t directory = editor_project_t::get()._runtime.assets_path + prefix;
		bool		   created	 = false;

		for (const pending_prefab_t& pending : _pending_prefabs)
		{
			if (!worlds.is_world_valid(pending.world))
				continue;

			world_t&		  world	 = worlds.get_editor_world(pending.world)->get_world();
			const entity_id_t entity = world.find_by_guid(pending.entity);

			if (entity == NULL_ENTITY_ID)
				continue;

			const char* error = nullptr;

			if (!world_cooker_t::can_make_prefab_chain(world, entity, &error))
			{
				notifications.push_log_notification({.message = error, .severity = editor_notification_severity_e::error});
				continue;
			}

			sid_t guid = NULL_SID;

			if (overwrite && pending.existing != NULL_SID)
			{
				const editor_asset_t* asset = manager.find_asset_by_path(prefix + pending.name + ".sfg_asset");

				if (asset == nullptr || asset->guid != pending.existing || asset->descriptor != "prefab"_hs)
				{
					notifications.push_log_notification({.message = "The target prefab changed. Drop the entity again.", .severity = editor_notification_severity_e::error});
					continue;
				}

				guid				  = asset->guid;
				nlohmann::json prefab = {};

				if (!world_cooker_t::entity_to_prefab_json(world, entity, prefab))
					continue;

				if (!operations.save_asset({.guid = guid, .source = editor_asset_value_t::take_json(prefab)}))
					continue;
			}
			else
			{
				string_t name	= pending.name;
				u32		 suffix = 1;

				while (file_system_t::exists((directory + name + ".sfg_asset").c_str()))
					name = pending.name + '_' + std::to_string(suffix++);

				if (!editor_asset_creator_t::create_prefab_from_entity(world, entity, _prefab_folder_guid, name.c_str(), false, &guid))
					continue;
			}

			world_cooker_t::make_prefab_chain(world, entity, guid);
			worlds.mark_world_dirty(pending.world);
			created = true;
		}

		_pending_prefabs.resize(0);

		if (!created)
			return false;

		clear_item_selection();
		refresh_folder_rows();

		if (editor_panel_t* entities_panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
			static_cast<editor_panel_entities_t*>(entities_panel)->refresh_entities();

		if (editor_panel_t* inspector_panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR))
			static_cast<editor_panel_inspector_t*>(inspector_panel)->refresh_from_selection();

		return true;
	}

	void editor_panel_assets_t::notify_asset_selection_changed()
	{
		if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR))
			static_cast<editor_panel_inspector_t*>(panel)->on_asset_selection_changed();
	}

	bool editor_panel_assets_t::is_asset_selection_empty() const
	{
		return _selected_asset_guids.empty();
	}

	void editor_panel_assets_t::collect_selected_asset_guids(frame_vector_t<sid_t>& out_guids) const
	{
		out_guids.resize(0);
		out_guids.reserve(_selected_asset_guids.size());

		for (sid_t guid : _selected_asset_guids)
			out_guids.push_back(guid);
	}

	sid_t editor_panel_assets_t::get_single_selected_asset_guid() const
	{
		return _selected_asset_guids.size() == 1 ? _selected_asset_guids.front() : NULL_SID;
	}

	bool editor_panel_assets_t::show_asset(sid_t asset_guid)
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		const editor_asset_t*		  asset	  = manager.find_asset(asset_guid);

		if (asset == nullptr || asset->runtime.is_engine_asset)
			return false;

		sid_t folder_guid = asset->runtime.parent_folder_guid;
		sid_t walk_guid	  = folder_guid;

		while (walk_guid != NULL_SID)
		{
			const editor_asset_folder_t* folder = manager.find_folder(walk_guid);

			if (folder == nullptr)
				break;

			if (folder->parent_folder_guid != NULL_SID && !is_folder_expanded(folder->parent_folder_guid))
				_expanded_folder_guids.push_back(folder->parent_folder_guid);

			walk_guid = folder->parent_folder_guid;
		}

		const bool had_filter = !_asset_search_str.empty() || _asset_type_filter != NULL_SID || _asset_favourites_only;

		if (_folder_favourites_only)
		{
			_folder_favourites_only = false;
			_folder_favourites_only_button.set_toggled(false);
		}

		if (_asset_favourites_only)
		{
			_asset_favourites_only = false;
			_asset_favourites_only_button.set_toggled(false);
		}

		if (!_asset_search_str.empty())
		{
			_asset_search_str.resize(0);
			_asset_search_str_lower.resize(0);
			_asset_search_input.set_text("");
		}

		_asset_type_filter = NULL_SID;
		_asset_type_dropdown.refresh_title();

		refresh_folder_rows();

		const sid_t prev_folder = _selected_folder_guid;

		if (folder_guid != NULL_SID)
		{
			select_folder(folder_guid, false, false);

			if (prev_folder == _selected_folder_guid && had_filter)
				refresh_asset_grid(false);
		}
		else
		{
			clear_folder_selection();
			refresh_asset_grid(false);
		}

		select_grid_item(asset_guid, grid_item_kind_e::asset, false, false);

		const size_t item_index = find_grid_item_index(asset_guid, grid_item_kind_e::asset);

		if (item_index != SIZE_MAX)
		{
			_pending_focus_asset_guid  = NULL_SID;
			_pending_scroll_asset_guid = asset_guid;
			_ui->get_input().set_focus(_asset_grid_items[item_index].root, false);
		}
		else
		{
			_pending_focus_asset_guid  = asset_guid;
			_pending_scroll_asset_guid = asset_guid;
			_ui->get_input().set_focus(_body_pane_mid, false);
		}

		return true;
	}

	// -----------------------------------------------------------------------------
	// layout & menus
	// -----------------------------------------------------------------------------

	void editor_panel_assets_t::apply_pane_split()
	{
		_ui->get_tree().in(_left_pane).size_value.x = _pane_split;
		_grid_dirty									= true;
	}

	void editor_panel_assets_t::build_folder_context_menu(bool allow_folder_actions)
	{
		_action_menu_rows.clear();
		_create_menu_rows.clear();
		_create_menu_subrows.clear();
		_create_menu_entries.clear();

		const editor_asset_manager_t& manager		= editor_asset_manager_t::get();
		const editor_asset_folder_t*  active_folder = _selected_folder_guid != NULL_SID ? manager.find_folder(_selected_folder_guid) : nullptr;
		const bool					  is_engine		= active_folder != nullptr && active_folder->is_engine_asset;
		const bool					  multi_folder	= _selected_folder_guids.size() > 1;
		const bool					  can_create	= !is_engine && !multi_folder;

		bool has_mutable_selected_folder = false;

		for (sid_t folder_guid : _selected_folder_guids)
		{
			if (folder_guid == NULL_SID)
				continue;

			const editor_asset_folder_t* f = manager.find_folder(folder_guid);

			if (f != nullptr && !f->is_engine_asset)
			{
				has_mutable_selected_folder = true;
				break;
			}
		}

		const hash_map_t<sid_t, editor_asset_descriptor_t>& descriptors = manager.get_descriptors();

		frame_vector_t<const editor_asset_descriptor_t*> creatable = {};
		creatable.reserve(descriptors.size());

		for (const auto& pair : descriptors)
		{
			const editor_asset_descriptor_t& descriptor = pair.second;

			if (descriptor.create_menu_items.empty() || descriptor.on_create_menu == nullptr)
				continue;

			creatable.push_back(&descriptor);
		}

		std::sort(creatable.begin(), creatable.end(), [](const editor_asset_descriptor_t* a, const editor_asset_descriptor_t* b) { return std::strcmp(a->display_name, b->display_name) < 0; });

		_create_menu_subrows.reserve(creatable.size());
		_create_menu_rows.reserve(creatable.size() + 1);

		_create_menu_rows.push_back({
			.text	 = "Folder",
			.command = assets_cmd_create_folder,
		});

		for (const editor_asset_descriptor_t* descriptor : creatable)
		{
			if (descriptor->create_menu_items.size() == 1)
			{
				const editor_asset_create_menu_item_t& item	   = descriptor->create_menu_items[0];
				const char*							   label   = item.title[0] != '\0' ? item.title : descriptor->display_name;
				const u16							   command = static_cast<u16>(assets_cmd_create_asset_first + _create_menu_entries.size());

				create_menu_entry_t entry = {};
				entry.descriptor_type	  = descriptor->asset_type;
				entry.item_id			  = item.id;
				copy_title(entry.title, label);
				_create_menu_entries.push_back(entry);

				_create_menu_rows.push_back({
					.text	 = label,
					.command = command,
				});
			}
			else
			{
				_create_menu_subrows.emplace_back();
				vector_t<editor_action_menu_row_desc_t>& subrows = _create_menu_subrows.back();
				subrows.reserve(descriptor->create_menu_items.size());

				for (const editor_asset_create_menu_item_t& item : descriptor->create_menu_items)
				{
					const u16 command = static_cast<u16>(assets_cmd_create_asset_first + _create_menu_entries.size());

					create_menu_entry_t entry = {};
					entry.descriptor_type	  = descriptor->asset_type;
					entry.item_id			  = item.id;
					copy_title(entry.title, item.title);
					_create_menu_entries.push_back(entry);

					subrows.push_back({
						.text	 = item.title,
						.command = command,
					});
				}

				_create_menu_rows.push_back({
					.text		 = descriptor->display_name,
					.children	 = subrows.data(),
					.child_count = static_cast<u16>(subrows.size()),
				});
			}
		}

		const bool folder_ops_enabled = allow_folder_actions && has_mutable_selected_folder;
		const bool can_rename_folder  = folder_ops_enabled && _selected_folder_guids.size() == 1;

		_action_menu_rows.push_back({
			.text		 = "Create",
			.children	 = _create_menu_rows.data(),
			.child_count = static_cast<u16>(_create_menu_rows.size()),
			.disabled	 = !can_create,
		});
		_action_menu_rows.push_back({
			.text	  = "Import",
			.command  = assets_cmd_import,
			.disabled = !can_create,
		});
		_action_menu_rows.push_back({
			.text	  = "Rename",
			.shortcut = "F2",
			.command  = assets_cmd_rename_folder,
			.disabled = !can_rename_folder,
		});
		_action_menu_rows.push_back({
			.text	  = "Duplicate",
			.shortcut = "CTRL+D",
			.command  = assets_cmd_duplicate_folder,
			.disabled = !folder_ops_enabled,
		});
		_action_menu_rows.push_back({
			.text	  = "Delete",
			.shortcut = "X / DEL",
			.command  = assets_cmd_delete_folder,
			.disabled = !folder_ops_enabled,
		});
		_action_menu_rows.push_back({
			.text			= "Toggle Favourite",
			.icon			= ICON_STAR,
			.icon_color		= editor_theme_t::get().color_accent1,
			.command		= assets_cmd_toggle_favourite,
			.has_icon_color = true,
			.disabled		= !folder_ops_enabled,
		});
		_action_menu_rows.push_back({
			.text	  = "Open In OS",
			.command  = assets_cmd_open_folder_os,
			.disabled = multi_folder || is_engine,
		});
	}

	void editor_panel_assets_t::build_asset_context_menu()
	{
		_action_menu_rows.clear();

		const editor_asset_manager_t& manager		  = editor_asset_manager_t::get();
		bool						  has_user_assets = false;

		for (sid_t guid : _selected_asset_guids)
		{
			const editor_asset_t* asset = manager.find_asset(guid);

			if (asset != nullptr && !asset->runtime.is_engine_asset)
			{
				has_user_assets = true;
				break;
			}
		}

		const bool			  single_asset	   = _selected_asset_guids.size() == 1 && _selected_source_guids.empty();
		const editor_asset_t* selected_asset   = single_asset ? manager.find_asset(_selected_asset_guids[0]) : nullptr;
		const bool			  can_rename_asset = selected_asset != nullptr && !selected_asset->runtime.is_engine_asset;
		const bool			  is_skeleton	   = selected_asset != nullptr && selected_asset->descriptor == "skeleton"_hs;
		const bool			  can_open_os	   = (_selected_asset_guids.size() + _selected_source_guids.size()) == 1;

		_action_menu_rows.push_back({
			.text	  = "Rename",
			.shortcut = "F2",
			.command  = assets_item_cmd_rename,
			.disabled = !can_rename_asset,
		});
		_action_menu_rows.push_back({
			.text	  = "Duplicate",
			.shortcut = "CTRL+D",
			.command  = assets_item_cmd_duplicate,
			.disabled = !has_user_assets,
		});
		_action_menu_rows.push_back({
			.text	  = "Delete",
			.shortcut = "X / DEL",
			.command  = assets_item_cmd_delete,
			.disabled = !has_user_assets,
		});
		_action_menu_rows.push_back({
			.text			= "Toggle Favourite",
			.icon			= ICON_STAR,
			.icon_color		= editor_theme_t::get().color_accent1,
			.command		= assets_item_cmd_toggle_favourite,
			.has_icon_color = true,
			.disabled		= !has_user_assets,
		});
		_action_menu_rows.push_back({
			.text	  = "Create Ragdoll",
			.command  = assets_item_cmd_create_ragdoll,
			.disabled = !is_skeleton,
		});
		_action_menu_rows.push_back({
			.text	  = "Show In OS",
			.command  = assets_item_cmd_open_os,
			.disabled = !can_open_os,
		});
	}

	void editor_panel_assets_t::open_folder_context_menu(const vec2f_t& pos, bool allow_folder_actions)
	{
		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_pending_create_entry	= -1;
		_pending_import_command = 0;
		_pending_create_folder	= false;
		_pending_rename_folder	= false;
		_pending_rename_asset	= false;
		_context_menu_pos		= pos;

		build_folder_context_menu(allow_folder_actions);

		editor_action_menu_desc_t desc = {};
		desc.rows					   = _action_menu_rows.data();
		desc.row_count				   = static_cast<u16>(_action_menu_rows.size());
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_folder_menu_command;
		desc.command_user_data		   = this;
		desc.closed_fn				   = on_action_menu_closed;
		desc.closed_user_data		   = this;
		menu->request_action_menu(desc);
	}

	void editor_panel_assets_t::open_asset_context_menu(const vec2f_t& pos)
	{
		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_pending_create_entry	= -1;
		_pending_import_command = 0;
		_pending_create_folder	= false;
		_pending_rename_folder	= false;
		_pending_rename_asset	= false;
		_context_menu_pos		= pos;

		build_asset_context_menu();

		editor_action_menu_desc_t desc = {};
		desc.rows					   = _action_menu_rows.data();
		desc.row_count				   = static_cast<u16>(_action_menu_rows.size());
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_asset_menu_command;
		desc.command_user_data		   = this;
		desc.closed_fn				   = on_action_menu_closed;
		desc.closed_user_data		   = this;
		menu->request_action_menu(desc);
	}

	void editor_panel_assets_t::open_create_asset_popup()
	{
		if (_pending_create_entry < 0 || static_cast<size_t>(_pending_create_entry) >= _create_menu_entries.size())
			return;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		const create_menu_entry_t& entry			= _create_menu_entries[static_cast<size_t>(_pending_create_entry)];
		char					   default_name[64] = {};
		make_default_asset_name(entry.title, default_name);

		editor_input_popup_desc_t desc = {};
		desc.submitted				   = on_create_popup_submitted;
		desc.cancelled				   = on_create_popup_cancelled;
		desc.user_data				   = this;
		desc.text					   = default_name;
		desc.placeholder			   = "Asset Name";
		desc.pos					   = _context_menu_pos;
		desc.width					   = editor_theme_t::get().item_width;
		popup->request_input_popup(desc);
	}

	void editor_panel_assets_t::open_create_folder_popup()
	{
		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		editor_input_popup_desc_t desc = {};
		desc.submitted				   = on_create_folder_popup_submitted;
		desc.user_data				   = this;
		desc.text					   = "new_folder";
		desc.placeholder			   = "Folder Name";
		desc.pos					   = _context_menu_pos;
		desc.width					   = editor_theme_t::get().item_width;
		popup->request_input_popup(desc);
	}

	void editor_panel_assets_t::open_rename_folder_popup()
	{
		if (_selected_folder_guids.size() != 1)
			return;

		const sid_t					 folder_guid = _selected_folder_guids.front();
		const editor_asset_folder_t* folder		 = editor_asset_manager_t::get().find_folder(folder_guid);

		if (folder == nullptr || folder->is_engine_asset)
			return;

		const size_t row_index = find_visible_folder_index(folder_guid);

		if (row_index == SIZE_MAX)
			return;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		const ui::layout_out_t& row_out	 = _ui->get_tree().out(_folder_rows[row_index].root);
		const f32				scale	 = ui::get_valid_scale(_ui->get_ui_scale());
		const string_t			cur_name = get_leaf_name(folder->relative_path);

		_rename_target_guid = folder_guid;

		editor_input_popup_desc_t desc = {};
		desc.submitted				   = on_rename_folder_popup_submitted;
		desc.user_data				   = this;
		desc.text					   = cur_name.c_str();
		desc.placeholder			   = "Folder Name";
		desc.pos					   = row_out.pos;
		desc.width					   = math::max(row_out.size.x / scale, editor_theme_t::get().item_width);
		popup->request_input_popup(desc);
	}

	void editor_panel_assets_t::open_rename_asset_popup()
	{
		if (_selected_asset_guids.size() != 1 || !_selected_source_guids.empty())
			return;

		const sid_t			  asset_guid = _selected_asset_guids.front();
		const editor_asset_t* asset		 = editor_asset_manager_t::get().find_asset(asset_guid);

		if (asset == nullptr || asset->runtime.is_engine_asset)
			return;

		const size_t item_index = find_grid_item_index(asset_guid, grid_item_kind_e::asset);

		if (item_index == SIZE_MAX)
			return;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		const ui::layout_out_t& item_out = _ui->get_tree().out(_asset_grid_items[item_index].root);
		const f32				scale	 = ui::get_valid_scale(_ui->get_ui_scale());
		const string_t			cur_name = get_asset_display_name(*asset);

		_rename_target_guid = asset_guid;

		editor_input_popup_desc_t desc = {};
		desc.submitted				   = on_rename_asset_popup_submitted;
		desc.user_data				   = this;
		desc.text					   = cur_name.c_str();
		desc.placeholder			   = "Asset Name";
		desc.pos					   = item_out.pos;
		desc.width					   = math::max(item_out.size.x / scale, editor_theme_t::get().item_width);
		popup->request_input_popup(desc);
	}

	// -----------------------------------------------------------------------------
	// operations
	// -----------------------------------------------------------------------------

	void editor_panel_assets_t::delete_selected_folders()
	{
		frame_vector_t<sid_t> guids = {};

		for (sid_t folder_guid : _selected_folder_guids)
		{
			if (folder_guid != NULL_SID)
				guids.push_back(folder_guid);
		}

		if (guids.empty())
			return;

		editor_asset_manager_t::get().get_operations().delete_folders({.data = guids.data(), .size = guids.size()});

		for (sid_t folder_guid : guids)
		{
			const auto it = std::find(_favourite_folder_guids.begin(), _favourite_folder_guids.end(), folder_guid);

			if (it != _favourite_folder_guids.end())
				_favourite_folder_guids.erase(it);
		}

		refresh_folder_rows();
	}

	void editor_panel_assets_t::duplicate_selected_folders()
	{
		frame_vector_t<sid_t> guids = {};

		for (sid_t folder_guid : _selected_folder_guids)
		{
			if (folder_guid != NULL_SID)
				guids.push_back(folder_guid);
		}

		if (guids.empty())
			return;

		editor_asset_manager_t::get().get_operations().duplicate_folders({.data = guids.data(), .size = guids.size()});
		refresh_folder_rows();
	}

	void editor_panel_assets_t::open_selected_folder_in_os()
	{
		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return;

		string_t full_path = assets_path;

		if (_selected_folder_guid != NULL_SID)
		{
			const editor_asset_folder_t* folder = editor_asset_manager_t::get().find_folder(_selected_folder_guid);

			if (folder == nullptr || folder->is_engine_asset)
				return;

			full_path += folder->relative_path;
		}

		process_t::open_directory(full_path.c_str());
	}

	void editor_panel_assets_t::delete_selected_assets()
	{
		if (_selected_asset_guids.empty())
			return;

		frame_vector_t<sid_t> guids = {};
		guids.assign(_selected_asset_guids.begin(), _selected_asset_guids.end());

		editor_asset_manager_t::get().get_operations().delete_assets({.data = guids.data(), .size = guids.size()});

		for (sid_t asset_guid : guids)
		{
			const auto it = std::find(_favourite_asset_guids.begin(), _favourite_asset_guids.end(), asset_guid);

			if (it != _favourite_asset_guids.end())
				_favourite_asset_guids.erase(it);
		}

		refresh_asset_grid(true);
	}

	void editor_panel_assets_t::duplicate_selected_assets()
	{
		if (_selected_asset_guids.empty())
			return;

		frame_vector_t<sid_t> guids = {};
		guids.assign(_selected_asset_guids.begin(), _selected_asset_guids.end());

		editor_asset_manager_t::get().get_operations().duplicate_assets({.data = guids.data(), .size = guids.size()});
		refresh_asset_grid(true);
	}

	void editor_panel_assets_t::create_ragdoll_from_selected()
	{
		if (_selected_asset_guids.size() != 1)
			return;

		sid_t ragdoll_guid = NULL_SID;

		if (editor_asset_creator_t::create_ragdoll_from_skeleton(_selected_asset_guids[0], &ragdoll_guid) && ragdoll_guid != NULL_SID)
			open_asset(ragdoll_guid);
	}

	void editor_panel_assets_t::open_asset(sid_t asset_guid)
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		const editor_asset_t*		  asset	  = manager.find_asset(asset_guid);

		if (asset == nullptr)
			return;

		const string_t asset_name = file_system_t::get_filename_from_path(asset->runtime.relative_path);

		if (asset->descriptor == "shader"_hs)
		{
			string_t source_path = {};

			if (manager.resolve_source_full_path(asset->source_guid, source_path))
			{
				const string_t project_root = file_system_t::get_directory_of_file(editor_project_t::get()._runtime.path.c_str());
				process_t::open_file_in_vscode(project_root.c_str(), source_path.c_str());
			}
		}
		else if (asset->descriptor == "world"_hs)
		{
			editor_world_controller_t::get().load_main_world(asset->guid, true);
		}
		else if (asset->descriptor == "skeleton"_hs)
		{
			editor_panel_t* panel = editor_surface_controller_t::get().create_panel_instance(EDITOR_PANEL_TYPE_SKELETON_VIEWER, {}, true, asset->guid);

			if (panel != nullptr)
				static_cast<editor_panel_skeleton_viewer_t*>(panel)->set_skeleton(asset->guid, asset_name.c_str());
		}
		else if (asset->descriptor == "animation_library"_hs)
		{
			editor_panel_t* panel = editor_surface_controller_t::get().create_panel_instance(EDITOR_PANEL_TYPE_ANIMATION_LIBRARY, {}, true, asset->guid);

			if (panel != nullptr)
				static_cast<editor_panel_animation_library_t*>(panel)->set_library(asset->guid, asset_name.c_str());
		}
		else if (asset->descriptor == "ragdoll"_hs)
		{
			editor_panel_t* panel = editor_surface_controller_t::get().create_panel_instance(EDITOR_PANEL_TYPE_RAGDOLL_VIEWER, {}, true, asset->guid);

			if (panel != nullptr)
				static_cast<editor_panel_ragdoll_viewer_t*>(panel)->set_ragdoll(asset->guid, asset_name.c_str());
		}
		else if (asset->descriptor == "animation"_hs)
		{
			editor_panel_t* panel = editor_surface_controller_t::get().create_panel_instance(EDITOR_PANEL_TYPE_ANIMATION, {}, true, asset->guid);

			if (panel != nullptr)
				static_cast<editor_panel_animation_t*>(panel)->set_animation(asset->guid, asset_name.c_str());
		}
		else if (asset->descriptor == "widget"_hs)
		{
			editor_panel_t* panel = editor_surface_controller_t::get().create_panel_instance(EDITOR_PANEL_TYPE_WIDGET_EDITOR, {}, true, asset->guid);

			if (panel != nullptr)
				static_cast<editor_panel_widget_editor_t*>(panel)->set_widget(asset->guid, asset_name.c_str());
		}
	}

	void editor_panel_assets_t::open_grid_item(sid_t guid, grid_item_kind_e kind)
	{
		if (kind == grid_item_kind_e::asset)
		{
			open_asset(guid);
			return;
		}

		string_t full_path = {};

		if (editor_asset_manager_t::get().resolve_source_full_path(guid, full_path))
			process_t::open_file(full_path.c_str());
	}

	void editor_panel_assets_t::open_selected_asset_in_os()
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		string_t					  full	  = {};

		if (_selected_asset_guids.size() == 1)
		{
			const editor_asset_t* asset = manager.find_asset(_selected_asset_guids[0]);

			if (asset == nullptr)
				return;

			full = asset->runtime.is_engine_asset ? editor_directories_t::get_editor_assets() : editor_project_t::get()._runtime.assets_path;
			full += asset->runtime.relative_path;
		}
		else if (_selected_source_guids.size() == 1)
		{
			const editor_asset_source_t* source = manager.find_source(_selected_source_guids[0]);

			if (source == nullptr)
				return;

			full = source->is_engine_asset ? editor_directories_t::get_editor_assets() : editor_project_t::get()._runtime.assets_path;
			full += source->relative_path;
		}
		else
			return;

		const string_t dir = file_system_t::get_directory_of_file(full.c_str());

		if (!dir.empty())
			process_t::open_directory(dir.c_str());
	}

	// -----------------------------------------------------------------------------
	// import ui
	// -----------------------------------------------------------------------------

	void editor_panel_assets_t::request_import_files()
	{
		clear_item_selection();

		string_t extensions = {};
		editor_asset_manager_t::get().build_import_extensions_filter(extensions);

		if (extensions.empty())
			return;

		vector_t<string_t> paths = {};
		process_t::select_files("Import Assets", extensions.c_str(), paths);

		if (!paths.empty())
			request_import_assets(paths);
	}

	void editor_panel_assets_t::request_import_assets(const vector_t<string_t>& paths)
	{
		clear_pending_import();
		collect_pending_import_options(paths);

		if (_pending_import_paths.empty())
			return;

		show_pending_import_options();
	}

	void editor_panel_assets_t::collect_pending_import_options(const vector_t<string_t>& paths)
	{
		_pending_import_paths.reserve(paths.size());

		editor_asset_manager_t& asset_manager  = editor_asset_manager_t::get();
		frame_vector_t<sid_t>	descriptor_ids = {};
		descriptor_ids.reserve(8);

		for (const string_t& path : paths)
		{
			if (_pending_import_paths.size() == ASSETS_IMPORT_FILE_MAX)
				break;

			const string_t							extension = file_system_t::get_file_extension(path);
			const editor_asset_import_descriptor_t* desc	  = asset_manager.find_import_descriptor_by_extension(extension);

			if (desc == nullptr)
				continue;

			_pending_import_paths.push_back(path);

			if (std::find(descriptor_ids.begin(), descriptor_ids.end(), desc->id) == descriptor_ids.end())
				descriptor_ids.push_back(desc->id);
		}

		reflection_registry_t& registry		 = reflection_registry_t::get();
		const nlohmann::json&  saved_options = editor_settings_t::get().import_options;

		_pending_import_options.reserve(descriptor_ids.size());

		for (const sid_t descriptor_id : descriptor_ids)
		{
			const editor_asset_import_descriptor_t* desc = asset_manager.find_import_descriptor(descriptor_id);

			if (desc == nullptr || desc->options_type_id == 0)
				continue;

			const reflected_type_t* type = registry.find_type(desc->options_type_id);

			if (type == nullptr || type->size == 0 || type->alignment == 0)
			{
				SFG_ERR("import descriptor {0} references unregistered or unsized options type {1}", desc->id, desc->options_type_id);
				continue;
			}

			void* buffer = SFG_ALIGNED_MALLOC(type->alignment, type->size);

			if (buffer == nullptr)
				continue;

			SFG_MEMSET(buffer, 0, type->size);

			if (type->default_init_fn != nullptr)
				type->default_init_fn(buffer);

			if (type->name != nullptr)
			{
				const auto saved_it = saved_options.find(type->name);

				if (saved_it != saved_options.end() && !registry.type_from_json(desc->options_type_id, buffer, nullptr, *saved_it))
				{
					SFG_ERR("failed to restore import options for {0}", type->name);
					SFG_ALIGNED_FREE(buffer);
					clear_pending_import();
					return;
				}
			}

			_pending_import_options.push_back({
				.buffer				  = buffer,
				.import_descriptor_id = desc->id,
				.options_type_id	  = desc->options_type_id,
			});
		}
	}

	void editor_panel_assets_t::show_pending_import_options()
	{
		editor_asset_manager_t&							asset_manager = editor_asset_manager_t::get();
		frame_vector_t<editor_modal_cook_option_desc_t> modal_options = {};
		modal_options.reserve(_pending_import_options.size());

		for (pending_import_option_t& option : _pending_import_options)
		{
			const editor_asset_import_descriptor_t* desc = asset_manager.find_import_descriptor(option.import_descriptor_id);

			if (desc == nullptr || option.buffer == nullptr || option.options_type_id == 0)
				continue;

			modal_options.push_back({
				.object	 = option.buffer,
				.title	 = desc->display_name[0] != '\0' ? desc->display_name : "Import",
				.type_id = option.options_type_id,
			});
		}

		if (modal_options.empty())
		{
			submit_pending_import();
			return;
		}

		_cook_options_modal.set_options(modal_options.data(), static_cast<u16>(modal_options.size()));

		const editor_modal_button_desc_t buttons[] = {
			{.text = "Cancel", .callback = on_import_options_cancelled, .user_data = this, .style = editor_widget_button_style_e::normal},
			{.text = "Import", .callback = on_import_options_submitted, .user_data = this, .style = editor_widget_button_style_e::accent_subtle},
		};

		editor_modal_controller_t*		  modal	  = editor_modal_controller_t::find(*_ui);
		const editor_modal_content_desc_t content = _cook_options_modal.get_content_desc();

		modal->request_modal({
			.title		  = "Import Options",
			.description  = "Configure import and cook options for the selected assets.",
			.buttons	  = buttons,
			.content	  = &content,
			.button_count = static_cast<u16>(sizeof(buttons) / sizeof(buttons[0])),
		});
	}

	void editor_panel_assets_t::submit_pending_import()
	{
		editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();

		for (const pending_import_option_t& option : _pending_import_options)
		{
			const editor_asset_import_descriptor_t* desc = asset_manager.find_import_descriptor(option.import_descriptor_id);

			if (desc == nullptr || desc->validate_options == nullptr || option.buffer == nullptr)
				continue;

			string_t error_title   = {};
			string_t error_message = {};

			if (!desc->validate_options(option.buffer, error_title, error_message, desc->user_data))
			{
				const editor_modal_button_desc_t buttons[] = {
					{.text = "Back", .callback = on_import_options_error_ack, .user_data = this},
				};

				editor_modal_controller_t::find(*_ui)->request_modal({
					.title		  = error_title.empty() ? "Invalid Import Options" : error_title.c_str(),
					.description  = error_message.empty() ? "The configured import options are invalid." : error_message.c_str(),
					.buttons	  = buttons,
					.button_count = static_cast<u16>(sizeof(buttons) / sizeof(buttons[0])),
					.severity	  = editor_modal_severity_e::error,
				});

				return;
			}
		}

		reflection_registry_t&						 registry		= reflection_registry_t::get();
		nlohmann::json&								 saved_options	= editor_settings_t::get().import_options;
		vector_t<editor_asset_import_option_entry_t> option_entries = {};
		option_entries.reserve(_pending_import_options.size());

		for (const pending_import_option_t& option : _pending_import_options)
		{
			nlohmann::json serialized = nlohmann::json::object();

			if (!registry.type_to_json(option.options_type_id, option.buffer, nullptr, serialized))
			{
				SFG_ERR("failed to serialize import options for descriptor {0}", option.import_descriptor_id);
				return;
			}

			option_entries.push_back({
				.options			  = std::move(serialized),
				.import_descriptor_id = option.import_descriptor_id,
			});
		}

		for (size_t i = 0; i < option_entries.size(); ++i)
		{
			const auto* type = registry.find_type(_pending_import_options[i].options_type_id);

			if (type->name != nullptr)
				saved_options[type->name] = option_entries[i].options;
		}

		if (!option_entries.empty())
			editor_settings_t::get().save();

		asset_manager.get_importer().enqueue_import(_selected_folder_guid, {.data = _pending_import_paths.data(), .size = _pending_import_paths.size()}, std::move(option_entries));

		clear_pending_import();
	}

	void editor_panel_assets_t::clear_pending_import()
	{
		for (pending_import_option_t& option : _pending_import_options)
		{
			if (option.buffer != nullptr)
			{
				SFG_ALIGNED_FREE(option.buffer);
				option.buffer = nullptr;
			}
		}

		_pending_import_paths.resize(0);
		_pending_import_options.resize(0);
	}

	// -----------------------------------------------------------------------------
	// callbacks
	// -----------------------------------------------------------------------------

	void editor_panel_assets_t::on_assets_action(editor_asset_manager_t&, editor_asset_action_e action, span_t<const sid_t>, void* user_data)
	{
		if (action == editor_asset_action_e::cooked || action == editor_asset_action_e::metadata_changed)
			return;

		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._folders_dirty		 = true;
		panel._grid_dirty			 = true;
	}

	void editor_panel_assets_t::on_body_pane_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		const vec2f_t body_size = ui.get_tree().out(id).size;

		if (body_size.x > 0.0f && body_size.y > 0.0f)
		{
			if (math::abs(panel._body_pane_size.x - body_size.x) > 0.5f)
				panel._grid_dirty = true;

			panel._body_pane_size = body_size;
		}

		if (panel._folders_dirty)
			panel.refresh_folder_rows();
		else if (panel._grid_dirty)
			panel.refresh_asset_grid(true);

		if (!panel._grid_dirty && panel._pending_focus_asset_guid != NULL_SID)
		{
			const size_t item_index = panel.find_grid_item_index(panel._pending_focus_asset_guid, grid_item_kind_e::asset);

			if (item_index != SIZE_MAX)
				ui.get_input().set_focus(panel._asset_grid_items[item_index].root, false);

			panel._pending_focus_asset_guid = NULL_SID;
		}
		else if (!panel._grid_dirty && panel._pending_scroll_asset_guid != NULL_SID)
		{
			const size_t item_index = panel.find_grid_item_index(panel._pending_scroll_asset_guid, grid_item_kind_e::asset);

			if (item_index == SIZE_MAX)
			{
				panel._pending_scroll_asset_guid = NULL_SID;
			}
			else if (ui.get_tree().out(panel._asset_grid_items[item_index].root).size.y > 0.0f)
			{
				panel.scroll_widget_into_view(panel._body_pane_mid, panel._asset_grid_items[item_index].root, panel._right_scrollbar);
				panel._pending_scroll_asset_guid = NULL_SID;
			}
		}
	}

	void editor_panel_assets_t::on_split_border_drag(editor_split_border_t&, const vec2f_t& pos, const vec2f_t&, void* user_data)
	{
		editor_panel_assets_t&	panel = *static_cast<editor_panel_assets_t*>(user_data);
		const ui::layout_out_t& out	  = panel._ui->get_tree().out(panel._root);

		if (out.size.x <= 0.0f)
			return;

		panel._pane_split = math::clamp((pos.x - out.pos.x) / out.size.x, ASSETS_PANE_SPLIT_MIN, ASSETS_PANE_SPLIT_MAX);
		panel.apply_pane_split();
	}

	void editor_panel_assets_t::on_search_changed(void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._search_str_lower		 = panel._search_str;
		string_util::to_lower(panel._search_str_lower);
		panel.refresh_folder_rows();
	}

	void editor_panel_assets_t::on_folder_favourites_only_pressed(bool toggled, void* user_data)
	{
		editor_panel_assets_t& panel  = *static_cast<editor_panel_assets_t*>(user_data);
		panel._folder_favourites_only = toggled;
		panel.refresh_folder_rows();
	}

	void editor_panel_assets_t::on_import_button_pressed(bool toggled, void* user_data)
	{
		static_cast<editor_panel_assets_t*>(user_data)->request_import_files();
	}

	void editor_panel_assets_t::on_asset_search_changed(void* user_data)
	{
		editor_panel_assets_t& panel  = *static_cast<editor_panel_assets_t*>(user_data);
		panel._asset_search_str_lower = panel._asset_search_str;
		string_util::to_lower(panel._asset_search_str_lower);
		panel.refresh_asset_grid(false);
	}

	void editor_panel_assets_t::on_show_file_assets_pressed(bool toggled, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._show_file_assets		 = toggled;
		panel.refresh_asset_grid(false);
	}

	void editor_panel_assets_t::on_asset_favourites_only_pressed(bool toggled, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._asset_favourites_only = toggled;
		panel.refresh_asset_grid(false);
	}

	void editor_panel_assets_t::on_asset_type_dropdown_open(editor_dropdown_t& dropdown, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		const auto&										 descriptors  = editor_asset_manager_t::get().get_descriptors();
		frame_vector_t<const editor_asset_descriptor_t*> sorted_descs = {};
		sorted_descs.reserve(descriptors.size());

		for (const auto& pair : descriptors)
			sorted_descs.push_back(&pair.second);

		std::sort(sorted_descs.begin(), sorted_descs.end(), [](const editor_asset_descriptor_t* a, const editor_asset_descriptor_t* b) { return std::strcmp(a->display_name, b->display_name) < 0; });

		panel._asset_type_filter_ids.resize(0);
		panel._asset_type_filter_ids.reserve(sorted_descs.size() + 1);
		panel._asset_type_filter_ids.push_back(NULL_SID);

		frame_vector_t<editor_dropdown_item_t> items = {};
		items.reserve(sorted_descs.size() + 1);
		items.push_back({.text = "All", .value = 0});

		for (const editor_asset_descriptor_t* desc : sorted_descs)
		{
			const u16 idx = static_cast<u16>(panel._asset_type_filter_ids.size());
			items.push_back({.text = desc->display_name, .value = idx});
			panel._asset_type_filter_ids.push_back(desc->asset_type);
		}

		dropdown.set_items(items.data(), static_cast<u16>(items.size()));
	}

	const char* editor_panel_assets_t::build_asset_type_title(u64 value, void* user_data)
	{
		const editor_panel_assets_t& panel = *static_cast<const editor_panel_assets_t*>(user_data);

		if (panel._asset_type_filter == NULL_SID)
			return "All";

		const editor_asset_descriptor_t* desc = editor_asset_manager_t::get().find_descriptor(panel._asset_type_filter);
		return desc != nullptr && desc->display_name[0] != '\0' ? desc->display_name : "All";
	}

	u16 editor_panel_assets_t::get_selected_asset_type(void* user_data)
	{
		const editor_panel_assets_t& panel = *static_cast<const editor_panel_assets_t*>(user_data);

		if (panel._asset_type_filter == NULL_SID)
			return 0;

		for (size_t i = 1; i < panel._asset_type_filter_ids.size(); ++i)
		{
			if (panel._asset_type_filter_ids[i] == panel._asset_type_filter)
				return static_cast<u16>(i);
		}

		return 0;
	}

	void editor_panel_assets_t::on_asset_type_pressed(u16 value, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._asset_type_filter	 = value < panel._asset_type_filter_ids.size() ? panel._asset_type_filter_ids[value] : NULL_SID;
		panel.refresh_asset_grid(false);
	}

	u16 editor_panel_assets_t::get_selected_item_style(void* user_data)
	{
		return static_cast<u16>(static_cast<editor_panel_assets_t*>(user_data)->_item_style);
	}

	void editor_panel_assets_t::on_item_style_pressed(u16 value, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._item_style			 = value == 1 ? item_style_e::list : item_style_e::grid;
		panel.refresh_asset_grid(false);
	}

	void editor_panel_assets_t::on_left_pane_clicked(ui::input_router_t&, ui::widget_id_t, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		if (btn == ui::mouse_button_e::left)
		{
			panel.clear_folder_selection();
			panel.clear_item_selection();
			return;
		}

		if (btn == ui::mouse_button_e::right)
		{
			panel.clear_folder_selection();
			panel.clear_item_selection();
			panel.open_folder_context_menu(pos, false);
		}
	}

	void editor_panel_assets_t::on_body_pane_clicked(ui::input_router_t&, ui::widget_id_t, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		if (btn == ui::mouse_button_e::left)
		{
			panel.clear_item_selection();
			return;
		}

		if (btn == ui::mouse_button_e::right)
		{
			panel.clear_item_selection();
			panel.open_folder_context_menu(pos, false);
		}
	}

	void editor_panel_assets_t::on_pane_wheel(ui::input_router_t&, ui::widget_id_t id, f32 delta, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		if (id == panel._body_pane_mid)
			panel._right_scrollbar.scroll_y(delta);
		else
			panel._left_scrollbar.scroll_y(delta);
	}

	void editor_panel_assets_t::on_pane_key(ui::input_router_t& router, ui::widget_id_t, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action != ui::key_action_e::press && ev.action != ui::key_action_e::repeat)
			return;

		editor_panel_assets_t& panel		= *static_cast<editor_panel_assets_t*>(user_data);
		const bool			   ctrl_pressed = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (ev.key == static_cast<u16>(input_code_e::key_right) || ev.key == static_cast<u16>(input_code_e::key_left))
		{
			const ui::widget_id_t focused = router.get_focused();

			if (const folder_row_t* row = panel.find_folder_row_by_widget(focused))
			{
				if (ev.key == static_cast<u16>(input_code_e::key_right))
				{
					if (row->has_children)
					{
						if (!panel.is_folder_expanded(row->folder_guid))
							panel.toggle_folder_fold(row->folder_guid);
						else
							router.next_focus();
					}
				}
				else
				{
					if (row->has_children && panel.is_folder_expanded(row->folder_guid))
						panel.toggle_folder_fold(row->folder_guid);
					else
					{
						const editor_asset_folder_t* folder = editor_asset_manager_t::get().find_folder(row->folder_guid);

						if (folder != nullptr && folder->parent_folder_guid != NULL_SID)
						{
							const size_t parent_idx = panel.find_visible_folder_index(folder->parent_folder_guid);

							if (parent_idx != SIZE_MAX)
								router.set_focus(panel._folder_rows[parent_idx].root, true);
						}
					}
				}

				return;
			}

			if (const asset_grid_item_t* item = panel.find_grid_item_by_widget(focused))
			{
				const size_t idx = panel.find_grid_item_index(item->guid, item->kind);

				if (idx != SIZE_MAX)
				{
					if (ev.key == static_cast<u16>(input_code_e::key_right) && idx + 1 < panel._asset_grid_items.size())
						router.set_focus(panel._asset_grid_items[idx + 1].root, true);
					else if (ev.key == static_cast<u16>(input_code_e::key_left) && idx > 0)
						router.set_focus(panel._asset_grid_items[idx - 1].root, true);
				}

				return;
			}
		}

		if (ev.action != ui::key_action_e::press)
			return;

		if (ev.key == static_cast<u16>(input_code_e::key_a) && ctrl_pressed)
		{
			if (panel.is_focus_in_folder_pane())
				panel.select_all_visible_folders();
			else if (panel.is_focus_in_asset_items())
				panel.select_all_visible_items();
		}
		else if (ev.key == static_cast<u16>(input_code_e::key_delete) || (!ctrl_pressed && ev.key == static_cast<u16>(input_code_e::key_x)))
		{
			if (!panel._selected_asset_guids.empty())
				panel.delete_selected_assets();
			else if (!panel._selected_folder_guids.empty())
				panel.delete_selected_folders();
		}
		else if (ev.key == static_cast<u16>(input_code_e::key_d) && ctrl_pressed)
		{
			if (!panel._selected_asset_guids.empty())
				panel.duplicate_selected_assets();
			else if (!panel._selected_folder_guids.empty())
				panel.duplicate_selected_folders();
		}
		else if (ev.key == static_cast<u16>(input_code_e::key_f2))
		{
			if (panel._selected_asset_guids.size() == 1 && panel._selected_source_guids.empty())
				panel.open_rename_asset_popup();
			else if (panel._selected_asset_guids.empty() && panel._selected_source_guids.empty() && panel._selected_folder_guids.size() == 1)
				panel.open_rename_folder_popup();
		}
		else if (ev.key == static_cast<u16>(input_code_e::key_return))
		{
			if (panel._selected_asset_guids.size() == 1 && panel._selected_source_guids.empty())
				panel.open_grid_item(panel._selected_asset_guids.front(), grid_item_kind_e::asset);
			else if (panel._selected_source_guids.size() == 1 && panel._selected_asset_guids.empty())
				panel.open_grid_item(panel._selected_source_guids.front(), grid_item_kind_e::source);
			else if (panel._selected_folder_guids.size() == 1)
			{
				const size_t idx = panel.find_visible_folder_index(panel._selected_folder_guids.front());

				if (idx != SIZE_MAX && panel._folder_rows[idx].has_children)
					panel.toggle_folder_fold(panel._folder_rows[idx].folder_guid);
			}
		}
		else if (ev.key == static_cast<u16>(input_code_e::key_escape))
		{
			if (!panel._selected_asset_guids.empty() || !panel._selected_source_guids.empty())
				panel.clear_item_selection();
			else if (!panel._selected_folder_guids.empty())
				panel.clear_folder_selection();
		}
	}

	void editor_panel_assets_t::on_folder_row_clicked(ui::input_router_t&, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		const folder_row_t*	   row	 = panel.find_folder_row_by_widget(id);

		if (row == nullptr)
			return;

		if (btn == ui::mouse_button_e::right)
		{
			if (!panel.is_folder_selected(row->folder_guid))
				panel.select_folder(row->folder_guid, false, false);

			panel.open_folder_context_menu(pos, true);
			return;
		}

		const bool shift_pressed = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);
		const bool ctrl_pressed	 = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
		panel.select_folder(row->folder_guid, shift_pressed, ctrl_pressed);
	}

	void editor_panel_assets_t::on_folder_row_double_clicked(ui::input_router_t&, ui::widget_id_t id, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		const folder_row_t*	   row	 = panel.find_folder_row_by_widget(id);

		if (row != nullptr && row->has_children)
			panel.toggle_folder_fold(row->folder_guid);
	}

	void editor_panel_assets_t::on_folder_row_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t&, const vec2f_t&, void* user_data)
	{
		if (router.is_pressed(ui::mouse_button_e::left) != id)
			return;

		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		const folder_row_t*	   row	 = panel.find_folder_row_by_widget(id);

		if (row == nullptr)
			return;

		panel.start_folder_payload(row->folder_guid);
	}

	void editor_panel_assets_t::on_folder_icon_clicked(ui::input_router_t&, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		const folder_row_t*	   row	 = panel.find_folder_row_by_icon(id);

		if (row == nullptr)
			return;

		if (btn == ui::mouse_button_e::right)
		{
			if (!panel.is_folder_selected(row->folder_guid))
				panel.select_folder(row->folder_guid, false, false);

			panel.open_folder_context_menu(pos, true);
			return;
		}

		if (row->has_children)
			panel.toggle_folder_fold(row->folder_guid);
	}

	void editor_panel_assets_t::on_grid_item_clicked(ui::input_router_t&, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_panel_assets_t&	 panel = *static_cast<editor_panel_assets_t*>(user_data);
		const asset_grid_item_t* item  = panel.find_grid_item_by_widget(id);

		if (item == nullptr)
			return;

		if (btn == ui::mouse_button_e::right)
		{
			if (!panel.is_item_selected(item->guid, item->kind))
				panel.select_grid_item(item->guid, item->kind, false, false);

			panel.open_asset_context_menu(pos);
			return;
		}

		const bool shift_pressed = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);
		const bool ctrl_pressed	 = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
		panel.select_grid_item(item->guid, item->kind, shift_pressed, ctrl_pressed);
	}

	void editor_panel_assets_t::on_grid_item_double_clicked(ui::input_router_t&, ui::widget_id_t id, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_panel_assets_t&	 panel = *static_cast<editor_panel_assets_t*>(user_data);
		const asset_grid_item_t* item  = panel.find_grid_item_by_widget(id);

		if (item == nullptr)
			return;

		panel.open_grid_item(item->guid, item->kind);
	}

	void editor_panel_assets_t::on_grid_item_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t&, const vec2f_t&, void* user_data)
	{
		if (router.is_pressed(ui::mouse_button_e::left) != id)
			return;

		editor_panel_assets_t&	 panel = *static_cast<editor_panel_assets_t*>(user_data);
		const asset_grid_item_t* item  = panel.find_grid_item_by_widget(id);

		if (item == nullptr || item->kind != grid_item_kind_e::asset)
			return;

		panel.start_asset_payload(item->guid);
	}

	void editor_panel_assets_t::on_focus_gain(ui::input_router_t&, ui::widget_id_t, bool, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._focused				 = true;
		panel.update_all_selection_backgrounds();
	}

	void editor_panel_assets_t::on_folder_row_focus_gain(ui::input_router_t&, ui::widget_id_t id, bool from_nav, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._focused				 = true;

		if (from_nav)
		{
			if (const folder_row_t* row = panel.find_folder_row_by_widget(id))
			{
				panel.select_folder(row->folder_guid, false, false);
				panel.scroll_widget_into_view(panel._left_pane_body, id, panel._left_scrollbar);
			}
		}

		panel.update_all_selection_backgrounds();
	}

	void editor_panel_assets_t::on_grid_item_focus_gain(ui::input_router_t&, ui::widget_id_t id, bool from_nav, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._focused				 = true;

		if (from_nav)
		{
			if (const asset_grid_item_t* item = panel.find_grid_item_by_widget(id))
			{
				panel.select_grid_item(item->guid, item->kind, false, false);
				panel.scroll_widget_into_view(panel._body_pane_mid, id, panel._right_scrollbar);
			}
		}

		panel.update_all_selection_backgrounds();
	}

	void editor_panel_assets_t::on_focus_lose(ui::input_router_t&, ui::widget_id_t, bool, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);
		panel._focused				 = false;
		panel.update_all_selection_backgrounds();
	}

	bool editor_panel_assets_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		if (payload.user_ptr == nullptr)
			return false;

		const bool is_asset_payload	 = payload.type == editor_payload_type_e::asset || payload.type == editor_payload_type_e::asset_multi;
		const bool is_folder_payload = payload.type == editor_payload_type_e::asset_folder || payload.type == editor_payload_type_e::asset_folder_multi;
		const bool is_entity_payload = payload.type == editor_payload_type_e::entity || payload.type == editor_payload_type_e::entity_multi;

		if (!is_asset_payload && !is_folder_payload && !is_entity_payload)
			return false;

		editor_panel_assets_t&	 panel = *static_cast<editor_panel_assets_t*>(user_data);
		const ui::layout_tree_t& tree  = panel._ui->get_tree();

		if ((tree.in_const(panel._root).flags & ui::wf_visible) == 0)
			return false;

		panel.update_drop_target_highlight(NULL_SID, false);

		const vec2f_t		mouse		   = panel._ui->get_input().get_mouse_position();
		const folder_row_t* target_row	   = panel.find_folder_row_by_pos(mouse);
		sid_t				target_folder  = NULL_SID;
		bool				has_drop_point = false;

		if (target_row != nullptr)
		{
			target_folder  = target_row->folder_guid;
			has_drop_point = true;
		}
		else
		{
			const ui::layout_out_t& left_out = tree.out(panel._left_pane_body);

			if (rectf_t{left_out.pos.x, left_out.pos.y, left_out.size.x, left_out.size.y}.contains(mouse))
			{
				target_folder  = NULL_SID;
				has_drop_point = true;
			}
			else if (is_entity_payload)
			{
				const ui::layout_out_t& body_out = tree.out(panel._body_pane_mid);

				if (rectf_t{body_out.pos.x, body_out.pos.y, body_out.size.x, body_out.size.y}.contains(mouse))
				{
					target_folder  = panel._selected_folder_guid;
					has_drop_point = true;
				}
			}
		}

		if (!has_drop_point)
			return false;

		editor_asset_operations_t& operations = editor_asset_manager_t::get().get_operations();
		bool					   handled	  = false;

		if (payload.type == editor_payload_type_e::asset)
		{
			const sid_t guid = *static_cast<const sid_t*>(payload.user_ptr);
			handled			 = operations.move_assets({.data = &guid, .size = 1}, target_folder);
		}
		else if (payload.type == editor_payload_type_e::asset_multi)
		{
			const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(payload.user_ptr);
			handled						 = operations.move_assets({.data = guids.data(), .size = guids.size()}, target_folder);
		}
		else if (payload.type == editor_payload_type_e::asset_folder)
		{
			const sid_t guid = *static_cast<const sid_t*>(payload.user_ptr);
			handled			 = operations.move_folders({.data = &guid, .size = 1}, target_folder);
		}
		else if (payload.type == editor_payload_type_e::asset_folder_multi)
		{
			const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(payload.user_ptr);
			handled						 = operations.move_folders({.data = guids.data(), .size = guids.size()}, target_folder);
		}
		else if (payload.type == editor_payload_type_e::entity)
		{
			const editor_entity_payload_t& entity = *static_cast<const editor_entity_payload_t*>(payload.user_ptr);
			return panel.create_prefabs_from_entity_payloads({.data = &entity, .size = 1}, target_folder);
		}
		else if (payload.type == editor_payload_type_e::entity_multi)
		{
			const vector_t<editor_entity_payload_t>& entities = *static_cast<const vector_t<editor_entity_payload_t>*>(payload.user_ptr);
			return panel.create_prefabs_from_entity_payloads({.data = entities.data(), .size = entities.size()}, target_folder);
		}

		if (!handled)
			return false;

		panel.clear_item_selection();
		panel.refresh_folder_rows();

		return true;
	}

	void editor_panel_assets_t::on_payload_tick(const editor_payload_t& payload, const vec2i16_t&, void* user_data)
	{
		if (payload.type != editor_payload_type_e::asset && payload.type != editor_payload_type_e::asset_multi && payload.type != editor_payload_type_e::asset_folder && payload.type != editor_payload_type_e::asset_folder_multi &&
			payload.type != editor_payload_type_e::entity && payload.type != editor_payload_type_e::entity_multi)
			return;

		editor_panel_assets_t&	 panel = *static_cast<editor_panel_assets_t*>(user_data);
		const ui::layout_tree_t& tree  = panel._ui->get_tree();

		if ((tree.in_const(panel._root).flags & ui::wf_visible) == 0)
		{
			panel.update_drop_target_highlight(NULL_SID, false);
			return;
		}

		const vec2f_t		mouse	   = panel._ui->get_input().get_mouse_position();
		const folder_row_t* target_row = panel.find_folder_row_by_pos(mouse);

		if (target_row != nullptr)
		{
			panel.update_drop_target_highlight(target_row->folder_guid, false);
			return;
		}

		const ui::layout_out_t& left_out = tree.out(panel._left_pane_body);

		if (rectf_t{left_out.pos.x, left_out.pos.y, left_out.size.x, left_out.size.y}.contains(mouse))
			panel.update_drop_target_highlight(NULL_SID, true);
		else
			panel.update_drop_target_highlight(NULL_SID, false);
	}

	void editor_panel_assets_t::on_payload_end(const editor_payload_t&, void* user_data)
	{
		static_cast<editor_panel_assets_t*>(user_data)->update_drop_target_highlight(NULL_SID, false);
	}

	void editor_panel_assets_t::on_folder_menu_command(u16 command, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		if (command == assets_cmd_create_folder)
		{
			panel._pending_create_folder = true;
			return;
		}

		if (command == assets_cmd_import)
		{
			panel._pending_import_command = command;
			return;
		}

		if (command == assets_cmd_rename_folder)
		{
			panel._pending_rename_folder = true;
			return;
		}

		if (command == assets_cmd_duplicate_folder)
		{
			panel.duplicate_selected_folders();
			return;
		}

		if (command == assets_cmd_delete_folder)
		{
			panel.delete_selected_folders();
			return;
		}

		if (command == assets_cmd_toggle_favourite)
		{
			panel.toggle_selected_folders_favourite();
			return;
		}

		if (command == assets_cmd_open_folder_os)
		{
			panel.open_selected_folder_in_os();
			return;
		}

		if (command >= assets_cmd_create_asset_first)
		{
			const size_t entry_index = static_cast<size_t>(command - assets_cmd_create_asset_first);

			if (entry_index < panel._create_menu_entries.size())
				panel._pending_create_entry = static_cast<i32>(entry_index);
		}
	}

	void editor_panel_assets_t::on_asset_menu_command(u16 command, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		switch (command)
		{
		case assets_item_cmd_rename:
			panel._pending_rename_asset = true;
			break;
		case assets_item_cmd_duplicate:
			panel.duplicate_selected_assets();
			break;
		case assets_item_cmd_delete:
			panel.delete_selected_assets();
			break;
		case assets_item_cmd_toggle_favourite:
			panel.toggle_selected_assets_favourite();
			break;
		case assets_item_cmd_create_ragdoll:
			panel.create_ragdoll_from_selected();
			break;
		case assets_item_cmd_open_os:
			panel.open_selected_asset_in_os();
			break;
		default:
			break;
		}
	}

	void editor_panel_assets_t::on_action_menu_closed(void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		if (panel._pending_create_entry >= 0)
		{
			panel.open_create_asset_popup();
			return;
		}

		if (panel._pending_create_folder)
		{
			panel._pending_create_folder = false;
			panel.open_create_folder_popup();
			return;
		}

		if (panel._pending_rename_folder)
		{
			panel._pending_rename_folder = false;
			panel.open_rename_folder_popup();
			return;
		}

		if (panel._pending_rename_asset)
		{
			panel._pending_rename_asset = false;
			panel.open_rename_asset_popup();
			return;
		}

		if (panel._pending_import_command != 0)
		{
			const u16 import_cmd		  = panel._pending_import_command;
			panel._pending_import_command = 0;

			if (import_cmd == assets_cmd_import)
				panel.request_import_files();
		}
	}

	void editor_panel_assets_t::on_create_popup_submitted(const char* value, void* user_data)
	{
		editor_panel_assets_t& panel	   = *static_cast<editor_panel_assets_t*>(user_data);
		const i32			   entry_index = panel._pending_create_entry;
		panel._pending_create_entry		   = -1;

		if (value == nullptr || value[0] == '\0' || entry_index < 0 || static_cast<size_t>(entry_index) >= panel._create_menu_entries.size())
			return;

		const create_menu_entry_t&		 entry		= panel._create_menu_entries[static_cast<size_t>(entry_index)];
		const editor_asset_descriptor_t* descriptor = editor_asset_manager_t::get().find_descriptor(entry.descriptor_type);

		if (descriptor != nullptr && descriptor->on_create_menu != nullptr)
			descriptor->on_create_menu(entry.descriptor_type, entry.item_id, panel._selected_folder_guid, value, descriptor->create_user_data);
	}

	void editor_panel_assets_t::on_create_popup_cancelled(void* user_data)
	{
		static_cast<editor_panel_assets_t*>(user_data)->_pending_create_entry = -1;
	}

	void editor_panel_assets_t::on_create_folder_popup_submitted(const char* value, void* user_data)
	{
		editor_panel_assets_t& panel = *static_cast<editor_panel_assets_t*>(user_data);

		if (value == nullptr || value[0] == '\0')
			return;

		sid_t new_folder_guid = NULL_SID;

		if (editor_asset_manager_t::get().get_operations().create_folder(panel._selected_folder_guid, value, &new_folder_guid))
		{
			if (panel._selected_folder_guid != NULL_SID && !panel.is_folder_expanded(panel._selected_folder_guid))
				panel._expanded_folder_guids.push_back(panel._selected_folder_guid);

			panel.refresh_folder_rows();
			panel.select_folder(new_folder_guid, false, false);
		}
	}

	void editor_panel_assets_t::on_rename_folder_popup_submitted(const char* value, void* user_data)
	{
		editor_panel_assets_t& panel	   = *static_cast<editor_panel_assets_t*>(user_data);
		const sid_t			   target_guid = panel._rename_target_guid;
		panel._rename_target_guid		   = NULL_SID;

		if (target_guid == NULL_SID || value == nullptr || value[0] == '\0')
			return;

		sid_t new_folder_guid = NULL_SID;

		if (!editor_asset_manager_t::get().get_operations().rename_folder(target_guid, value, &new_folder_guid))
			return;

		const auto expanded_it = std::find(panel._expanded_folder_guids.begin(), panel._expanded_folder_guids.end(), target_guid);

		if (expanded_it != panel._expanded_folder_guids.end())
			*expanded_it = new_folder_guid;

		const auto favourite_it = std::find(panel._favourite_folder_guids.begin(), panel._favourite_folder_guids.end(), target_guid);

		if (favourite_it != panel._favourite_folder_guids.end())
			*favourite_it = new_folder_guid;

		panel.refresh_folder_rows();
		panel.select_folder(new_folder_guid, false, false);
	}

	void editor_panel_assets_t::on_rename_asset_popup_submitted(const char* value, void* user_data)
	{
		editor_panel_assets_t& panel	   = *static_cast<editor_panel_assets_t*>(user_data);
		const sid_t			   target_guid = panel._rename_target_guid;
		panel._rename_target_guid		   = NULL_SID;

		if (target_guid == NULL_SID || value == nullptr || value[0] == '\0')
			return;

		if (!editor_asset_manager_t::get().get_operations().rename_asset(target_guid, value))
			return;

		panel.refresh_asset_grid(true);
		panel.select_grid_item(target_guid, grid_item_kind_e::asset, false, false);
	}

	void editor_panel_assets_t::on_import_options_submitted(void* user_data)
	{
		static_cast<editor_panel_assets_t*>(user_data)->submit_pending_import();
	}

	void editor_panel_assets_t::on_import_options_cancelled(void* user_data)
	{
		static_cast<editor_panel_assets_t*>(user_data)->clear_pending_import();
	}

	void editor_panel_assets_t::on_import_options_error_ack(void* user_data)
	{
		static_cast<editor_panel_assets_t*>(user_data)->show_pending_import_options();
	}
}
