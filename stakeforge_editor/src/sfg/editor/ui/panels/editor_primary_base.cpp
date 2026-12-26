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
#include "editor/ui/panels/editor_primary_base.hpp"
#include "editor/ui/panels/editor_panel_registry.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/editor_action_menu_common.hpp"
#include "editor/ui/editor_entity_create_menu.hpp"
#include "editor/ui/editor_modal_controller.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/commands/editor_commands_world_view.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/widgets/editor_widget_project_creator.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_draws.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_project_cooker.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/plugin/editor_plugin_manager.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/platform/time.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

#include <cstdio>

#ifndef SFG_MAJOR
#define SFG_MAJOR 0
#endif

#ifndef SFG_MINOR
#define SFG_MINOR 0
#endif

#ifndef SFG_PATCH
#define SFG_PATCH 0
#endif

#ifndef SFG_BUILD
#define SFG_BUILD "unknown"
#endif

#define SFG_EDITOR_STRINGIFY_IMPL(x) #x
#define SFG_EDITOR_STRINGIFY(x)		 SFG_EDITOR_STRINGIFY_IMPL(x)
#define SFG_EDITOR_VERSION_TEXT		 "v." SFG_EDITOR_STRINGIFY(SFG_MAJOR) "." SFG_EDITOR_STRINGIFY(SFG_MINOR) "." SFG_EDITOR_STRINGIFY(SFG_PATCH)
#define SFG_EDITOR_BUILD_TEXT		 "b." SFG_BUILD

namespace sfg
{
	namespace
	{
		enum class editor_file_menu_commands_e : u16
		{
			none,
			world_new,
			world_save,
			project_switch,
			project_settings,
			project_cook,
			project_open_plugin,
			project_recompile_plugin,
			project_reload_plugin,
			file_exit,
			edit_undo,
			edit_redo,
			edit_cut,
			edit_copy,
			edit_paste,
			layout_apply_default,
			view_align_camera,
			view_align_selection,
			debug_toggle_bounds,
			help_github,
			help_website,
			help_about,
		};

		constexpr u16 PANEL_MENU_COMMAND_BASE = 1000;
		constexpr u32 FILE_MENU_VIEW_INDEX	  = 2;

		bool is_editor_subpixel_text_enabled(void*)
		{
			return editor_text_rasterization_t::is_subpixel_enabled();
		}

		void set_editor_subpixel_text_enabled(u16, bool enabled, void*)
		{
			editor_app_t::get().set_text_subpixel_enabled(enabled);
		}

		const editor_action_menu_row_desc_t FILE_ROWS[] = {
			{.text = "World", .kind = editor_action_menu_row_kind_e::title},
			{
				.text = "New World",
				.disabled_query =
					[](void* user_data) {
						const editor_play_session_t& session = editor_world_controller_t::get().get_play_session();
						return session.is_playing() || session.is_play_requested();
					},
				.command = static_cast<u16>(editor_file_menu_commands_e::world_new),
			},
			{
				.text	  = "Save World",
				.shortcut = "Ctrl+S",
				.disabled_query =
					[](void* user_data) {
						const editor_world_controller_t& worlds	 = editor_world_controller_t::get();
						const editor_play_session_t&	 session = worlds.get_play_session();
						return worlds.get_main_world_handle().is_null() || session.is_playing() || session.is_play_requested();
					},
				.command = static_cast<u16>(editor_file_menu_commands_e::world_save),
			},
			{.text = "Project", .kind = editor_action_menu_row_kind_e::title},
			{.text = "Switch Projects", .command = static_cast<u16>(editor_file_menu_commands_e::project_switch)},
			{.text = "Project Settings", .command = static_cast<u16>(editor_file_menu_commands_e::project_settings)},
			{.text = "Cook Project", .command = static_cast<u16>(editor_file_menu_commands_e::project_cook)},
			{.text = "C++", .kind = editor_action_menu_row_kind_e::title},
			{
				.text			= "Open C++ Project",
				.disabled_query = [](void* user_data) { return !editor_plugin_manager_t::get().is_idle(); },
				.command		= static_cast<u16>(editor_file_menu_commands_e::project_open_plugin),
			},
			{
				.text			= "Recompile C++ Project",
				.disabled_query = [](void* user_data) { return !editor_plugin_manager_t::get().is_operation_allowed(); },
				.command		= static_cast<u16>(editor_file_menu_commands_e::project_recompile_plugin),
			},
			{
				.text			= "Reload C++ Project",
				.disabled_query = [](void* user_data) { return !editor_plugin_manager_t::get().is_operation_allowed(); },
				.command		= static_cast<u16>(editor_file_menu_commands_e::project_reload_plugin),
			},
			{.text = "Session", .kind = editor_action_menu_row_kind_e::title},
			{.text = "Exit", .shortcut = "Alt+F4", .command = static_cast<u16>(editor_file_menu_commands_e::file_exit)},
		};

		const editor_action_menu_row_desc_t EDIT_ROWS[] = {
			{.text = "History", .kind = editor_action_menu_row_kind_e::title},
			{.text = "Undo", .shortcut = "Ctrl+Z", .command = static_cast<u16>(editor_file_menu_commands_e::edit_undo)},
			{.text = "Redo", .shortcut = "Ctrl+Y", .command = static_cast<u16>(editor_file_menu_commands_e::edit_redo)},
			{.text = "Clipboard", .kind = editor_action_menu_row_kind_e::title},
			{.text = "Cut", .shortcut = "Ctrl+X", .command = static_cast<u16>(editor_file_menu_commands_e::edit_cut)},
			{.text = "Copy", .shortcut = "Ctrl+C", .command = static_cast<u16>(editor_file_menu_commands_e::edit_copy)},
			{.text = "Paste", .shortcut = "Ctrl+V", .command = static_cast<u16>(editor_file_menu_commands_e::edit_paste)},
		};

		const editor_action_menu_row_desc_t LAYOUT_ROWS[] = {
			{.text = "Apply Default Layout", .command = static_cast<u16>(editor_file_menu_commands_e::layout_apply_default)},
		};

