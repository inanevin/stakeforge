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
#include "editor/ui/widgets/editor_widget_project_creator.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_settings.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_draws.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"

#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

#include <ctime>

#ifndef SFG_MAJOR
#define SFG_MAJOR 0
#endif

#ifndef SFG_MINOR
#define SFG_MINOR 0
#endif

#ifndef SFG_PATCH
#define SFG_PATCH 0
#endif

#define SFG_PROJECT_CREATOR_STRINGIFY_IMPL(x) #x
#define SFG_PROJECT_CREATOR_STRINGIFY(x)	  SFG_PROJECT_CREATOR_STRINGIFY_IMPL(x)
#define SFG_PROJECT_CREATOR_VERSION_TEXT	  "v." SFG_PROJECT_CREATOR_STRINGIFY(SFG_MAJOR) "." SFG_PROJECT_CREATOR_STRINGIFY(SFG_MINOR) "." SFG_PROJECT_CREATOR_STRINGIFY(SFG_PATCH)

namespace sfg
{
#define PROJECT_CREATOR_HEADER_HEIGHT	 54.0f
#define PROJECT_CREATOR_SEARCH_HEIGHT	 34.0f
#define PROJECT_CREATOR_RECENT_HEIGHT	 52.0f
#define PROJECT_CREATOR_FOOTER_HEIGHT	 42.0f
#define PROJECT_CREATOR_OUTPUT_HEIGHT	 26.0f
#define PROJECT_CREATOR_PACK_CARD_HEIGHT 62.0f

	namespace
	{
		const editor_starter_asset_pack_t STARTER_ASSET_PACKS[editor_widget_project_creator_t::STARTER_PACK_COUNT] = {
			{
				.id			 = "particles",
				.name		 = "Particles Pack",
				.description = "Sparks, fire, smoke & ambient VFX systems",
				.icon		 = ICON_SUN,
			},
			{
				.id			 = "scenes_3d",
				.name		 = "3D Scenes Pack",
				.description = "Lit test rooms, skyboxes & playground worlds",
				.icon		 = ICON_CUBE,
			},
			{
				.id			 = "prototyping",
				.name		 = "Prototyping Pack",
				.description = "Grid meshes, modular blocks & trim materials",
				.icon		 = ICON_FRAME,
			},
			{
				.id			 = "audio",
				.name		 = "Audio Pack",
				.description = "UI feedback, footsteps & ambient SFX loops",
				.icon		 = ICON_AUDIO,
			},
		};

		void format_relative_time(i64 timestamp, char* out_buf, size_t out_size)
		{
			if (timestamp <= 0)
			{
				out_buf[0] = '\0';
				return;
			}

			const i64 now  = static_cast<i64>(std::time(nullptr));
			const i64 diff = now > timestamp ? now - timestamp : 0;

			if (diff < 60)
				std::snprintf(out_buf, out_size, "Just now");
			else if (diff < 3600)
				std::snprintf(out_buf, out_size, "%lldm ago", static_cast<long long>(diff / 60));
			else if (diff < 86400)
				std::snprintf(out_buf, out_size, "%lldh ago", static_cast<long long>(diff / 3600));
			else if (diff < 172800)
				std::snprintf(out_buf, out_size, "Yesterday");
			else
				std::snprintf(out_buf, out_size, "%lld days ago", static_cast<long long>(diff / 86400));
		}

		string_t build_project_output_path(const string_t& directory, const string_t& name, bool create_subfolder)
		{
			if (directory.empty() || name.empty())
				return {};

			string_t base = directory;
			file_system_t::fix_path(base);
			file_system_t::fix_path_end_slash(base);

			string_t clean_name = name;

			if (file_system_t::get_file_extension(clean_name) == "sfg_project")
				clean_name = file_system_t::remove_extensions_from_path(clean_name);

			if (clean_name.empty())
				return {};

			if (create_subfolder)
				return base + clean_name + "/" + clean_name + ".sfg_project";

			return base + clean_name + ".sfg_project";
		}
	}