		const editor_action_menu_row_desc_t VIEW_EDITOR_ROWS[] = {
			{.text = "Editor", .kind = editor_action_menu_row_kind_e::title},
			{
				.text	  = "Align Camera to Selection",
				.shortcut = "Ctrl+G",
				.command  = static_cast<u16>(editor_file_menu_commands_e::view_align_camera),
			},
			{
				.text	  = "Align Selection to Camera",
				.shortcut = "Ctrl+F",
				.command  = static_cast<u16>(editor_file_menu_commands_e::view_align_selection),
			},
			{.text = "Layouts", .children = LAYOUT_ROWS, .child_count = static_cast<u16>(sizeof(LAYOUT_ROWS) / sizeof(LAYOUT_ROWS[0]))},
			{.text = "Subpixel Text", .toggle_query = is_editor_subpixel_text_enabled, .toggle_callback = set_editor_subpixel_text_enabled, .kind = editor_action_menu_row_kind_e::toggle},
		};

		const editor_action_menu_row_desc_t DEBUG_ROWS[] = {
			{.text = "Toggle Bounds", .command = static_cast<u16>(editor_file_menu_commands_e::debug_toggle_bounds)},
		};

		const editor_action_menu_row_desc_t HELP_ROWS[] = {
			{.text = "Links", .kind = editor_action_menu_row_kind_e::title},
			{.text = "GitHub", .command = static_cast<u16>(editor_file_menu_commands_e::help_github)},
			{.text = "Website", .command = static_cast<u16>(editor_file_menu_commands_e::help_website)},
			{.text = "About", .kind = editor_action_menu_row_kind_e::title},
			{.text = "About", .command = static_cast<u16>(editor_file_menu_commands_e::help_about)},
		};

		const editor_file_menu_item_desc_t FILE_MENU_ITEMS[] = {
			{.text = "File", .rows = FILE_ROWS, .row_count = static_cast<u16>(sizeof(FILE_ROWS) / sizeof(FILE_ROWS[0]))},
			{.text = "Edit", .rows = EDIT_ROWS, .row_count = static_cast<u16>(sizeof(EDIT_ROWS) / sizeof(EDIT_ROWS[0]))},
			{.text = "View", .rows = nullptr, .row_count = 0},
			{.text = "Entity", .rows = editor_entity_create_menu_t::get_rows().data, .row_count = static_cast<u16>(editor_entity_create_menu_t::get_rows().size)},
			{.text = "Debug", .rows = DEBUG_ROWS, .row_count = static_cast<u16>(sizeof(DEBUG_ROWS) / sizeof(DEBUG_ROWS[0]))},
			{.text = "Help", .rows = HELP_ROWS, .row_count = static_cast<u16>(sizeof(HELP_ROWS) / sizeof(HELP_ROWS[0]))},
		};

		void draw_top_row_strikes(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			ui::ui_context_t&		ui	  = *static_cast<ui::ui_context_t*>(user_data);
			const editor_theme_t&	theme = editor_theme_t::get();
			const ui::layout_out_t& out	  = ui.get_tree().out(id);

			ui::ui_render_state_t state = {};
			state.pipeline				= paint.get_pipelines().default_pipeline;
			ui::vg_convex_paint_t p		= {};
			p.fill_color_b				= theme.color_accent0;
			p.fill_color_a				= theme.color_accent0_dim;
			p.gradient					= ui::vg_gradient_e::vertical;
			p.aa_thickness				= theme.aa_thickness;

			canvas.push_clip({out.pos.x, out.pos.y, out.size.x, out.size.y}, ui::clip_mode_e::scissor_rect);

			const f32 width = out.size.x * 0.25f;
			const f32 lean	= 0.35f;

			{
				const f32 x_start = out.pos.x;
				const f32 y_start = out.pos.y + out.size.y * 0.5f;
				const f32 y_end	  = out.pos.y + out.size.y;
				editor_custom_draws_t::add_leaned_convex_rect(canvas, {x_start, y_start}, {width, y_end - y_start}, lean, p, state, ui.get_tree().draw_order(id));
			}

			{
				const f32 x_start = out.pos.x + width + width * 0.3f;
				const f32 y_start = out.pos.y;
				const f32 y_end	  = out.pos.y + out.size.y;
				editor_custom_draws_t::add_leaned_convex_rect(canvas, {x_start, y_start}, {width, y_end - y_start}, lean, p, state, ui.get_tree().draw_order(id));
			}

			canvas.pop_clip(ui::clip_mode_e::scissor_rect);
		}

		void on_minimize_window(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void*)
		{
			if (btn != ui::mouse_button_e::left)
				return;

			process_t::minimize_window(editor_surface_controller_t::get().get_main_surface().runtime->window_handle);
		}

		void on_maximize_window(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void*)
		{
			if (btn != ui::mouse_button_e::left)
				return;

			process_t::toggle_maximize_window(editor_surface_controller_t::get().get_main_surface().runtime->window_handle);
		}

		void on_close_window(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void*)
		{
			if (btn != ui::mouse_button_e::left)
				return;

			editor_surface_controller_t::get().get_main_surface().runtime->set_flag(window_runtime_flags_e::close_requested);
		}

		void on_file_menu_command(u16 command, void* user_data)
		{
			if (static_cast<editor_primary_base_t*>(user_data)->execute_panel_menu_command(command))
				return;

			const editor_world_handle_t world = editor_world_controller_t::get().get_main_world_handle();

			if (editor_entity_create_menu_t::execute(command, world))
				return;

			switch (static_cast<editor_file_menu_commands_e>(command))
			{
			case editor_file_menu_commands_e::view_align_camera:
				if (!world.is_null())
					editor_world_controller_t::get().get_editor_world(world)->align_camera_to_selection();

				break;
			case editor_file_menu_commands_e::view_align_selection:
				if (!world.is_null())
					editor_commands_world_view_t::snap_selection_to_camera(world);

				break;
			case editor_file_menu_commands_e::world_new:
				editor_world_controller_t::get().load_main_world(NULL_SID, true);
				break;
			case editor_file_menu_commands_e::world_save:
				editor_world_controller_t::get().save_main_world();
				break;
			case editor_file_menu_commands_e::project_switch:
				static_cast<editor_primary_base_t*>(user_data)->show_project_switcher();
				break;
			case editor_file_menu_commands_e::project_settings:
				editor_surface_controller_t::get().show_panel(EDITOR_PANEL_TYPE_PROJECT_SETTINGS);
				break;
			case editor_file_menu_commands_e::project_cook:
				editor_project_cooker_t::get().request_cook();
				break;
			case editor_file_menu_commands_e::project_open_plugin:
				editor_plugin_manager_t::get().open_project();
				break;
			case editor_file_menu_commands_e::project_recompile_plugin:
				editor_plugin_manager_t::get().compile_project();
				break;
			case editor_file_menu_commands_e::project_reload_plugin:
				editor_plugin_manager_t::get().reload_project();
				break;
			case editor_file_menu_commands_e::file_exit:
				editor_surface_controller_t::get().get_main_surface().runtime->set_flag(window_runtime_flags_e::close_requested);
				break;
			case editor_file_menu_commands_e::debug_toggle_bounds:
				editor_app_t::get().set_debug_mode(!editor_app_t::get().is_debug_mode_enabled());
				break;
			case editor_file_menu_commands_e::layout_apply_default:
				editor_surface_controller_t::get().apply_default_layout();
				break;
			case editor_file_menu_commands_e::help_about:
				static_cast<editor_primary_base_t*>(user_data)->show_about();
				break;
			case editor_file_menu_commands_e::help_github:
				process_t::open_url("https://github.com/inanevin/stakeforge");
				break;
			case editor_file_menu_commands_e::help_website:
				process_t::open_url("https://www.inanevin.com");
				break;
			default:
				break;
			}
		}
	}