	void editor_widget_project_creator_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_widget_project_creator_config_t& config)
	{
		_ui				   = &ui;
		_creator_config	   = config;
		_create_subfolder  = 1;
		_view_mode		   = view_mode_e::recent_projects;
		_project_name	   = {};
		_project_directory = {};
		_search_text	   = {};

		for (bool& selected : _pack_selected)
			selected = false;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "project_creator");
		tree.attach(parent, _root);
		tree.draw_order(_root) = tree.draw_order_const(parent) + 1;

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::column;

		if (config.fixed_size.x > 0.0f && config.fixed_size.y > 0.0f)
		{
			root_in.size_mode_x	  = ui::axis_mode_e::fixed;
			root_in.size_mode_y	  = ui::axis_mode_e::fixed;
			root_in.size_value	  = config.fixed_size;
			root_in.child_margins = vec4f_t::zero;
		}
		else
		{
			const f32 outline_thickness = theme.outline_thickness * 2.0f;
			root_in.pos_mode_x			= ui::pos_mode_e::relative_in_parent;
			root_in.pos_mode_y			= ui::pos_mode_e::relative_in_parent;
			root_in.pos_value			= vec2f_t::zero;
			root_in.size_mode_x			= ui::axis_mode_e::parent_relative;
			root_in.size_mode_y			= ui::axis_mode_e::parent_relative;
			root_in.size_value			= {1.0f, 1.0f};
			root_in.child_margins		= {outline_thickness, outline_thickness, outline_thickness, outline_thickness};
		}

		_inner_root = ui.allocate_widget();
		ui.set_widget_debug_name(_inner_root, "project_creator_inner");
		tree.attach(_root, _inner_root);

		ui::layout_in_t& inner_in = tree.in(_inner_root);
		inner_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		inner_in.size_mode_y	  = ui::axis_mode_e::fill;
		inner_in.size_value		  = {1.0f, 1.0f};
		inner_in.flow			  = ui::flow_e::column;
		inner_in.child_spacing	  = 0.0f;
		inner_in.child_margins	  = vec4f_t::zero;

		const ui::vg_rect_paint_t inner_rect{
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = theme.color_frame,
			.outline_thickness = theme.outline_thickness,
		};

		paint.set_rect(_inner_root, inner_rect);

		// top brand header
		_header_bar = ui.allocate_widget();
		ui.set_widget_debug_name(_header_bar, "project_creator_header");
		tree.attach(_inner_root, _header_bar);

		ui::layout_in_t& header_in = tree.in(_header_bar);
		header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		header_in.size_mode_y	   = ui::axis_mode_e::fixed;
		header_in.size_value	   = {1.0f, PROJECT_CREATOR_HEADER_HEIGHT};
		header_in.flow			   = ui::flow_e::row;
		header_in.child_spacing	   = theme.item_spacing;
		header_in.child_margins	   = {0.0f, 14.0f, 0.0f, 14.0f};

		const ui::vg_rect_paint_t header_rect{
			.fill_color_a = theme.color_frame_light,
			.fill_color_b = theme.color_frame_light,
		};

		paint.set_rect(_header_bar, header_rect);

		const ui::widget_id_t title_group = ui.allocate_widget();
		ui.set_widget_debug_name(title_group, "project_creator_brand");
		tree.attach(_header_bar, title_group);

		ui::layout_in_t& title_group_in = tree.in(title_group);
		title_group_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		title_group_in.pos_value.y		= 0.5f;
		title_group_in.anchor_y			= ui::anchor_e::center;
		title_group_in.size_mode_x		= ui::axis_mode_e::max_children;
		title_group_in.size_mode_y		= ui::axis_mode_e::sum_children;
		title_group_in.flow				= ui::flow_e::column;
		title_group_in.child_spacing	= 2.0f;

		const ui::widget_id_t wordmark = ui.allocate_widget();
		ui.set_widget_debug_name(wordmark, "project_creator_wordmark");
		tree.attach(title_group, wordmark);
		tree.draw_order(wordmark) = tree.draw_order_const(_header_bar) + 1;
		ui.set_widget_text(wordmark, "stakeforge");

		const ui::ui_render_state_t wordmark_state{.pipeline = theme.shader_glitch_text};
		paint.set_text(wordmark, ui.widget_text(wordmark), ui.widget_text_len(wordmark), {.font = theme.font_sfg, .color = theme.color_text0, .point_size = 18.0f, .spacing = 0, .raster_mode = ui::glyph_raster_mode_e::lcd}, wordmark_state);

		const ui::widget_id_t version_label = ui.allocate_widget();
		ui.set_widget_debug_name(version_label, "project_creator_version");
		tree.attach(title_group, version_label);
		tree.draw_order(version_label) = tree.draw_order_const(_header_bar) + 1;
		ui.set_widget_text(version_label, SFG_PROJECT_CREATOR_VERSION_TEXT);

		paint.set_text(version_label,
					   ui.widget_text(version_label),
					   ui.widget_text_len(version_label),
					   {.font = theme.font_default_mono, .color = theme.color_text2, .point_size = theme.text_small_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		const ui::widget_id_t strikes = ui.allocate_widget();
		ui.set_widget_debug_name(strikes, "project_creator_strikes");
		tree.attach(_header_bar, strikes);
		tree.draw_order(strikes) = tree.draw_order_const(_header_bar) + 1;

		ui::layout_in_t& strikes_in = tree.in(strikes);
		strikes_in.size_mode_x		= ui::axis_mode_e::fixed;
		strikes_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		strikes_in.size_value		= {48.0f, 1.0f};
		paint.set_custom(strikes, draw_header_strikes, &ui);

		const ui::widget_id_t header_filler = ui.allocate_widget();
		ui.set_widget_debug_name(header_filler, "project_creator_header_filler");
		tree.attach(_header_bar, header_filler);

		ui::layout_in_t& header_filler_in = tree.in(header_filler);
		header_filler_in.size_mode_x	  = ui::axis_mode_e::fill;
		header_filler_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		header_filler_in.size_value		  = {1.0f, 1.0f};

		_open_existing_button.init(ui, _header_bar, {.text = "Open...", .width = {.mode = editor_widget_width_e::fixed, .value = 92.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::normal, .elevate_draw_order = true});

		ui::layout_in_t& open_existing_in = tree.in(_open_existing_button.get_root());
		open_existing_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		open_existing_in.pos_value.y	  = 0.5f;
		open_existing_in.anchor_y		  = ui::anchor_e::center;
		ui.get_input().set_listener(_open_existing_button.get_root(), {.on_click = on_open_existing_pressed, .user_data = this});

		_new_project_button.init(
			ui, _header_bar, {.text = "New Project", .width = {.mode = editor_widget_width_e::fixed, .value = 116.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::accent_subtle, .elevate_draw_order = true});

		ui::layout_in_t& new_project_in = tree.in(_new_project_button.get_root());
		new_project_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		new_project_in.pos_value.y		= 0.5f;
		new_project_in.anchor_y			= ui::anchor_e::center;
		ui.get_input().set_listener(_new_project_button.get_root(), {.on_click = on_new_project_pressed, .user_data = this});

		_back_button.init(ui, _header_bar, {.text = "Back to Projects", .width = {.mode = editor_widget_width_e::fixed, .value = 128.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::normal, .elevate_draw_order = true});

		ui::layout_in_t& back_in = tree.in(_back_button.get_root());
		back_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		back_in.pos_value.y		 = 0.5f;
		back_in.anchor_y		 = ui::anchor_e::center;
		ui.get_input().set_listener(_back_button.get_root(), {.on_click = on_back_pressed, .user_data = this});

		editor_dividers_t::add_divider_hor(ui, _inner_root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		// view 1: recent projects
		_recent_view = ui.allocate_widget();
		ui.set_widget_debug_name(_recent_view, "project_creator_recent_view");
		tree.attach(_inner_root, _recent_view);

		ui::layout_in_t& recent_view_in = tree.in(_recent_view);
		recent_view_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		recent_view_in.size_mode_y		= ui::axis_mode_e::fill;
		recent_view_in.size_value		= {1.0f, 1.0f};
		recent_view_in.flow				= ui::flow_e::column;
		recent_view_in.child_spacing	= 0.0f;

		const ui::widget_id_t search_rail = ui.allocate_widget();
		ui.set_widget_debug_name(search_rail, "project_creator_search_rail");
		tree.attach(_recent_view, search_rail);

		ui::layout_in_t& search_rail_in = tree.in(search_rail);
		search_rail_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		search_rail_in.size_mode_y		= ui::axis_mode_e::fixed;
		search_rail_in.size_value		= {1.0f, PROJECT_CREATOR_SEARCH_HEIGHT};
		search_rail_in.flow				= ui::flow_e::row;
		search_rail_in.child_margins	= {0.0f, 12.0f, 0.0f, 12.0f};
		paint.set_rect(search_rail, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light});

		u8* search_ptr = reinterpret_cast<u8*>(&_search_text);

		_search_input.init(ui,
						   search_rail,
						   {
							   .field =
								   {
									   .fields = {.data = &search_ptr, .size = 1},
									   .type   = editor_input_field_field_type_e::string,
								   },
							   .callbacks	= {.edited = on_search_changed, .user_data = this},
							   .placeholder = "Search recent projects...",
						   });

		ui::layout_in_t& search_in = tree.in(_search_input.get_root());
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value.y	   = 0.5f;
		search_in.anchor_y		   = ui::anchor_e::center;
		search_in.size_mode_x	   = ui::axis_mode_e::fill;
		search_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_in.size_value	   = {1.0f, theme.item_height};

		editor_dividers_t::add_divider_hor(ui, _recent_view, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		_recent_scroll_area = ui.allocate_widget();
		ui.set_widget_debug_name(_recent_scroll_area, "project_creator_recent_scroll");
		tree.attach(_recent_view, _recent_scroll_area);

		ui::layout_in_t& recent_scroll_in = tree.in(_recent_scroll_area);
		recent_scroll_in.flags			  = ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
		recent_scroll_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;
		recent_scroll_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		recent_scroll_in.size_mode_y	  = ui::axis_mode_e::fill;
		recent_scroll_in.size_value		  = {1.0f, 1.0f};
		paint.set_rect(_recent_scroll_area, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		_recent_list = ui.allocate_widget();
		ui.set_widget_debug_name(_recent_list, "project_creator_recent_list");
		tree.attach(_recent_scroll_area, _recent_list);
		tree.draw_order(_recent_list) = tree.draw_order_const(_recent_scroll_area) + 1;

		ui::layout_in_t& recent_list_in = tree.in(_recent_list);
		recent_list_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		recent_list_in.size_mode_y		= ui::axis_mode_e::sum_children;
		recent_list_in.size_value		= {1.0f, 1.0f};
		recent_list_in.flow				= ui::flow_e::column;
		recent_list_in.child_spacing	= 0.0f;

		_recent_empty_label = ui.allocate_widget();
		ui.set_widget_debug_name(_recent_empty_label, "project_creator_recent_empty");
		tree.attach(_recent_scroll_area, _recent_empty_label);
		tree.draw_order(_recent_empty_label) = tree.draw_order_const(_recent_scroll_area) + 1;

		ui::layout_in_t& empty_in = tree.in(_recent_empty_label);
		empty_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		empty_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		empty_in.pos_value		  = {0.5f, 0.5f};
		empty_in.anchor_x		  = ui::anchor_e::center;
		empty_in.anchor_y		  = ui::anchor_e::center;
		ui.set_widget_text(_recent_empty_label, "No recent projects. Click Open... or New Project to get started.");

		paint.set_text(_recent_empty_label,
					   ui.widget_text(_recent_empty_label),
					   ui.widget_text_len(_recent_empty_label),
					   {.font = theme.font_default, .color = theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		_recent_scrollbar.init(ui, {.target = _recent_scroll_area, .axes = editor_scrollbar_axis_y});

		_recent_footer = ui.allocate_widget();
		ui.set_widget_debug_name(_recent_footer, "project_creator_recent_footer");
		tree.attach(_recent_view, _recent_footer);

		ui::layout_in_t& recent_footer_in = tree.in(_recent_footer);
		recent_footer_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		recent_footer_in.size_mode_y	  = ui::axis_mode_e::fixed;
		recent_footer_in.size_value		  = {1.0f, PROJECT_CREATOR_FOOTER_HEIGHT};
		recent_footer_in.flow			  = ui::flow_e::row;
		recent_footer_in.child_spacing	  = theme.item_spacing;
		recent_footer_in.child_margins	  = {0.0f, 12.0f, 0.0f, 12.0f};
		paint.set_custom(_recent_footer, draw_footer_bar, &ui);

		_recent_footer_label = ui.allocate_widget();
		ui.set_widget_debug_name(_recent_footer_label, "project_creator_recent_footer_label");
		tree.attach(_recent_footer, _recent_footer_label);
		tree.draw_order(_recent_footer_label) = tree.draw_order_const(_recent_footer) + 1;

		ui::layout_in_t& recent_footer_lbl_in = tree.in(_recent_footer_label);
		recent_footer_lbl_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		recent_footer_lbl_in.pos_value.y	  = 0.5f;
		recent_footer_lbl_in.anchor_y		  = ui::anchor_e::center;

		const ui::widget_id_t recent_footer_filler = ui.allocate_widget();
		tree.attach(_recent_footer, recent_footer_filler);
		tree.in(recent_footer_filler).size_mode_x = ui::axis_mode_e::fill;
		tree.in(recent_footer_filler).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(recent_footer_filler).size_value  = {1.0f, 1.0f};

		if (config.on_cancel != nullptr)
		{
			_cancel_recent_button.init(ui, _recent_footer, {.text = "Cancel", .width = {.mode = editor_widget_width_e::fixed, .value = 92.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::normal, .elevate_draw_order = true});

			ui::layout_in_t& cancel_recent_in = tree.in(_cancel_recent_button.get_root());
			cancel_recent_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			cancel_recent_in.pos_value.y	  = 0.5f;
			cancel_recent_in.anchor_y		  = ui::anchor_e::center;
			ui.get_input().set_listener(_cancel_recent_button.get_root(), {.on_click = on_cancel_pressed, .user_data = this});
		}

		_open_selected_button.init(
			ui, _recent_footer, {.text = "Open Selected", .width = {.mode = editor_widget_width_e::fixed, .value = 120.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::accent_subtle, .elevate_draw_order = true});

		ui::layout_in_t& open_sel_in = tree.in(_open_selected_button.get_root());
		open_sel_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		open_sel_in.pos_value.y		 = 0.5f;
		open_sel_in.anchor_y		 = ui::anchor_e::center;
		ui.get_input().set_listener(_open_selected_button.get_root(), {.on_click = on_open_selected_pressed, .user_data = this});

		// view 2: create new project
		_create_view = ui.allocate_widget();
		ui.set_widget_debug_name(_create_view, "project_creator_create_view");
		tree.attach(_inner_root, _create_view);

		ui::layout_in_t& create_view_in = tree.in(_create_view);
		create_view_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		create_view_in.size_mode_y		= ui::axis_mode_e::fill;
		create_view_in.size_value		= {1.0f, 1.0f};
		create_view_in.flow				= ui::flow_e::column;
		create_view_in.child_spacing	= 0.0f;

		_create_scroll_area = ui.allocate_widget();
		ui.set_widget_debug_name(_create_scroll_area, "project_creator_create_scroll");
		tree.attach(_create_view, _create_scroll_area);

		ui::layout_in_t& create_scroll_in = tree.in(_create_scroll_area);
		create_scroll_in.flags			  = ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
		create_scroll_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;
		create_scroll_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		create_scroll_in.size_mode_y	  = ui::axis_mode_e::fill;
		create_scroll_in.size_value		  = {1.0f, 1.0f};
		paint.set_rect(_create_scroll_area, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		_create_content = ui.allocate_widget();
		ui.set_widget_debug_name(_create_content, "project_creator_create_content");
		tree.attach(_create_scroll_area, _create_content);
		tree.draw_order(_create_content) = tree.draw_order_const(_create_scroll_area) + 1;

		ui::layout_in_t& create_content_in = tree.in(_create_content);
		create_content_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		create_content_in.size_mode_y	   = ui::axis_mode_e::sum_children;
		create_content_in.size_value	   = {1.0f, 1.0f};
		create_content_in.flow			   = ui::flow_e::column;
		create_content_in.child_spacing	   = theme.item_spacing;

		_create_scrollbar.init(ui, {.target = _create_scroll_area, .axes = editor_scrollbar_axis_y});

		// setup fold
		_setup_fold.init(ui, _create_content, {.label = "Project Setup", .folded = false});
		const ui::widget_id_t setup_body  = _setup_fold.get_body();
		tree.in(setup_body).child_spacing = 0.0f;

		const editor_property_row_t name_row = editor_misc_widgets_t::make_property_row_with_label(ui, setup_body, "Project Name");
		u8*							name_ptr = reinterpret_cast<u8*>(&_project_name);

		_name_input.init(ui,
						 name_row.right,
						 {
							 .field =
								 {
									 .fields = {.data = &name_ptr, .size = 1},
									 .type	 = editor_input_field_field_type_e::string,
								 },
							 .callbacks	  = {.edited = on_create_field_changed, .user_data = this},
							 .placeholder = "MyProject",
						 });

		ui::layout_in_t& name_in = tree.in(_name_input.get_root());
		name_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		name_in.pos_value.y		 = 0.5f;
		name_in.anchor_y		 = ui::anchor_e::center;
		name_in.size_mode_x		 = ui::axis_mode_e::fill;
		name_in.size_mode_y		 = ui::axis_mode_e::fixed;
		name_in.size_value		 = {1.0f, theme.item_height};

		const editor_property_row_t dir_row = editor_misc_widgets_t::make_property_row_with_label(ui, setup_body, "Location");
		u8*							dir_ptr = reinterpret_cast<u8*>(&_project_directory);

		_directory_input.init(ui,
							  dir_row.right,
							  {
								  .field =
									  {
										  .fields = {.data = &dir_ptr, .size = 1},
										  .type	  = editor_input_field_field_type_e::string,
									  },
								  .callbacks	 = {.edited = on_create_field_changed, .user_data = this},
								  .placeholder	 = "Select folder...",
								  .use_monospace = true,
							  });

		ui::layout_in_t& dir_in = tree.in(_directory_input.get_root());
		dir_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		dir_in.pos_value.y		= 0.5f;
		dir_in.anchor_y			= ui::anchor_e::center;
		dir_in.size_mode_x		= ui::axis_mode_e::fill;
		dir_in.size_mode_y		= ui::axis_mode_e::fixed;
		dir_in.size_value		= {1.0f, theme.item_height};

		_browse_directory_button = editor_icon_widgets_t::add_toolbar_icon_button(ui, dir_row.right, ICON_FOLDER, theme.item_height, theme.text_small_px_size);
		ui.get_input().set_listener(_browse_directory_button, {.on_click = on_browse_directory_pressed, .user_data = this});
		editor_tooltip_controller_t::find(ui)->set_tooltip(_browse_directory_button, {.text = "Browse Folder"});

		const editor_property_row_t subfolder_row = editor_misc_widgets_t::make_property_row_with_label(ui, setup_body, "Create Subfolder");

		const ui::widget_id_t subfolder_hint = ui.allocate_widget();
		ui.set_widget_debug_name(subfolder_hint, "project_creator_subfolder_hint");
		tree.attach(subfolder_row.right, subfolder_hint);
		tree.draw_order(subfolder_hint) = tree.draw_order_const(subfolder_row.right) + 1;

		ui::layout_in_t& hint_in = tree.in(subfolder_hint);
		hint_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		hint_in.pos_value.y		 = 0.5f;
		hint_in.anchor_y		 = ui::anchor_e::center;
		ui.set_widget_text(subfolder_hint, "Create dedicated project directory");

		paint.set_text(subfolder_hint,
					   ui.widget_text(subfolder_hint),
					   ui.widget_text_len(subfolder_hint),
					   {.font = theme.font_default, .color = theme.color_text1, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		const ui::widget_id_t subfolder_filler = ui.allocate_widget();
		tree.attach(subfolder_row.right, subfolder_filler);
		tree.in(subfolder_filler).size_mode_x = ui::axis_mode_e::fill;
		tree.in(subfolder_filler).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(subfolder_filler).size_value  = {1.0f, 1.0f};

		u8* subfolder_ptr = &_create_subfolder;

		_subfolder_checkbox.init(ui,
								 subfolder_row.right,
								 {
									 .field =
										 {
											 .fields	 = {.data = &subfolder_ptr, .size = 1},
											 .field_size = sizeof(u8),
										 },
									 .callbacks = {.edited = on_create_field_changed, .user_data = this},
								 });

		ui::layout_in_t& subfolder_chk_in = tree.in(_subfolder_checkbox.get_root());
		subfolder_chk_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		subfolder_chk_in.pos_value.y	  = 0.5f;
		subfolder_chk_in.anchor_y		  = ui::anchor_e::center;

		editor_misc_widgets_t::apply_alternating_row_backgrounds(ui, setup_body);

		_output_strip = ui.allocate_widget();
		ui.set_widget_debug_name(_output_strip, "project_creator_output_strip");
		tree.attach(setup_body, _output_strip);

		ui::layout_in_t& output_in = tree.in(_output_strip);
		output_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		output_in.size_mode_y	   = ui::axis_mode_e::fixed;
		output_in.size_value	   = {1.0f, PROJECT_CREATOR_OUTPUT_HEIGHT};
		output_in.flow			   = ui::flow_e::row;
		output_in.child_margins	   = {0.0f, 12.0f, 0.0f, 12.0f};
		output_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;
		paint.set_custom(_output_strip, draw_output_strip, &ui);

		_output_path_label = ui.allocate_widget();
		ui.set_widget_debug_name(_output_path_label, "project_creator_output_path");
		tree.attach(_output_strip, _output_path_label);
		tree.draw_order(_output_path_label) = tree.draw_order_const(_output_strip) + 1;

		ui::layout_in_t& output_lbl_in = tree.in(_output_path_label);
		output_lbl_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		output_lbl_in.pos_value.y	   = 0.5f;
		output_lbl_in.anchor_y		   = ui::anchor_e::center;

		// starter asset packs fold
		_packs_fold.init(ui, _create_content, {.label = "Starter Asset Packs", .folded = false});
		const ui::widget_id_t packs_body = _packs_fold.get_body();

		ui::layout_in_t& packs_body_in = tree.in(packs_body);
		packs_body_in.child_spacing	   = 8.0f;
		packs_body_in.child_margins	   = {10.0f, 12.0f, 10.0f, 12.0f};

		for (u32 row_index = 0; row_index < STARTER_PACK_COUNT; row_index += 2)
		{
			const ui::widget_id_t grid_row = ui.allocate_widget();
			ui.set_widget_debug_name(grid_row, "project_creator_pack_row");
			tree.attach(packs_body, grid_row);

			ui::layout_in_t& grid_row_in = tree.in(grid_row);
			grid_row_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
			grid_row_in.size_mode_y		 = ui::axis_mode_e::fixed;
			grid_row_in.size_value		 = {1.0f, PROJECT_CREATOR_PACK_CARD_HEIGHT};
			grid_row_in.flow			 = ui::flow_e::row;
			grid_row_in.child_spacing	 = 8.0f;

			for (u32 col = 0; col < 2; ++col)
			{
				const u32 pack_index = row_index + col;

				if (pack_index >= STARTER_PACK_COUNT)
					break;

				pack_card_t&					   card = _pack_cards[pack_index];
				const editor_starter_asset_pack_t& pack = STARTER_ASSET_PACKS[pack_index];

				card.owner		= this;
				card.pack_index = pack_index;

				card.root = ui.allocate_widget();
				ui.set_widget_debug_name(card.root, "project_creator_pack_card");
				tree.attach(grid_row, card.root);

				ui::layout_in_t& card_in = tree.in(card.root);
				card_in.flags			 = ui::wf_visible | ui::wf_input;
				card_in.size_mode_x		 = ui::axis_mode_e::fill;
				card_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
				card_in.size_value		 = {1.0f, 1.0f};
				card_in.flow			 = ui::flow_e::row;
				card_in.child_spacing	 = 10.0f;
				card_in.child_margins	 = {10.0f, 10.0f, 10.0f, 10.0f};
				ui.get_input().set_listener(card.root, {.on_click = on_pack_card_clicked, .user_data = &card});

				const u32 card_order = tree.draw_order_const(card.root);

				card.icon_box = ui.allocate_widget();
				ui.set_widget_debug_name(card.icon_box, "project_creator_pack_icon_box");
				tree.attach(card.root, card.icon_box);
				tree.draw_order(card.icon_box) = card_order + 1;

				ui::layout_in_t& icon_box_in = tree.in(card.icon_box);
				icon_box_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				icon_box_in.pos_value.y		 = 0.5f;
				icon_box_in.anchor_y		 = ui::anchor_e::center;
				icon_box_in.size_mode_x		 = ui::axis_mode_e::fixed;
				icon_box_in.size_mode_y		 = ui::axis_mode_e::fixed;
				icon_box_in.size_value		 = {32.0f, 32.0f};

				card.icon_label					 = editor_icon_widgets_t::add_icon(ui, card.icon_box, pack.icon, theme.text_big_px_size, theme.color_text1);
				tree.draw_order(card.icon_label) = card_order + 2;

				const ui::widget_id_t text_col = ui.allocate_widget();
				ui.set_widget_debug_name(text_col, "project_creator_pack_text_col");
				tree.attach(card.root, text_col);

				ui::layout_in_t& text_col_in = tree.in(text_col);
				text_col_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				text_col_in.pos_value.y		 = 0.5f;
				text_col_in.anchor_y		 = ui::anchor_e::center;
				text_col_in.size_mode_x		 = ui::axis_mode_e::fill;
				text_col_in.size_mode_y		 = ui::axis_mode_e::sum_children;
				text_col_in.flow			 = ui::flow_e::column;
				text_col_in.child_spacing	 = 3.0f;

				const ui::widget_id_t top_line = ui.allocate_widget();
				tree.attach(text_col, top_line);

				ui::layout_in_t& top_line_in = tree.in(top_line);
				top_line_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
				top_line_in.size_mode_y		 = ui::axis_mode_e::fixed;
				top_line_in.size_value		 = {1.0f, 16.0f};
				top_line_in.flow			 = ui::flow_e::row;
				top_line_in.child_spacing	 = 6.0f;

				const ui::widget_id_t title_lbl = ui.allocate_widget();
				tree.attach(top_line, title_lbl);
				tree.draw_order(title_lbl) = card_order + 1;

				ui::layout_in_t& title_in = tree.in(title_lbl);
				title_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				title_in.pos_value.y	  = 0.5f;
				title_in.anchor_y		  = ui::anchor_e::center;
				ui.set_widget_text(title_lbl, pack.name);

				paint.set_text(title_lbl,
							   ui.widget_text(title_lbl),
							   ui.widget_text_len(title_lbl),
							   {.font = theme.font_title_bold, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

				const ui::widget_id_t top_line_filler = ui.allocate_widget();
				tree.attach(top_line, top_line_filler);
				tree.in(top_line_filler).size_mode_x = ui::axis_mode_e::fill;
				tree.in(top_line_filler).size_mode_y = ui::axis_mode_e::parent_relative;
				tree.in(top_line_filler).size_value	 = {1.0f, 1.0f};

				card.check_box = ui.allocate_widget();
				ui.set_widget_debug_name(card.check_box, "project_creator_pack_check");
				tree.attach(top_line, card.check_box);
				tree.draw_order(card.check_box) = card_order + 1;

				ui::layout_in_t& check_in = tree.in(card.check_box);
				check_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				check_in.pos_value.y	  = 0.5f;
				check_in.anchor_y		  = ui::anchor_e::center;
				check_in.size_mode_x	  = ui::axis_mode_e::fixed;
				check_in.size_mode_y	  = ui::axis_mode_e::fixed;
				check_in.size_value		  = {15.0f, 15.0f};

				card.check_label				  = editor_icon_widgets_t::add_icon(ui, card.check_box, ICON_CHECK, 9.0f, theme.color_accent1);
				tree.draw_order(card.check_label) = card_order + 2;

				const ui::widget_id_t desc_lbl = ui.allocate_widget();
				tree.attach(text_col, desc_lbl);
				tree.draw_order(desc_lbl) = card_order + 1;
				ui.set_widget_text(desc_lbl, pack.description);

				paint.set_text(desc_lbl, ui.widget_text(desc_lbl), ui.widget_text_len(desc_lbl), {.font = theme.font_default, .color = theme.color_text1, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

				refresh_pack_card(pack_index);
			}
		}

		// create footer (empty left unless error)
		_create_footer = ui.allocate_widget();
		ui.set_widget_debug_name(_create_footer, "project_creator_create_footer");
		tree.attach(_create_view, _create_footer);

		ui::layout_in_t& create_footer_in = tree.in(_create_footer);
		create_footer_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		create_footer_in.size_mode_y	  = ui::axis_mode_e::fixed;
		create_footer_in.size_value		  = {1.0f, PROJECT_CREATOR_FOOTER_HEIGHT};
		create_footer_in.flow			  = ui::flow_e::row;
		create_footer_in.child_spacing	  = theme.item_spacing;
		create_footer_in.child_margins	  = {0.0f, 12.0f, 0.0f, 12.0f};
		paint.set_custom(_create_footer, draw_footer_bar, &ui);

		_create_error_label = ui.allocate_widget();
		ui.set_widget_debug_name(_create_error_label, "project_creator_create_error");
		tree.attach(_create_footer, _create_error_label);
		tree.draw_order(_create_error_label) = tree.draw_order_const(_create_footer) + 1;

		ui::layout_in_t& create_err_in = tree.in(_create_error_label);
		create_err_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		create_err_in.pos_value.y	   = 0.5f;
		create_err_in.anchor_y		   = ui::anchor_e::center;
		clear_create_error();

		const ui::widget_id_t create_footer_filler = ui.allocate_widget();
		tree.attach(_create_footer, create_footer_filler);
		tree.in(create_footer_filler).size_mode_x = ui::axis_mode_e::fill;
		tree.in(create_footer_filler).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(create_footer_filler).size_value  = {1.0f, 1.0f};

		_cancel_create_button.init(ui, _create_footer, {.text = "Cancel", .width = {.mode = editor_widget_width_e::fixed, .value = 92.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::normal, .elevate_draw_order = true});

		ui::layout_in_t& cancel_in = tree.in(_cancel_create_button.get_root());
		cancel_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		cancel_in.pos_value.y	   = 0.5f;
		cancel_in.anchor_y		   = ui::anchor_e::center;
		ui.get_input().set_listener(_cancel_create_button.get_root(), {.on_click = on_back_pressed, .user_data = this});

		_create_button.init(
			ui, _create_footer, {.text = "Create & Open", .width = {.mode = editor_widget_width_e::fixed, .value = 126.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::accent_subtle, .elevate_draw_order = true});

		ui::layout_in_t& create_btn_in = tree.in(_create_button.get_root());
		create_btn_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		create_btn_in.pos_value.y	   = 0.5f;
		create_btn_in.anchor_y		   = ui::anchor_e::center;
		ui.get_input().set_listener(_create_button.get_root(), {.on_click = on_create_pressed, .user_data = this});

		init_default_create_directory();
		refresh_recent_list();
		refresh_create_preview();
		set_view_mode(view_mode_e::recent_projects);

		ui.set_pre_layout_tick(_root, on_tick, this);
	}

	void editor_widget_project_creator_t::uninit()
	{
		_ui->clear_pre_layout_tick(_root);
		clear_recent_rows();

		_recent_scrollbar.uninit();
		_create_scrollbar.uninit();

		editor_tooltip_controller_t::find(*_ui)->clear_tooltip(_browse_directory_button);
		_ui->get_input().clear_listener(_browse_directory_button);
		_ui->get_input().clear_listener(_open_existing_button.get_root());
		_ui->get_input().clear_listener(_new_project_button.get_root());
		_ui->get_input().clear_listener(_back_button.get_root());

		if (_cancel_recent_button.get_root() != NULL_WIDGET)
			_ui->get_input().clear_listener(_cancel_recent_button.get_root());

		_ui->get_input().clear_listener(_open_selected_button.get_root());
		_ui->get_input().clear_listener(_cancel_create_button.get_root());
		_ui->get_input().clear_listener(_create_button.get_root());

		for (pack_card_t& card : _pack_cards)
		{
			if (card.root != NULL_WIDGET)
				_ui->get_input().clear_listener(card.root);

			card = {};
		}

		_open_existing_button.uninit();
		_new_project_button.uninit();
		_back_button.uninit();

		if (_cancel_recent_button.get_root() != NULL_WIDGET)
			_cancel_recent_button.uninit();

		_open_selected_button.uninit();
		_cancel_create_button.uninit();
		_create_button.uninit();
		_search_input.uninit();
		_name_input.uninit();
		_directory_input.uninit();
		_subfolder_checkbox.uninit();
		_packs_fold.uninit();
		_setup_fold.uninit();
		_ui->deallocate_widget(_root);

		_creator_config			 = {};
		_search_text			 = {};
		_project_name			 = {};
		_project_directory		 = {};
		_selected_recent_path	 = {};
		_ui						 = nullptr;
		_root					 = NULL_WIDGET;
		_inner_root				 = NULL_WIDGET;
		_header_bar				 = NULL_WIDGET;
		_recent_view			 = NULL_WIDGET;
		_recent_scroll_area		 = NULL_WIDGET;
		_recent_list			 = NULL_WIDGET;
		_recent_empty_label		 = NULL_WIDGET;
		_recent_footer			 = NULL_WIDGET;
		_recent_footer_label	 = NULL_WIDGET;
		_create_view			 = NULL_WIDGET;
		_create_scroll_area		 = NULL_WIDGET;
		_create_content			 = NULL_WIDGET;
		_browse_directory_button = NULL_WIDGET;
		_output_strip			 = NULL_WIDGET;
		_output_path_label		 = NULL_WIDGET;
		_create_footer			 = NULL_WIDGET;
		_create_error_label		 = NULL_WIDGET;
		_recent_refresh_pending	 = false;
	}

	void editor_widget_project_creator_t::set_view_mode(view_mode_e mode)
	{
		_view_mode = mode;

		ui::layout_tree_t& tree		 = _ui->get_tree();
		const bool		   is_recent = _view_mode == view_mode_e::recent_projects;
		const bool		   is_create = _view_mode == view_mode_e::create_project;

		tree.set_visible(_open_existing_button.get_root(), is_recent);
		tree.set_visible(_new_project_button.get_root(), is_recent);
		tree.set_visible(_back_button.get_root(), is_create);
		tree.set_visible(_recent_view, is_recent);
		tree.set_visible(_create_view, is_create);

		if (is_create)
		{
			clear_create_error();
			refresh_create_preview();
		}
	}

	void editor_widget_project_creator_t::clear_recent_rows()
	{
		for (recent_row_t& row : _recent_rows)
		{
			if (row.reveal_button != nullptr)
			{
				row.reveal_button->uninit();
				delete row.reveal_button;
			}

			if (row.remove_button != nullptr)
			{
				row.remove_button->uninit();
				delete row.remove_button;
			}

			if (row.root != NULL_WIDGET)
			{
				_ui->get_input().clear_listener(row.root);
				_ui->deallocate_widget(row.root);
			}
		}

		_recent_rows.resize(0);
	}

	void editor_widget_project_creator_t::refresh_recent_list()
	{
		clear_recent_rows();

		ui::ui_context&							 ui		 = *_ui;
		ui::layout_tree_t&						 tree	 = ui.get_tree();
		ui::paint_layer_t&						 paint	 = ui.get_paint();
		const editor_theme_t&					 theme	 = editor_theme_t::get();
		const vector_t<editor_recent_project_t>& recents = editor_settings_t::get().recent_projects;

		_recent_rows.reserve(recents.size());

		u32 visible_index = 0;

		for (const editor_recent_project_t& entry : recents)
		{
			const string_t name = file_system_t::get_filename_from_path(entry.path);

			if (!_search_text.empty())
			{
				const bool match_name = string_util::contains_case_insensitive(name.c_str(), name.size(), _search_text.c_str(), _search_text.size());
				const bool match_path = string_util::contains_case_insensitive(entry.path.c_str(), entry.path.size(), _search_text.c_str(), _search_text.size());

				if (!match_name && !match_path)
					continue;
			}

			const bool exists = file_system_t::exists(entry.path.c_str());

			_recent_rows.push_back({});
			recent_row_t& row = _recent_rows.back();
			row.owner		  = this;
			row.path		  = entry.path;
			row.exists		  = exists;
			row.is_alt		  = (visible_index & 1u) != 0u;
			++visible_index;

			row.root = ui.allocate_widget();
			ui.set_widget_debug_name(row.root, "project_creator_recent_row");
			tree.attach(_recent_list, row.root);

			const u32 row_order = tree.draw_order_const(row.root);

			ui::layout_in_t& row_in = tree.in(row.root);
			row_in.flags			= ui::wf_visible | ui::wf_input | ui::wf_focusable;
			row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			row_in.size_mode_y		= ui::axis_mode_e::fixed;
			row_in.size_value		= {1.0f, PROJECT_CREATOR_RECENT_HEIGHT};
			row_in.flow				= ui::flow_e::row;
			row_in.child_spacing	= 10.0f;
			row_in.child_margins	= {0.0f, 12.0f, 0.0f, 12.0f};

			const ui::listener_bundle_t row_listener{
				.on_click		 = on_recent_row_clicked,
				.on_double_click = on_recent_row_double_clicked,
				.user_data		 = &row,
			};

			ui.get_input().set_listener(row.root, row_listener);

			row.badge = ui.allocate_widget();
			ui.set_widget_debug_name(row.badge, "project_creator_recent_badge");
			tree.attach(row.root, row.badge);
			tree.draw_order(row.badge) = row_order + 1;

			ui::layout_in_t& badge_in = tree.in(row.badge);
			badge_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			badge_in.pos_value.y	  = 0.5f;
			badge_in.anchor_y		  = ui::anchor_e::center;
			badge_in.size_mode_x	  = ui::axis_mode_e::fixed;
			badge_in.size_mode_y	  = ui::axis_mode_e::fixed;
			badge_in.size_value		  = {32.0f, 32.0f};

			char initial[2] = {'P', '\0'};

			if (!name.empty())
			{
				const char c = name[0];
				initial[0]	 = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
			}

			row.badge_label = ui.allocate_widget();
			tree.attach(row.badge, row.badge_label);
			tree.draw_order(row.badge_label) = row_order + 2;

			ui::layout_in_t& badge_lbl_in = tree.in(row.badge_label);
			badge_lbl_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
			badge_lbl_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			badge_lbl_in.pos_value		  = {0.5f, 0.5f};
			badge_lbl_in.anchor_x		  = ui::anchor_e::center;
			badge_lbl_in.anchor_y		  = ui::anchor_e::center;
			ui.set_widget_text(row.badge_label, initial);

			const ui::widget_id_t info_col = ui.allocate_widget();
			tree.attach(row.root, info_col);

			ui::layout_in_t& info_in = tree.in(info_col);
			info_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			info_in.pos_value.y		 = 0.5f;
			info_in.anchor_y		 = ui::anchor_e::center;
			info_in.size_mode_x		 = ui::axis_mode_e::fill;
			info_in.size_mode_y		 = ui::axis_mode_e::sum_children;
			info_in.flow			 = ui::flow_e::column;
			info_in.child_spacing	 = 2.0f;
			info_in.child_clip_mode	 = ui::clip_mode_e::scissor_rect;

			const ui::widget_id_t title_line = ui.allocate_widget();
			tree.attach(info_col, title_line);

			ui::layout_in_t& title_line_in = tree.in(title_line);
			title_line_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
			title_line_in.size_mode_y	   = ui::axis_mode_e::fixed;
			title_line_in.size_value	   = {1.0f, 16.0f};
			title_line_in.flow			   = ui::flow_e::row;
			title_line_in.child_spacing	   = 6.0f;

			const ui::widget_id_t name_lbl = ui.allocate_widget();
			tree.attach(title_line, name_lbl);
			tree.draw_order(name_lbl) = row_order + 1;

			ui::layout_in_t& name_lbl_in = tree.in(name_lbl);
			name_lbl_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			name_lbl_in.pos_value.y		 = 0.5f;
			name_lbl_in.anchor_y		 = ui::anchor_e::center;
			ui.set_widget_text(name_lbl, name.empty() ? "Unnamed Project" : name.c_str());

			paint.set_text(name_lbl,
						   ui.widget_text(name_lbl),
						   ui.widget_text_len(name_lbl),
						   {.font = theme.font_title_bold, .color = exists ? theme.color_text0 : theme.color_text2, .point_size = 13.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

			if (!exists)
			{
				const ui::widget_id_t missing_pill = ui.allocate_widget();
				tree.attach(title_line, missing_pill);
				tree.draw_order(missing_pill) = row_order + 1;

				ui::layout_in_t& pill_in = tree.in(missing_pill);
				pill_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				pill_in.pos_value.y		 = 0.5f;
				pill_in.anchor_y		 = ui::anchor_e::center;
				pill_in.size_mode_x		 = ui::axis_mode_e::sum_children;
				pill_in.size_mode_y		 = ui::axis_mode_e::fixed;
				pill_in.size_value		 = {0.0f, 15.0f};
				pill_in.flow			 = ui::flow_e::row;
				pill_in.child_margins	 = {0.0f, 5.0f, 0.0f, 5.0f};

				const vec4f_t warn_bg{theme.color_accent_warn.x, theme.color_accent_warn.y, theme.color_accent_warn.z, 0.12f};
				const vec4f_t warn_outline{theme.color_accent_warn.x, theme.color_accent_warn.y, theme.color_accent_warn.z, 0.45f};

				const ui::vg_rect_paint_t pill_rect{
					.fill_color_a	   = warn_bg,
					.fill_color_b	   = warn_bg,
					.outline_color	   = warn_outline,
					.outline_thickness = theme.outline_thickness,
				};

				paint.set_rect(missing_pill, pill_rect);

				const ui::widget_id_t missing_lbl = ui.allocate_widget();
				tree.attach(missing_pill, missing_lbl);
				tree.draw_order(missing_lbl) = row_order + 2;

				ui::layout_in_t& missing_lbl_in = tree.in(missing_lbl);
				missing_lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
				missing_lbl_in.pos_value.y		= 0.5f;
				missing_lbl_in.anchor_y			= ui::anchor_e::center;
				ui.set_widget_text(missing_lbl, "Missing");

				paint.set_text(missing_lbl,
							   ui.widget_text(missing_lbl),
							   ui.widget_text_len(missing_lbl),
							   {.font = theme.font_default, .color = theme.color_accent_warn, .point_size = theme.text_small_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
			}

			row.path_label = ui.allocate_widget();
			tree.attach(info_col, row.path_label);
			tree.draw_order(row.path_label) = row_order + 1;
			ui.set_widget_text(row.path_label, entry.path.c_str());

			char time_buf[32] = {};
			format_relative_time(entry.last_opened, time_buf, sizeof(time_buf));

			if (time_buf[0] != '\0' && exists)
			{
				const ui::widget_id_t time_lbl = ui.allocate_widget();
				tree.attach(row.root, time_lbl);
				tree.draw_order(time_lbl) = row_order + 1;

				ui::layout_in_t& time_in = tree.in(time_lbl);
				time_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				time_in.pos_value.y		 = 0.5f;
				time_in.anchor_y		 = ui::anchor_e::center;
				ui.set_widget_text(time_lbl, time_buf);

				paint.set_text(time_lbl, ui.widget_text(time_lbl), ui.widget_text_len(time_lbl), {.font = theme.font_default, .color = theme.color_text2, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
			}

			if (exists)
			{
				row.reveal_button = new editor_icon_button_t();
				row.reveal_button->init(ui,
										row.root,
										{
											.icon		= ICON_FOLDER,
											.tooltip	= "Show in Explorer",
											.on_clicked = on_recent_reveal_pressed,
											.user_data	= &row,
											.size		= 22.0f,
											.icon_size	= 11.0f,
											.style		= editor_icon_button_style_e::rail,
										});

				const ui::widget_id_t reveal_root					= row.reveal_button->get_root();
				tree.draw_order(reveal_root)						= row_order + 1;
				tree.draw_order(tree.node(reveal_root).first_child) = row_order + 2;
			}

			row.remove_button = new editor_icon_button_t();
			row.remove_button->init(ui,
									row.root,
									{
										.icon		= ICON_CROSS,
										.tooltip	= "Remove from Recent",
										.on_clicked = on_recent_remove_pressed,
										.user_data	= &row,
										.size		= 22.0f,
										.icon_size	= 10.0f,
										.style		= editor_icon_button_style_e::rail,
									});

			const ui::widget_id_t remove_root					= row.remove_button->get_root();
			tree.draw_order(remove_root)						= row_order + 1;
			tree.draw_order(tree.node(remove_root).first_child) = row_order + 2;
		}

		bool selection_found = false;

		for (const recent_row_t& row : _recent_rows)
		{
			if (row.path == _selected_recent_path)
			{
				selection_found = true;
				break;
			}
		}

		if (!selection_found)
		{
			_selected_recent_path.resize(0);

			for (const recent_row_t& row : _recent_rows)
			{
				if (row.exists)
				{
					_selected_recent_path = row.path;
					break;
				}
			}

			if (_selected_recent_path.empty() && !_recent_rows.empty())
				_selected_recent_path = _recent_rows[0].path;
		}

		const bool is_empty = _recent_rows.empty();
		tree.set_visible(_recent_empty_label, is_empty);

		if (is_empty)
		{
			const char* empty_msg = recents.empty() ? "No recent projects. Click Open... or New Project to get started." : "No recent projects match your search.";
			ui.set_widget_text(_recent_empty_label, empty_msg);

			paint.set_text(_recent_empty_label,
						   ui.widget_text(_recent_empty_label),
						   ui.widget_text_len(_recent_empty_label),
						   {.font = theme.font_default, .color = theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		const u32 total_recents	 = static_cast<u32>(recents.size());
		char	  footer_buf[64] = {};

		if (total_recents == 0)
			std::snprintf(footer_buf, sizeof(footer_buf), "No recent projects");
		else if (total_recents == 1)
			std::snprintf(footer_buf, sizeof(footer_buf), "1 recent project");
		else
			std::snprintf(footer_buf, sizeof(footer_buf), "%u recent projects", total_recents);

		ui.set_widget_text(_recent_footer_label, footer_buf);

		paint.set_text(_recent_footer_label,
					   ui.widget_text(_recent_footer_label),
					   ui.widget_text_len(_recent_footer_label),
					   {.font = theme.font_default, .color = theme.color_text2, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		refresh_recent_selection();
	}

	void editor_widget_project_creator_t::refresh_recent_selection()
	{
		ui::ui_context&		  ui		 = *_ui;
		ui::paint_layer_t&	  paint		 = ui.get_paint();
		const editor_theme_t& theme		 = editor_theme_t::get();
		bool				  can_launch = false;

		for (const recent_row_t& row : _recent_rows)
		{
			const bool				selected = row.path == _selected_recent_path;
			editor_tree_row_style_e style	 = row.is_alt ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even;

			if (selected)
			{
				style = editor_tree_row_style_e::selected_focused;

				if (row.exists)
					can_launch = true;
			}

			editor_misc_widgets_t::set_tree_row_background(ui, row.root, style);

			const ui::vg_rect_paint_t badge_rect{
				.fill_color_a	   = selected ? theme.color_fold_header_a : theme.color_panel,
				.fill_color_b	   = selected ? theme.color_fold_header_a : theme.color_panel,
				.outline_color	   = selected ? theme.color_button_accent_outline : theme.color_outline_light,
				.rounding		   = theme.item_rounding,
				.outline_thickness = theme.outline_thickness,
			};

			paint.set_rect(row.badge, badge_rect);

			paint.set_text(row.badge_label,
						   ui.widget_text(row.badge_label),
						   ui.widget_text_len(row.badge_label),
						   {.font = theme.font_title_bold, .color = selected ? theme.color_button_accent_text : theme.color_text1, .point_size = 13.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

			paint.set_text(row.path_label,
						   ui.widget_text(row.path_label),
						   ui.widget_text_len(row.path_label),
						   {.font = theme.font_default_mono, .color = selected ? theme.color_button_accent_text : theme.color_text2, .point_size = 10.5f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		ui::layout_in_t& open_sel_in = ui.get_tree().in(_open_selected_button.get_root());

		if (can_launch)
			open_sel_in.flags &= ~ui::wf_disabled;
		else
			open_sel_in.flags |= ui::wf_disabled;
	}

	void editor_widget_project_creator_t::refresh_create_preview()
	{
		const editor_theme_t& theme	 = editor_theme_t::get();
		const string_t		  output = build_project_output_path(_project_directory, _project_name, _create_subfolder != 0);

		if (output.empty())
		{
			_ui->set_widget_text(_output_path_label, "Select a location and enter a project name");

			_ui->get_paint().set_text(_output_path_label,
									  _ui->widget_text(_output_path_label),
									  _ui->widget_text_len(_output_path_label),
									  {.font = theme.font_default_mono, .color = theme.color_text2, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}
		else
		{
			_ui->set_widget_text(_output_path_label, output.c_str());

			_ui->get_paint().set_text(_output_path_label,
									  _ui->widget_text(_output_path_label),
									  _ui->widget_text_len(_output_path_label),
									  {.font = theme.font_default_mono, .color = theme.color_text0, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}
	}

	void editor_widget_project_creator_t::refresh_pack_card(u32 index)
	{
		const pack_card_t&	  card	   = _pack_cards[index];
		const bool			  selected = _pack_selected[index];
		const editor_theme_t& theme	   = editor_theme_t::get();
		ui::paint_layer_t&	  paint	   = _ui->get_paint();

		const ui::vg_rect_paint_t card_rect{
			.fill_color_a	   = selected ? theme.color_accent1_subtle_bg : theme.color_frame_light,
			.fill_color_b	   = selected ? theme.color_accent1_subtle_bg : theme.color_frame_light,
			.outline_color	   = selected ? theme.color_accent1_subtle_border : theme.color_outline_light,
			.outline_thickness = theme.outline_thickness,
		};

		paint.set_rect(card.root, card_rect);
		paint.set_hover_color(card.root, selected ? theme.color_accent1_subtle_hover : theme.color_panel_light);
		paint.set_press_color(card.root, theme.color_panel);

		const ui::vg_rect_paint_t icon_rect{
			.fill_color_a	   = selected ? theme.color_accent1_subtle_bg : theme.color_panel,
			.fill_color_b	   = selected ? theme.color_accent1_subtle_bg : theme.color_panel,
			.outline_color	   = selected ? theme.color_accent1_subtle_border : theme.color_outline_light,
			.rounding		   = theme.item_rounding,
			.outline_thickness = theme.outline_thickness,
		};

		paint.set_rect(card.icon_box, icon_rect);
		paint.def(card.icon_label).text.color = selected ? theme.color_accent1 : theme.color_text1;

		const ui::vg_rect_paint_t check_rect{
			.fill_color_a	   = selected ? theme.color_accent1_subtle_bg : theme.color_panel,
			.fill_color_b	   = selected ? theme.color_accent1_subtle_bg : theme.color_panel,
			.outline_color	   = selected ? theme.color_accent1_subtle_border : theme.color_outline_light,
			.rounding		   = theme.item_rounding,
			.outline_thickness = theme.outline_thickness,
		};

		paint.set_rect(card.check_box, check_rect);
		_ui->get_tree().set_visible(card.check_label, selected);
	}

	void editor_widget_project_creator_t::init_default_create_directory()
	{
		const editor_settings_t& settings = editor_settings_t::get();
		string_t				 seed	  = {};

		if (!settings.recent_projects.empty())
			seed = settings.recent_projects[0].path;
		else if (!settings.last_project_path.empty())
			seed = settings.last_project_path;

		if (!seed.empty())
		{
			string_t project_dir = file_system_t::get_directory_of_file(seed.c_str());

			if (!project_dir.empty() && (project_dir.back() == '/' || project_dir.back() == '\\'))
				project_dir.pop_back();

			string_t parent_dir = file_system_t::get_directory_of_file(project_dir.c_str());

			if (!parent_dir.empty() && file_system_t::is_directory(parent_dir.c_str()))
			{
				_project_directory = parent_dir;
				_directory_input.refresh_field_data();
				return;
			}
		}

		string_t user_dir = file_system_t::get_user_directory();

		if (!user_dir.empty() && file_system_t::is_directory(user_dir.c_str()))
		{
			file_system_t::fix_path(user_dir);
			file_system_t::fix_path_end_slash(user_dir);
			_project_directory = user_dir;
			_directory_input.refresh_field_data();
		}
	}

	void editor_widget_project_creator_t::show_recent_error(const char* text)
	{
		const editor_theme_t& theme = editor_theme_t::get();
		_ui->set_widget_text(_recent_footer_label, text);

		_ui->get_paint().set_text(_recent_footer_label,
								  _ui->widget_text(_recent_footer_label),
								  _ui->widget_text_len(_recent_footer_label),
								  {.font = theme.font_default, .color = theme.color_accent_err, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_widget_project_creator_t::show_create_error(const char* text)
	{
		const editor_theme_t& theme = editor_theme_t::get();
		_ui->set_widget_text(_create_error_label, text);

		_ui->get_paint().set_text(_create_error_label,
								  _ui->widget_text(_create_error_label),
								  _ui->widget_text_len(_create_error_label),
								  {.font = theme.font_default, .color = theme.color_accent_err, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_widget_project_creator_t::clear_create_error()
	{
		const editor_theme_t& theme = editor_theme_t::get();
		_ui->set_widget_text(_create_error_label, "");

		_ui->get_paint().set_text(_create_error_label,
								  _ui->widget_text(_create_error_label),
								  _ui->widget_text_len(_create_error_label),
								  {.font = theme.font_default, .color = theme.color_accent_err, .point_size = 11.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_widget_project_creator_t::notify_project_selected(const char* path)
	{
		if (_creator_config.on_project_selected != nullptr)
			_creator_config.on_project_selected(path, _creator_config.user_data);
	}

	void editor_widget_project_creator_t::try_load_path(const char* raw_path)
	{
		if (raw_path == nullptr || raw_path[0] == '\0')
			return;

		string_t path = raw_path;
		file_system_t::fix_path(path);

		if (!file_system_t::exists(path.c_str()))
		{
			SFG_ERR("project file does not exist {0}", path.c_str());
			show_recent_error("Selected project file does not exist.");
			return;
		}

		if (file_system_t::get_file_extension(path) != "sfg_project")
		{
			show_recent_error("Selected file is not a Stakeforge project.");
			return;
		}

		if (!editor_project_t::try_validate(path.c_str()))
		{
			SFG_ERR("failed loading project {0}", path.c_str());
			show_recent_error("Selected project could not be loaded.");
			return;
		}

		notify_project_selected(path.c_str());
	}

	void editor_widget_project_creator_t::try_create()
	{
		clear_create_error();

		if (_project_directory.empty())
		{
			show_create_error("Select a project location.");
			return;
		}

		string_t directory = _project_directory;
		file_system_t::fix_path(directory);

		if (!file_system_t::is_directory(directory.c_str()))
		{
			show_create_error("Selected location does not exist.");
			return;
		}

		string_t clean_name = _project_name;

		if (file_system_t::get_file_extension(clean_name) == "sfg_project")
			clean_name = file_system_t::remove_extensions_from_path(clean_name);

		if (!editor_directories_t::is_valid_asset_name(clean_name.c_str()))
		{
			show_create_error("Enter a valid project name.");
			return;
		}

		file_system_t::fix_path_end_slash(directory);
		string_t target_dir = directory;

		if (_create_subfolder != 0)
			target_dir += clean_name + "/";

		const string_t path = target_dir + clean_name + ".sfg_project";

		if (file_system_t::exists(path.c_str()))
		{
			show_create_error("Project file already exists.");
			return;
		}

		if (_create_subfolder != 0 && !file_system_t::ensure_directory(target_dir.c_str()))
		{
			SFG_ERR("failed creating project directory {0}", target_dir.c_str());
			show_create_error("Project directory could not be created.");
			return;
		}

		editor_project_t project = editor_project_t::make_default_project(path.c_str());

		if (!project.save(path.c_str()))
		{
			SFG_ERR("failed saving project {0}", path.c_str());
			show_create_error("Project file could not be saved.");
			return;
		}

		if (!editor_project_t::try_validate(path.c_str()))
		{
			SFG_ERR("failed loading project {0}", path.c_str());
			show_create_error("Created project could not be loaded.");
			return;
		}

		notify_project_selected(path.c_str());
	}

	void editor_widget_project_creator_t::on_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_project_creator_t& widget = *static_cast<editor_widget_project_creator_t*>(user_data);

		if (widget._recent_refresh_pending)
		{
			widget._recent_refresh_pending = false;
			widget.refresh_recent_list();
		}
	}

	void editor_widget_project_creator_t::on_open_existing_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_project_creator_t& widget	  = *static_cast<editor_widget_project_creator_t*>(user_data);
		const string_t					 selected = process::select_file("Open Stakeforge Project", "sfg_project");

		if (!selected.empty())
			widget.try_load_path(selected.c_str());
	}

	void editor_widget_project_creator_t::on_new_project_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_project_creator_t*>(user_data)->set_view_mode(view_mode_e::create_project);
	}

	void editor_widget_project_creator_t::on_back_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_project_creator_t*>(user_data)->set_view_mode(view_mode_e::recent_projects);
	}

	void editor_widget_project_creator_t::on_cancel_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_project_creator_t& widget = *static_cast<editor_widget_project_creator_t*>(user_data);

		if (widget._creator_config.on_cancel != nullptr)
			widget._creator_config.on_cancel(widget._creator_config.user_data);
	}

	void editor_widget_project_creator_t::on_open_selected_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_project_creator_t& widget = *static_cast<editor_widget_project_creator_t*>(user_data);
		widget.try_load_path(widget._selected_recent_path.c_str());
	}

	void editor_widget_project_creator_t::on_create_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_project_creator_t*>(user_data)->try_create();
	}

	void editor_widget_project_creator_t::on_browse_directory_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_project_creator_t& widget	  = *static_cast<editor_widget_project_creator_t*>(user_data);
		string_t						 selected = process::select_folder("Select Project Location");

		if (selected.empty())
			return;

		file_system_t::fix_path(selected);
		file_system_t::fix_path_end_slash(selected);
		widget._project_directory = selected;
		widget._directory_input.refresh_field_data();
		widget.clear_create_error();
		widget.refresh_create_preview();
	}

	void editor_widget_project_creator_t::on_search_changed(void* user_data)
	{
		static_cast<editor_widget_project_creator_t*>(user_data)->_recent_refresh_pending = true;
	}

	void editor_widget_project_creator_t::on_create_field_changed(void* user_data)
	{
		editor_widget_project_creator_t& widget = *static_cast<editor_widget_project_creator_t*>(user_data);
		widget.clear_create_error();
		widget.refresh_create_preview();
	}

	void editor_widget_project_creator_t::on_recent_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const recent_row_t&				 row	= *static_cast<const recent_row_t*>(user_data);
		editor_widget_project_creator_t& widget = *row.owner;
		widget._selected_recent_path			= row.path;
		widget.refresh_recent_selection();
	}

	void editor_widget_project_creator_t::on_recent_row_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const recent_row_t& row = *static_cast<const recent_row_t*>(user_data);
		row.owner->try_load_path(row.path.c_str());
	}

	void editor_widget_project_creator_t::on_recent_reveal_pressed(bool toggled, void* user_data)
	{
		const recent_row_t& row = *static_cast<const recent_row_t*>(user_data);
		const string_t		dir = file_system_t::get_directory_of_file(row.path.c_str());

		if (!dir.empty())
			process::open_directory(dir.c_str());
	}

	void editor_widget_project_creator_t::on_recent_remove_pressed(bool toggled, void* user_data)
	{
		const recent_row_t&				 row	= *static_cast<const recent_row_t*>(user_data);
		editor_widget_project_creator_t& widget = *row.owner;
		editor_settings_t::get().remove_recent_project(row.path.c_str());
		editor_settings_t::get().save();
		widget._recent_refresh_pending = true;
	}

	void editor_widget_project_creator_t::on_pack_card_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const pack_card_t&				 card	= *static_cast<const pack_card_t*>(user_data);
		editor_widget_project_creator_t& widget = *card.owner;
		widget._pack_selected[card.pack_index]	= !widget._pack_selected[card.pack_index];
		widget.refresh_pack_card(card.pack_index);
	}

	void editor_widget_project_creator_t::draw_header_strikes(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
		const editor_theme_t&	theme = editor_theme_t::get();
		const ui::layout_out_t& out	  = ui.get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const u32					draw_order = ui.get_tree().draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		ui::vg_convex_paint_t convex = {};
		convex.fill_color_b			 = theme.color_accent0;
		convex.fill_color_a			 = theme.color_accent0_dim;
		convex.gradient				 = ui::vg_gradient_e::vertical;
		convex.aa_thickness			 = theme.aa_thickness;

		canvas.push_clip({out.pos.x, out.pos.y, out.size.x, out.size.y}, ui::clip_mode_e::scissor_rect);

		const f32 width = out.size.x * 0.22f;
		const f32 lean	= 0.35f;

		editor_custom_draws_t::add_leaned_convex_rect(canvas, {out.pos.x, out.pos.y + out.size.y * 0.45f}, {width, out.size.y * 0.55f}, lean, convex, state, draw_order);
		editor_custom_draws_t::add_leaned_convex_rect(canvas, {out.pos.x + width * 1.35f, out.pos.y}, {width, out.size.y}, lean, convex, state, draw_order);

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_widget_project_creator_t::draw_footer_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
		const editor_theme_t&	theme = editor_theme_t::get();
		const ui::layout_out_t& out	  = ui.get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const u32					draw_order = ui.get_tree().draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t bg_rect{
			.fill_color_a = theme.color_frame_light,
			.fill_color_b = theme.color_frame_light,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, bg_rect, state, draw_order);

		const ui::vg_rect_paint_t border_rect{
			.fill_color_a = theme.color_row_border,
			.fill_color_b = theme.color_row_border,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + 1.0f}, border_rect, state, draw_order);
	}

	void editor_widget_project_creator_t::draw_output_strip(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
		const editor_theme_t&	theme = editor_theme_t::get();
		const ui::layout_out_t& out	  = ui.get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const f32					scale	   = ui::get_valid_scale(ui.get_ui_scale());
		const u32					draw_order = ui.get_tree().draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t bg_rect{
			.fill_color_a = theme.color_frame_light,
			.fill_color_b = theme.color_frame_light,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, bg_rect, state, draw_order);

		const ui::vg_rect_paint_t accent_rect{
			.fill_color_a = theme.color_accent1,
			.fill_color_b = theme.color_accent1,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + theme.tree_accent_width * scale, out.pos.y + out.size.y}, accent_rect, state, draw_order);

		const ui::vg_rect_paint_t border_rect{
			.fill_color_a = theme.color_row_border,
			.fill_color_b = theme.color_row_border,
		};

		canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, border_rect, state, draw_order);
	}
}