	void editor_primary_base_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, window_runtime_t& runtime)
	{
		_ui													 = &ui;
		const editor_theme_t& theme							 = editor_theme_t::get();
		ui::layout_tree_t&	  tree							 = ui.get_tree();
		ui::paint_layer_t&	  paint							 = ui.get_paint();
		const f32			  item_height					 = theme.item_height;
		const vec4f_t		  color_divider_dark_transparent = {theme.color_divider_dark.x, theme.color_divider_dark.y, theme.color_divider_dark.z, 0.0f};
		ui::widget_id_t		  top_section					 = NULL_WIDGET;
		ui::widget_id_t		  top_row_left					 = NULL_WIDGET;
		ui::widget_id_t		  top_row_strikes				 = NULL_WIDGET;
		ui::widget_id_t		  top_row_mid					 = NULL_WIDGET;
		ui::widget_id_t		  top_mid_file					 = NULL_WIDGET;
		ui::widget_id_t		  top_mid_divider				 = NULL_WIDGET;
		ui::widget_id_t		  top_mid_util					 = NULL_WIDGET;
		ui::widget_id_t		  top_row_right					 = NULL_WIDGET;
		ui::widget_id_t		  top_row_right_buttons			 = NULL_WIDGET;
		ui::widget_id_t		  window_minimize				 = NULL_WIDGET;
		ui::widget_id_t		  window_maximize				 = NULL_WIDGET;
		ui::widget_id_t		  window_close					 = NULL_WIDGET;
		ui::widget_id_t		  label_wrap					 = NULL_WIDGET;
		ui::widget_id_t		  title_group					 = NULL_WIDGET;
		ui::widget_id_t		  title_label					 = NULL_WIDGET;
		ui::widget_id_t		  version_label					 = NULL_WIDGET;
		ui::widget_id_t		  build_label					 = NULL_WIDGET;
		ui::widget_id_t		  bottom_section				 = NULL_WIDGET;
		ui.set_debug_font(theme.font_default);

		// base
		{
			_base = ui.allocate_widget();
			ui.set_widget_debug_name(_base, "base");
			tree.attach(parent, _base);

			ui::layout_in_t& in = tree.in(_base);
			in.size_mode_x		= ui::axis_mode_e::parent_relative;
			in.size_mode_y		= ui::axis_mode_e::parent_relative;
			in.size_value		= {1.0f, 1.0f};
			in.flow				= ui::flow_e::column;
			in.child_spacing	= 0.0f;
			in.child_margins	= {0.0f, 0.0f, 0.0f, 0.0f};
		}

		// top
		{
			top_section = ui.allocate_widget();
			ui.set_widget_debug_name(top_section, "top_section");
			tree.attach(_base, top_section);

			ui::layout_in_t& in = tree.in(top_section);
			in.size_mode_x		= ui::axis_mode_e::parent_relative;
			in.size_mode_y		= ui::axis_mode_e::fixed;
			in.size_value		= {1.0f, item_height * 3.0f};
			in.flow				= ui::flow_e::row;
			in.child_spacing	= 0.0f;
			in.child_margins	= {0.0f, 0.0f, 0.0f, 0.0f};

			ui::vg_rect_paint_t rect = {};
			rect.fill_color_a		 = theme.color_frame;
			rect.fill_color_b		 = theme.color_frame_light;
			rect.gradient			 = ui::vg_gradient_e::horizontal;
			paint.set_rect(top_section, rect);
		}

		// top-left title
		{
			top_row_left  = ui.allocate_widget();
			_top_row_left = top_row_left;
			ui.set_widget_debug_name(top_row_left, "top_row_left");
			tree.attach(top_section, top_row_left);

			ui::layout_in_t& in = tree.in(top_row_left);
			in.size_mode_x		= ui::axis_mode_e::sum_children;
			in.size_mode_y		= ui::axis_mode_e::parent_relative;
			in.size_value		= {0.0f, 1.0f};
			in.flow				= ui::flow_e::row;
			in.child_spacing	= 0.0f;
			in.child_margins	= {0.0f, theme.margin_horizontal * 2, 0.0f, theme.margin_horizontal * 2};

			title_group = ui.allocate_widget();
			ui.set_widget_debug_name(title_group, "title_group");
			tree.attach(top_row_left, title_group);

			ui::layout_in_t& group_in = tree.in(title_group);
			group_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			group_in.pos_value.y	  = 0.5f;
			group_in.anchor_y		  = ui::anchor_e::center;
			group_in.size_mode_x	  = ui::axis_mode_e::max_children;
			group_in.size_mode_y	  = ui::axis_mode_e::sum_children;
			group_in.flow			  = ui::flow_e::column;
			group_in.child_spacing	  = theme.item_spacing * 0.5f;
			group_in.child_margins	  = {0.0f, 0.0f, 0.0f, 0.0f};

			title_label = ui.allocate_widget();
			tree.attach(title_group, title_label);
			ui.set_widget_debug_name(title_label, "title_label");

			ui.set_widget_text(title_label, "stakeforge");
			ui::ui_render_state_t title_state = {};
			title_state.pipeline			  = theme.shader_glitch_text;
			paint.set_text(title_label, ui.widget_text(title_label), ui.widget_text_len(title_label), {.font = theme.font_sfg, .color = theme.color_text0, .point_size = 20.0f, .spacing = 0, .raster_mode = ui::glyph_raster_mode_e::lcd}, title_state);

			version_label = ui.allocate_widget();
			ui.set_widget_debug_name(version_label, "version_label");
			tree.attach(title_group, version_label);

			ui.set_widget_text(version_label, SFG_EDITOR_VERSION_TEXT);
			paint.set_text(
				version_label, ui.widget_text(version_label), ui.widget_text_len(version_label), {.font = theme.font_sfg, .color = theme.color_text1, .point_size = 10.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

			build_label = ui.allocate_widget();
			ui.set_widget_debug_name(build_label, "build_label");
			tree.attach(title_group, build_label);

			ui.set_widget_text(build_label, SFG_EDITOR_BUILD_TEXT);
			paint.set_text(
				build_label, ui.widget_text(build_label), ui.widget_text_len(build_label), {.font = theme.font_sfg, .color = theme.color_text2, .point_size = 10.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		// top-left strikes
		{
			top_row_strikes	 = ui.allocate_widget();
			_top_row_strikes = top_row_strikes;
			ui.set_widget_debug_name(top_row_strikes, "top_row_strikes");
			tree.attach(top_section, top_row_strikes);

			ui::layout_in_t& in = tree.in(top_row_strikes);
			in.size_mode_x		= ui::axis_mode_e::fixed;
			in.size_mode_y		= ui::axis_mode_e::parent_relative;
			in.size_value		= {item_height * 3.0f, 1.0f};

			paint.set_custom(top_row_strikes, draw_top_row_strikes, &ui);
		}

		// top-mid
		{
			top_row_mid = ui.allocate_widget();
			ui.set_widget_debug_name(top_row_mid, "top_row_mid");
			tree.attach(top_section, top_row_mid);

			ui::layout_in_t& in = tree.in(top_row_mid);
			in.size_mode_x		= ui::axis_mode_e::fill;
			in.size_mode_y		= ui::axis_mode_e::parent_relative;
			in.size_value		= {1.0f, 1.0f};
			in.flow				= ui::flow_e::column;
			in.child_spacing	= 0.0f;
			in.child_margins	= {0.0f, 0.0f, 0.0f, 0.0f};

			top_mid_file  = ui.allocate_widget();
			_top_mid_file = top_mid_file;
			ui.set_widget_debug_name(top_mid_file, "top_mid_file");
			tree.attach(top_row_mid, top_mid_file);

			ui::layout_in_t& file_in = tree.in(top_mid_file);
			file_in.size_mode_x		 = ui::axis_mode_e::fill;
			file_in.size_mode_y		 = ui::axis_mode_e::fixed;
			file_in.size_value		 = {1.0f, theme.item_height};

			editor_file_menu_style_t file_menu_style = {};
			file_menu_style.frame_color				 = {0, 0, 0, 0};
			file_menu_style.hover_color				 = theme.color_light;
			file_menu_style.press_color				 = theme.color_panel;
			file_menu_style.selected_color			 = theme.color_panel;
			file_menu_style.dropdown_color			 = theme.color_frame_light;
			file_menu_style.text_color				 = theme.color_text0;
			file_menu_style.shortcut_color			 = theme.color_text2;
			file_menu_style.title_color				 = theme.color_text1;
			file_menu_style.title_line_color		 = theme.color_text2;
			file_menu_style.icon_color				 = theme.color_text0;
			file_menu_style.button_width			 = theme.item_height * 2.5f;
			file_menu_style.row_height				 = theme.item_height;
			file_menu_style.text_size				 = theme.text_default_px_size;
			file_menu_style.shortcut_size			 = theme.text_small_title_px_size;
			file_menu_style.title_size				 = theme.text_med_title_px_size;
			file_menu_style.title_line_thickness	 = theme.divider_thickness;
			file_menu_style.icon_size				 = theme.icon_default_px_size;
			file_menu_style.padding_x				 = theme.indent_horizontal;
			file_menu_style.padding_y				 = theme.item_spacing;
			file_menu_style.shortcut_gap			 = theme.item_height * 1.75f;
			file_menu_style.title_gap				 = theme.indent_horizontal;
			for (u32 i = 0; i < FILE_MENU_TOP_COUNT; ++i)
				_file_menu_items[i] = FILE_MENU_ITEMS[i];

			_view_menu_revision = 0;
			rebuild_view_menu();

			_file_menu.init(ui, top_mid_file, _file_menu_items, static_cast<u16>(FILE_MENU_TOP_COUNT), file_menu_style, on_file_menu_command, this);
			_file_menu.set_before_open_callback(on_before_open_file_menu, this);

			top_mid_divider = editor_dividers_t::add_divider_hor(ui, top_row_mid, theme.divider_thickness, theme.color_text2, theme.color_panel_light, ui::vg_gradient_e::horizontal);
			ui.set_widget_debug_name(top_mid_divider, "top_mid_divider");

			top_mid_util  = ui.allocate_widget();
			_top_mid_util = top_mid_util;
			ui.set_widget_debug_name(top_mid_util, "top_mid_util");
			tree.attach(top_row_mid, top_mid_util);

			ui::layout_in_t& util_in = tree.in(top_mid_util);
			util_in.size_mode_x		 = ui::axis_mode_e::fill;
			util_in.size_mode_y		 = ui::axis_mode_e::fill;
			util_in.size_value		 = {1.0f, 1.0f};

			_main_toolbar.init(ui, top_mid_util);
		}

		// top-right
		{
			top_row_right = ui.allocate_widget();
			ui.set_widget_debug_name(top_row_right, "top_row_right");
			tree.attach(top_section, top_row_right);

			ui::layout_in_t& in = tree.in(top_row_right);
			in.size_mode_x		= ui::axis_mode_e::fixed;
			in.size_mode_y		= ui::axis_mode_e::parent_relative;
			in.size_value		= {theme.item_height * 6, 1.0f};
			in.flow				= ui::flow_e::column;
			in.child_spacing	= theme.item_spacing;
			in.child_margins	= {0.0f, 0.0f, 0.0f, 0.0f};

			top_row_right_buttons = ui.allocate_widget();
			ui.set_widget_debug_name(top_row_right_buttons, "top_row_right_buttons");
			tree.attach(top_row_right, top_row_right_buttons);

			ui::layout_in_t& buttons_in = tree.in(top_row_right_buttons);
			buttons_in.pos_mode_y		= ui::pos_mode_e::flow;
			buttons_in.pos_value.y		= 0.0f;
			buttons_in.anchor_y			= ui::anchor_e::start;
			buttons_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			buttons_in.size_mode_y		= ui::axis_mode_e::fixed;
			buttons_in.size_value		= {1.0f, theme.item_height};
			buttons_in.flow				= ui::flow_e::row;
			buttons_in.child_spacing	= 0.0f;
			buttons_in.child_margins	= {0.0f, 0.0f, 0.0f, 0.0f};

			const editor_window_buttons_t window_buttons = editor_misc_widgets_t::add_window_buttons(ui, top_row_right_buttons, theme.color_frame, theme.color_accent_err, theme.color_light, theme.color_panel, theme.color_text0, theme.icon_default_px_size);
			window_minimize								 = window_buttons.minimize_frame;
			window_maximize								 = window_buttons.maximize_frame;
			window_close								 = window_buttons.close_frame;

			ui::listener_bundle_t listener = {};
			listener.user_data			   = this;
			listener.on_click			   = on_minimize_window;
			ui.get_input().set_listener(window_minimize, listener);
			listener.on_click = on_maximize_window;
			ui.get_input().set_listener(window_maximize, listener);
			listener.on_click = on_close_window;
			ui.get_input().set_listener(window_close, listener);

			label_wrap	= ui.allocate_widget();
			_label_wrap = label_wrap;
			ui.set_widget_debug_name(label_wrap, "label_wrap");
			tree.attach(top_row_right, label_wrap);

			ui::layout_in_t& label_wrap_in = tree.in(label_wrap);
			label_wrap_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
			label_wrap_in.pos_mode_y	   = ui::pos_mode_e::flow;
			label_wrap_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
			label_wrap_in.size_mode_y	   = ui::axis_mode_e::fill;
			label_wrap_in.size_value.x	   = 1.0f;

			_project_label = ui.allocate_widget();
			ui.set_widget_debug_name(_project_label, "project_label");
			tree.attach(label_wrap, _project_label);

			ui::layout_in_t& project_in = tree.in(_project_label);
			project_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			project_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			project_in.pos_value		= {0.5f, 0.5f};
			project_in.anchor_x			= ui::anchor_e::center;
			project_in.anchor_y			= ui::anchor_e::center;

			ui.set_widget_text(_project_label, "");
			paint.set_text(_project_label,
						   ui.widget_text(_project_label),
						   ui.widget_text_len(_project_label),
						   {.font = theme.font_sfg, .color = theme.color_text1, .point_size = theme.text_med_title_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		editor_dividers_t::add_divider_hor(ui, _base, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		dock_widget_config_t dock_config = {};
		dock_config.runtime				 = &runtime;
		_dock_widget.init(ui, _base, dock_config);
		ui::layout_in_t& dock_in = tree.in(_dock_widget.get_root());
		dock_in.size_mode_y		 = ui::axis_mode_e::fill;

		editor_dividers_t::add_divider_hor(ui, _base, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		// bottom
		{
			bottom_section = ui.allocate_widget();
			ui.set_widget_debug_name(bottom_section, "bottom_section");
			tree.attach(_base, bottom_section);

			ui::layout_in_t& in = tree.in(bottom_section);
			in.size_mode_x		= ui::axis_mode_e::parent_relative;
			in.size_mode_y		= ui::axis_mode_e::fixed;
			in.size_value		= {1.0f, item_height};
			in.flow				= ui::flow_e::row;
			in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

			ui::vg_rect_paint_t rect = {};
			rect.fill_color_a		 = theme.color_frame_light;
			rect.fill_color_b		 = theme.color_frame_light;
			paint.set_rect(bottom_section, rect);
			ui.set_pre_layout_tick(bottom_section, on_bottom_section_tick, this);

			ui::widget_id_t bottom_spacer = ui.allocate_widget();
			ui.set_widget_debug_name(bottom_spacer, "bottom_spacer");
			tree.attach(bottom_section, bottom_spacer);

			ui::layout_in_t& spacer_in = tree.in(bottom_spacer);
			spacer_in.size_mode_x	   = ui::axis_mode_e::fill;
			spacer_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
			spacer_in.size_value	   = {1.0f, 1.0f};

			_mcp_button = ui.allocate_widget();
			ui.set_widget_debug_name(_mcp_button, "bottom_mcp_status");
			tree.attach(bottom_section, _mcp_button);

			ui::layout_in_t& mcp_in = tree.in(_mcp_button);
			mcp_in.size_mode_x		= ui::axis_mode_e::sum_children;
			mcp_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			mcp_in.size_value		= {0.0f, 1.0f};
			mcp_in.flow				= ui::flow_e::row;
			mcp_in.child_spacing	= 5.0f;
			mcp_in.child_margins	= {0.0f, 6.0f, 0.0f, 6.0f};

			ui::vg_rect_paint_t mcp_bg = {};
			mcp_bg.fill_color_a		   = vec4f_t::zero;
			mcp_bg.fill_color_b		   = vec4f_t::zero;
			mcp_bg.rounding			   = theme.item_rounding;
			paint.set_rect(_mcp_button, mcp_bg);

			ui::listener_bundle_t mcp_listener = {};
			mcp_listener.user_data			   = this;
			mcp_listener.on_click			   = on_mcp_button_click;
			mcp_listener.on_hover_enter		   = on_mcp_button_hover_enter;
			mcp_listener.on_hover_exit		   = on_mcp_button_hover_exit;
			ui.get_input().set_listener(_mcp_button, mcp_listener);

			_mcp_dot = ui.allocate_widget();
			ui.set_widget_debug_name(_mcp_dot, "bottom_mcp_dot");
			tree.attach(_mcp_button, _mcp_dot);

			ui::layout_in_t& dot_in = tree.in(_mcp_dot);
			dot_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			dot_in.pos_value.y		= 0.5f;
			dot_in.anchor_y			= ui::anchor_e::center;
			dot_in.size_mode_x		= ui::axis_mode_e::fixed;
			dot_in.size_mode_y		= ui::axis_mode_e::fixed;
			dot_in.size_value		= {7.0f, 7.0f};

			_mcp_label = ui.allocate_widget();
			ui.set_widget_debug_name(_mcp_label, "bottom_mcp_label");
			tree.attach(_mcp_button, _mcp_label);

			ui::layout_in_t& label_in = tree.in(_mcp_label);
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;

			_mcp_hovered			= false;
			_mcp_displayed_requests = UINT64_MAX;
			update_mcp_status_indicator(true);
		}
	}

	void editor_primary_base_t::uninit()
	{
		_about.close();
		close_project_switcher();

		if (_ui != nullptr && _mcp_button != NULL_WIDGET)
		{
			if (editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(*_ui))
				tooltips->clear_tooltip(_mcp_button);
		}

		_dock_widget.uninit();
		_main_toolbar.uninit();
		_file_menu.uninit();

		_ui->deallocate_widget(_base);

		_view_rows.clear();
		_view_dropdown_rows.clear();
		_view_row_labels.clear();
		_menu_panel_commands.clear();
		_view_menu_revision = 0;
		_ui					= nullptr;
		_base				= NULL_WIDGET;
		_project_label		= NULL_WIDGET;
		_top_row_left		= NULL_WIDGET;
		_top_row_strikes	= NULL_WIDGET;
		_top_mid_file		= NULL_WIDGET;
		_top_mid_util		= NULL_WIDGET;
		_label_wrap			= NULL_WIDGET;
		_mcp_button			= NULL_WIDGET;
		_mcp_dot			= NULL_WIDGET;
		_mcp_label			= NULL_WIDGET;
		_mcp_tooltip_text.resize(0);
		_mcp_displayed_requests = UINT64_MAX;
		_mcp_hovered			= false;
		_mcp_displayed_on		= false;
		_mcp_displayed_active	= false;
	}

	void editor_primary_base_t::on_bottom_section_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		(void)dt_seconds;
		const editor_theme_t& theme	  = editor_theme_t::get();
		const bool			  playing = editor_world_controller_t::get().get_play_session().is_playing();
		const vec4f_t		  color	  = playing ? theme.color_accent2_dark : theme.color_frame_light;

		ui.get_paint().set_rect(id, {.fill_color_a = color, .fill_color_b = color});

		if (user_data != nullptr)
			static_cast<editor_primary_base_t*>(user_data)->update_mcp_status_indicator(false);
	}

	void editor_primary_base_t::on_mcp_button_click(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left || user_data == nullptr)
			return;

		editor_mcp_server_t& mcp = editor_app_t::get().get_mcp_server();

		if (mcp.is_running())
			mcp.uninit();
		else
			mcp.init();

		static_cast<editor_primary_base_t*>(user_data)->update_mcp_status_indicator(true);
	}

	void editor_primary_base_t::on_mcp_button_hover_enter(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, const vec2f_t&, void* user_data)
	{
		if (user_data == nullptr)
			return;

		editor_primary_base_t& primary = *static_cast<editor_primary_base_t*>(user_data);
		primary._mcp_hovered		   = true;

		const editor_theme_t& theme = editor_theme_t::get();
		ui::vg_rect_paint_t	  bg	= {};
		bg.fill_color_a				= theme.color_panel_light;
		bg.fill_color_b				= theme.color_panel_light;
		bg.rounding					= theme.item_rounding;
		primary._ui->get_paint().set_rect(primary._mcp_button, bg);
	}

	void editor_primary_base_t::on_mcp_button_hover_exit(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, const vec2f_t&, void* user_data)
	{
		if (user_data == nullptr)
			return;

		editor_primary_base_t& primary = *static_cast<editor_primary_base_t*>(user_data);
		primary._mcp_hovered		   = false;

		ui::vg_rect_paint_t bg = {};
		bg.fill_color_a		   = vec4f_t::zero;
		bg.fill_color_b		   = vec4f_t::zero;
		bg.rounding			   = editor_theme_t::get().item_rounding;
		primary._ui->get_paint().set_rect(primary._mcp_button, bg);
	}

	void editor_primary_base_t::update_mcp_status_indicator(bool force)
	{
		if (_ui == nullptr || _mcp_dot == NULL_WIDGET || _mcp_label == NULL_WIDGET)
			return;

		const editor_mcp_server_t& mcp			= editor_app_t::get().get_mcp_server();
		const bool				   running		= mcp.is_running();
		const u64				   requests		= mcp.get_request_count();
		const i64				   last_req_us	= mcp.get_last_request_us();
		const i64				   now_us		= time_t::get_cpu_microseconds();
		const bool				   active_pulse = running && last_req_us > 0 && (now_us - last_req_us) < 1500000ll;

		if (!force && running == _mcp_displayed_on && active_pulse == _mcp_displayed_active && requests == _mcp_displayed_requests)
			return;

		_mcp_displayed_on		= running;
		_mcp_displayed_active	= active_pulse;
		_mcp_displayed_requests = requests;

		const editor_theme_t& theme		= editor_theme_t::get();
		ui::paint_layer_t&	  paint		= _ui->get_paint();
		const vec4f_t		  dot_color = !running ? theme.color_text2 : (active_pulse ? theme.color_accent1 : theme.color_accent_green);

		ui::vg_rect_paint_t dot_rect = {};
		dot_rect.fill_color_a		 = dot_color;
		dot_rect.fill_color_b		 = dot_color;
		dot_rect.rounding			 = 3.5f;
		paint.set_rect(_mcp_dot, dot_rect);

		char label_buf[64] = {};

		if (!running)
			std::snprintf(label_buf, sizeof(label_buf), "MCP: OFF");
		else if (requests > 0)
			std::snprintf(label_buf, sizeof(label_buf), "MCP: ON (%llu)", static_cast<unsigned long long>(requests));
		else
			std::snprintf(label_buf, sizeof(label_buf), "MCP: ON");

		_ui->set_widget_text(_mcp_label, label_buf);

		paint.set_text(_mcp_label,
					   _ui->widget_text(_mcp_label),
					   _ui->widget_text_len(_mcp_label),
					   {
						   .font		= theme.font_default,
						   .color		= running ? theme.color_text0 : theme.color_text2,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		if (running)
		{
			char tip_buf[384] = {};
			std::snprintf(tip_buf, sizeof(tip_buf), "MCP Server: Listening\nPipe: %s\nRequests: %llu\nClick to stop", mcp.get_pipe_name().c_str(), static_cast<unsigned long long>(requests));
			_mcp_tooltip_text = tip_buf;
		}
		else
			_mcp_tooltip_text = "MCP Server: Stopped\nClick to start";

		if (editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(*_ui))
			tooltips->set_tooltip(_mcp_button, {.text = _mcp_tooltip_text.c_str(), .delay = 0.2f, .max_width = 340.0f});
	}

	void editor_primary_base_t::show_about()
	{
		_about.open(*_ui, "Version " SFG_EDITOR_VERSION_TEXT, "Build " SFG_BUILD);
	}

	void editor_primary_base_t::show_project_switcher()
	{
		close_project_switcher();

		const editor_modal_content_desc_t content{
			.init	   = init_project_switcher_content,
			.uninit	   = uninit_project_switcher_content,
			.user_data = this,
			.frameless = true,
		};

		editor_modal_controller_t::find(*_ui)->request_modal({.content = &content});
	}

	void editor_primary_base_t::close_project_switcher()
	{
		if (_project_switcher != nullptr)
			editor_modal_controller_t::find(*_ui)->close_modal();
	}

	void editor_primary_base_t::init_project_switcher_content(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		constexpr vec2f_t	   MODAL_SIZE = {780.0f, 520.0f};
		editor_primary_base_t& primary	  = *static_cast<editor_primary_base_t*>(user_data);

		primary._project_switcher = new editor_widget_project_creator_t();

		primary._project_switcher->init(ui,
										parent,
										{
											.on_project_selected = on_project_switcher_selected,
											.on_cancel			 = on_project_switcher_cancel,
											.user_data			 = &primary,
											.fixed_size			 = MODAL_SIZE,
										});
	}

	void editor_primary_base_t::uninit_project_switcher_content(void* user_data)
	{
		editor_primary_base_t& primary = *static_cast<editor_primary_base_t*>(user_data);

		if (primary._project_switcher != nullptr)
		{
			primary._project_switcher->uninit();
			delete primary._project_switcher;
			primary._project_switcher = nullptr;
		}
	}

	void editor_primary_base_t::on_project_switcher_selected(const char* path, void* user_data)
	{
		const string_t target_path = path != nullptr ? path : "";

		static_cast<editor_primary_base_t*>(user_data)->close_project_switcher();
		editor_app_t::get().request_switch_project(target_path.c_str());
	}

	void editor_primary_base_t::on_project_switcher_cancel(void* user_data)
	{
		static_cast<editor_primary_base_t*>(user_data)->close_project_switcher();
	}

	void editor_primary_base_t::set_current_project_name(const char* name)
	{
		_ui->set_widget_text(_project_label, name);
	}

	bool editor_primary_base_t::is_window_drag_region(const vec2i16_t& pos) const
	{
		const vec2f_t p = {static_cast<f32>(pos.x), static_cast<f32>(pos.y)};

		const vec4f_t left = _ui->get_tree().bounds(_top_row_left);
		if (p.x >= left.x && p.x <= left.x + left.z && p.y >= left.y && p.y <= left.y + left.w)
			return true;

		const vec4f_t strikes = _ui->get_tree().bounds(_top_row_strikes);
		if (p.x >= strikes.x && p.x <= strikes.x + strikes.z && p.y >= strikes.y && p.y <= strikes.y + strikes.w)
			return true;

		const vec4f_t file_row	= _ui->get_tree().bounds(_top_mid_file);
		const vec4f_t file_menu = _ui->get_tree().bounds(_file_menu.get_root());
		if (p.x >= file_row.x && p.x <= file_row.x + file_row.z && p.y >= file_row.y && p.y <= file_row.y + file_row.w)
			return p.x > file_menu.x + file_menu.z;

		const vec4f_t util = _ui->get_tree().bounds(_top_mid_util);
		if (p.x >= util.x && p.x <= util.x + util.z && p.y >= util.y && p.y <= util.y + util.w)
			return _main_toolbar.is_window_drag_region(p);

		const vec4f_t label = _ui->get_tree().bounds(_label_wrap);
		return p.x >= label.x && p.x <= label.x + label.z && p.y >= label.y && p.y <= label.y + label.w;
	}

	bool editor_primary_base_t::execute_panel_menu_command(u16 command)
	{
		if (command < PANEL_MENU_COMMAND_BASE)
			return false;

		const u32 index = static_cast<u32>(command - PANEL_MENU_COMMAND_BASE);

		if (index >= _menu_panel_commands.size())
			return false;

		const sid_t						 type_id = _menu_panel_commands[index];
		const editor_panel_descriptor_t* desc	 = editor_panel_registry_t::get().find_descriptor(type_id);

		if (desc == nullptr)
			return true;

		if (desc->on_menu_click != nullptr)
			desc->on_menu_click(type_id, desc->user_data);
		else
			editor_surface_controller_t::get().show_panel(type_id);

		return true;
	}

	void editor_primary_base_t::on_before_open_file_menu(u32 index, void* user_data)
	{
		if (index != FILE_MENU_VIEW_INDEX)
			return;

		editor_primary_base_t& primary = *static_cast<editor_primary_base_t*>(user_data);

		if (primary._view_menu_revision != editor_panel_registry_t::get().get_revision())
			primary.rebuild_view_menu();
	}

	void editor_primary_base_t::rebuild_view_menu()
	{
		struct category_group_t
		{
			const char*										 name	   = nullptr;
			frame_vector_t<const editor_panel_descriptor_t*> items	   = {};
			size_t											 label_idx = 0;
			size_t											 offset	   = 0;
		};

		const editor_panel_registry_t&					 registry = editor_panel_registry_t::get();
		frame_vector_t<const editor_panel_descriptor_t*> visible  = {};
		visible.reserve(registry.get_order().size());

		for (sid_t type_id : registry.get_order())
		{
			const editor_panel_descriptor_t* desc = registry.find_descriptor(type_id);

			if (desc != nullptr && desc->menu_placement != editor_panel_menu_placement_e::none)
				visible.push_back(desc);
		}

		std::stable_sort(visible.begin(), visible.end(), [](const editor_panel_descriptor_t* a, const editor_panel_descriptor_t* b) { return a->menu_order < b->menu_order; });

		frame_vector_t<const editor_panel_descriptor_t*> raw_items	= {};
		frame_vector_t<category_group_t>				 categories = {};
		raw_items.reserve(visible.size());
		categories.reserve(visible.size());
		size_t dd_count = 0;

		for (const editor_panel_descriptor_t* desc : visible)
		{
			if (desc->menu_placement == editor_panel_menu_placement_e::raw)
			{
				raw_items.push_back(desc);
				continue;
			}

			auto cat_it = std::find_if(categories.begin(), categories.end(), [desc](const category_group_t& group) { return std::strcmp(group.name, desc->menu_category) == 0; });

			if (cat_it == categories.end())
			{
				categories.push_back({.name = desc->menu_category});
				cat_it = categories.end() - 1;
			}

			cat_it->items.push_back(desc);
			++dd_count;
		}

		_view_rows.resize(0);
		_view_dropdown_rows.resize(0);
		_view_row_labels.resize(0);
		_menu_panel_commands.resize(0);

		const size_t total_labels = raw_items.size() + categories.size() + dd_count;
		_view_row_labels.reserve(total_labels);
		_view_dropdown_rows.reserve(dd_count);
		_menu_panel_commands.reserve(raw_items.size() + dd_count);

		// build labels first so pointer addresses remain stable
		const size_t raw_label_base = _view_row_labels.size();

		for (const editor_panel_descriptor_t* desc : raw_items)
			_view_row_labels.push_back(desc->display_name);

		for (category_group_t& cat : categories)
		{
			cat.label_idx = _view_row_labels.size();
			_view_row_labels.push_back(cat.name);
		}

		for (category_group_t& cat : categories)
		{
			cat.offset = _view_dropdown_rows.size();

			for (const editor_panel_descriptor_t* desc : cat.items)
			{
				const size_t label_idx = _view_row_labels.size();
				_view_row_labels.push_back(desc->display_name);

				const u16 cmd = static_cast<u16>(PANEL_MENU_COMMAND_BASE + _menu_panel_commands.size());
				_menu_panel_commands.push_back(desc->type_id);
				_view_dropdown_rows.push_back({.text = _view_row_labels[label_idx].c_str(), .command = cmd});
			}
		}

		_view_rows.push_back({.text = "Panels", .kind = editor_action_menu_row_kind_e::title});

		for (size_t i = 0; i < raw_items.size(); ++i)
		{
			const u16 cmd = static_cast<u16>(PANEL_MENU_COMMAND_BASE + _menu_panel_commands.size());
			_menu_panel_commands.push_back(raw_items[i]->type_id);
			_view_rows.push_back({.text = _view_row_labels[raw_label_base + i].c_str(), .command = cmd});
		}

		for (const category_group_t& cat : categories)
		{
			_view_rows.push_back({
				.text		 = _view_row_labels[cat.label_idx].c_str(),
				.children	 = _view_dropdown_rows.data() + cat.offset,
				.child_count = static_cast<u16>(cat.items.size()),
			});
		}

		for (const editor_action_menu_row_desc_t& row : VIEW_EDITOR_ROWS)
			_view_rows.push_back(row);

		_file_menu_items[FILE_MENU_VIEW_INDEX].rows		 = _view_rows.data();
		_file_menu_items[FILE_MENU_VIEW_INDEX].row_count = static_cast<u16>(_view_rows.size());
		_view_menu_revision								 = registry.get_revision();
	}

}
