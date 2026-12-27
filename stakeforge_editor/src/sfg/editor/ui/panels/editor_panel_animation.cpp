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
#include "editor/ui/panels/editor_panel_animation.hpp"
#include "editor/assets/editor_asset_builtin_types.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_command_animation_events.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_util.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_init_config.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	panel_animation_data_reflection_t g_reflect_panel_animation_data = {};

#define ANIMATION_VIEWER_EVENT_GRANULARITY 0.01f
#define ANIMATION_VIEWER_EVENT_SIZE		   6.0f
#define ANIMATION_VIEWER_ADD_EVENT		   1
#define ANIMATION_VIEWER_DUPLICATE_EVENT   2
#define ANIMATION_VIEWER_DELETE_EVENT	   3

#define ANIMATION_VIEWER_PANE_SPLIT_MIN				 0.45f
#define ANIMATION_VIEWER_PANE_SPLIT_MAX				 0.85f
#define ANIMATION_VIEWER_LEFT_PANE_SPLIT_MIN		 0.35f
#define ANIMATION_VIEWER_LEFT_PANE_SPLIT_MAX		 0.85f
#define ANIMATION_VIEWER_LEFT_PANE_BOTTOM_SPLIT_MIN	 0.1f
#define ANIMATION_VIEWER_LEFT_PANE_BOTTOM_SPLIT_MAX	 0.9f
#define ANIMATION_VIEWER_SPLIT_BORDER_THICKNESS_MULT 2.0f
#define ANIMATION_VIEWER_TIMELINE_FRAME_RATE		 30.0f
#define ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME	 12.0f
#define ANIMATION_VIEWER_TIMELINE_PADDING			 16.0f
#define ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL	 5
#define ANIMATION_VIEWER_TIMELINE_MINOR_TICK_HEIGHT	 4.0f
#define ANIMATION_VIEWER_TIMELINE_MAJOR_TICK_HEIGHT	 8.0f
#define ANIMATION_VIEWER_TIMELINE_KEY_SIZE			 4.0f
#define ANIMATION_VIEWER_TIMELINE_CURSOR_WIDTH		 1.0f
#define ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_WIDTH	 24.0f
#define ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_HEIGHT 16.0f
#define ANIMATION_VIEWER_TIMELINE_CURSOR_TIP_HEIGHT	 5.0f
#define ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_MARGIN 2.0f

	struct editor_panel_animation_t::event_item_t
	{
		editor_widget_reflection_t reflection = {};
		editor_widget_fold_t	   fold		  = {};
		animation_event_def_t	   data		  = {};
		editor_panel_animation_t*  owner	  = nullptr;
		u32						   index	  = 0;
	};

	editor_panel_animation_t::editor_panel_animation_t()
	{
		set_type(EDITOR_PANEL_TYPE_ANIMATION);
		refresh_title();
		set_icon(ICON_ANIMATION);
	}

	editor_panel_animation_t::~editor_panel_animation_t() = default;

	void editor_panel_animation_t::serialize(nlohmann::json& j) const
	{
		j							= nlohmann::json::object();
		j["animation_guid"]			= _animation_guid;
		j["asset_name"]				= _asset_name;
		j["pane_split"]				= _pane_split;
		j["left_pane_split"]		= _left_pane_split;
		j["left_pane_bottom_split"] = _left_pane_bottom_split;
	}

	void editor_panel_animation_t::deserialize(const nlohmann::json& j)
	{
		_animation_guid = j.value<sid_t>("animation_guid", NULL_SID);
		set_sub_item_id(_animation_guid);
		_asset_name				= j.value<string_t>("asset_name", {});
		_pane_split				= math::clamp(j.value<f32>("pane_split", _pane_split), ANIMATION_VIEWER_PANE_SPLIT_MIN, ANIMATION_VIEWER_PANE_SPLIT_MAX);
		_left_pane_split		= math::clamp(j.value<f32>("left_pane_split", _left_pane_split), ANIMATION_VIEWER_LEFT_PANE_SPLIT_MIN, ANIMATION_VIEWER_LEFT_PANE_SPLIT_MAX);
		_left_pane_bottom_split = math::clamp(j.value<f32>("left_pane_bottom_split", _left_pane_bottom_split), ANIMATION_VIEWER_LEFT_PANE_BOTTOM_SPLIT_MIN, ANIMATION_VIEWER_LEFT_PANE_BOTTOM_SPLIT_MAX);
		refresh_title(_asset_name.c_str(), "A: ");
	}

	void editor_panel_animation_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::row;
		root_in.child_spacing	 = 0.0f;

		_left_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane, "animation_viewer_left_pane");
		tree.attach(_root, _left_pane);

		ui::layout_in_t& left_in = tree.in(_left_pane);
		left_in.flow			 = ui::flow_e::column;
		left_in.child_spacing	 = 0.0f;
		left_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		left_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		left_in.size_value		 = {_pane_split, 1.0f};

		_left_pane_top = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_top, "animation_viewer_left_pane_top");
		tree.attach(_left_pane, _left_pane_top);

		ui::layout_in_t& left_top_in = tree.in(_left_pane_top);
		left_top_in.flow			 = ui::flow_e::none;
		left_top_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		left_top_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		left_top_in.size_value		 = {1.0f, _left_pane_split};

		ui::vg_rect_paint_t left_top_rect = {};
		left_top_rect.fill_color_a		  = theme.color_frame;
		left_top_rect.fill_color_b		  = theme.color_frame;
		paint.set_rect(_left_pane_top, left_top_rect);

		_world_view.init(ui, _left_pane_top);

		const editor_split_border_t::config_t left_pane_split_config{
			.on_drag   = on_left_pane_split_border_drag,
			.user_data = this,
			.direction = editor_split_border_direction_e::vertical,
		};
		_left_pane_split_border.init(ui, _left_pane, left_pane_split_config);

		ui::layout_in_t& left_pane_border_in = tree.in(_left_pane_split_border.get_root());
		left_pane_border_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		left_pane_border_in.size_mode_y		 = ui::axis_mode_e::fixed;
		left_pane_border_in.size_value		 = {1.0f, theme.border_thickness * ANIMATION_VIEWER_SPLIT_BORDER_THICKNESS_MULT};

		_left_pane_bottom = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom, "animation_viewer_left_pane_bottom");
		tree.attach(_left_pane, _left_pane_bottom);

		ui::layout_in_t& left_bottom_in = tree.in(_left_pane_bottom);
		left_bottom_in.flow				= ui::flow_e::row;
		left_bottom_in.child_spacing	= 0.0f;
		left_bottom_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		left_bottom_in.size_mode_y		= ui::axis_mode_e::fill;
		left_bottom_in.size_value		= {1.0f, 1.0f};

		ui::vg_rect_paint_t left_bottom_rect = {};
		left_bottom_rect.fill_color_a		 = theme.color_panel;
		left_bottom_rect.fill_color_b		 = theme.color_panel;
		paint.set_rect(_left_pane_bottom, left_bottom_rect);

		_left_pane_bottom_left = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom_left, "left_pane_bottom_left");
		tree.attach(_left_pane_bottom, _left_pane_bottom_left);

		ui::layout_in_t& bottom_left_in = tree.in(_left_pane_bottom_left);
		bottom_left_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		bottom_left_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		bottom_left_in.size_value		= {_left_pane_bottom_split, 1.0f};
		bottom_left_in.flow				= ui::flow_e::column;
		bottom_left_in.child_spacing	= 0.0f;
		bottom_left_in.child_clip_mode	= ui::clip_mode_e::cpu_rect;

		const f32 header_height = theme.item_area_height + theme.item_height;

		const ui::widget_id_t left_toolbar_wrapper = ui.allocate_widget();
		ui.set_widget_debug_name(left_toolbar_wrapper, "animation_viewer_left_toolbar_wrapper");
		tree.attach(_left_pane_bottom_left, left_toolbar_wrapper);

		ui::layout_in_t& left_toolbar_wrapper_in = tree.in(left_toolbar_wrapper);
		left_toolbar_wrapper_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		left_toolbar_wrapper_in.size_mode_y		 = ui::axis_mode_e::fixed;
		left_toolbar_wrapper_in.size_value		 = {1.0f, header_height};
		left_toolbar_wrapper_in.flow			 = ui::flow_e::column;
		left_toolbar_wrapper_in.child_spacing	 = 0.0f;
		left_toolbar_wrapper_in.child_margins	 = {0.0f, 0.0f, 0.0f, 0.0f};

		_left_pane_bottom_left_toolbar = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom_left_toolbar, "left_pane_bottom_left_toolbar");
		tree.attach(left_toolbar_wrapper, _left_pane_bottom_left_toolbar);

		ui::layout_in_t& bottom_left_toolbar_in = tree.in(_left_pane_bottom_left_toolbar);
		bottom_left_toolbar_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		bottom_left_toolbar_in.size_mode_y		= ui::axis_mode_e::fixed;
		bottom_left_toolbar_in.size_value		= {1.0f, theme.item_area_height - theme.outline_thickness};
		bottom_left_toolbar_in.flow				= ui::flow_e::row;
		bottom_left_toolbar_in.child_spacing	= theme.item_spacing;
		bottom_left_toolbar_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_rect(_left_pane_bottom_left_toolbar, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light});

		_play_button.init(ui,
						  _left_pane_bottom_left_toolbar,
						  {
							  .icon			  = ICON_PLAY,
							  .toggled_icon	  = ICON_PAUSE,
							  .tooltip		  = "Play",
							  .on_clicked	  = on_play_pressed,
							  .user_data	  = this,
							  .size			  = theme.item_height,
							  .icon_size	  = theme.text_small_px_size,
							  .style		  = editor_icon_button_style_e::toolbar_accent,
							  .toggle_enabled = true,
						  });

		_reset_button.init(ui,
						   _left_pane_bottom_left_toolbar,
						   {
							   .icon	   = ICON_RESET,
							   .tooltip	   = "Reset",
							   .on_clicked = on_reset_pressed,
							   .user_data  = this,
							   .size	   = theme.item_height,
							   .icon_size  = theme.text_small_px_size,
							   .style	   = editor_icon_button_style_e::toolbar,
						   });

		_duration_label = ui.allocate_widget();
		ui.set_widget_debug_name(_duration_label, "animation_timecode_label");
		tree.attach(_left_pane_bottom_left_toolbar, _duration_label);
		tree.draw_order(_duration_label) = tree.draw_order(_left_pane_bottom_left_toolbar) + 1;

		ui::layout_in_t& duration_in = tree.in(_duration_label);
		duration_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		duration_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		duration_in.pos_value		 = {1.0f, 0.5f};
		duration_in.anchor_x		 = ui::anchor_e::end;
		duration_in.anchor_y		 = ui::anchor_e::center;

		const ui::widget_id_t events_lane_sep = editor_dividers_t::add_divider_hor(ui, left_toolbar_wrapper, theme.outline_thickness, theme.color_outline_light, theme.color_outline_light, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(events_lane_sep, "animation_events_lane_sep");

		const ui::widget_id_t events_lane_header = ui.allocate_widget();
		ui.set_widget_debug_name(events_lane_header, "animation_events_lane_header");
		tree.attach(left_toolbar_wrapper, events_lane_header);

		ui::layout_in_t& events_lane_in = tree.in(events_lane_header);
		events_lane_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		events_lane_in.size_mode_y		= ui::axis_mode_e::fixed;
		events_lane_in.size_value		= {1.0f, theme.item_height};
		events_lane_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_rect(events_lane_header, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		const ui::widget_id_t events_lane_label = ui.allocate_widget();
		ui.set_widget_debug_name(events_lane_label, "animation_events_lane_label");
		tree.attach(events_lane_header, events_lane_label);
		tree.draw_order(events_lane_label) = tree.draw_order(events_lane_header) + 1;

		ui::layout_in_t& events_lane_label_in = tree.in(events_lane_label);
		events_lane_label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		events_lane_label_in.pos_value.y	  = 0.5f;
		events_lane_label_in.anchor_y		  = ui::anchor_e::center;
		ui.set_widget_text(events_lane_label, "Events");

		paint.set_text(events_lane_label,
					   ui.widget_text(events_lane_label),
					   ui.widget_text_len(events_lane_label),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text2,
						   .point_size	= theme.text_small_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		_left_pane_bottom_left_divider = editor_dividers_t::add_divider_hor(ui, _left_pane_bottom_left, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_left_pane_bottom_left_divider, "left_pane_bottom_left_divider");

		_left_pane_bottom_left_body = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom_left_body, "left_pane_bottom_left_body");
		tree.attach(_left_pane_bottom_left, _left_pane_bottom_left_body);

		ui::layout_in_t& bottom_left_body_in = tree.in(_left_pane_bottom_left_body);
		bottom_left_body_in.flags |= ui::wf_input | ui::wf_scroll_y;
		bottom_left_body_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		bottom_left_body_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		bottom_left_body_in.size_mode_y		= ui::axis_mode_e::fill;
		bottom_left_body_in.size_value		= {1.0f, 1.0f};
		bottom_left_body_in.flow			= ui::flow_e::column;
		bottom_left_body_in.child_spacing	= 0.0f;

		paint.set_rect(_left_pane_bottom_left_body, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});
		ui.get_input().set_listener(_left_pane_bottom_left_body, {.on_wheel = on_timeline_wheel, .user_data = this});

		const editor_split_border_t::config_t left_pane_bottom_split_config{
			.on_drag   = on_left_pane_bottom_split_border_drag,
			.user_data = this,
			.direction = editor_split_border_direction_e::horizontal,
		};
		_left_pane_bottom_split_border.init(ui, _left_pane_bottom, left_pane_bottom_split_config);

		ui::layout_in_t& bottom_split_border_in = tree.in(_left_pane_bottom_split_border.get_root());
		bottom_split_border_in.size_mode_x		= ui::axis_mode_e::fixed;
		bottom_split_border_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		bottom_split_border_in.size_value		= {theme.border_thickness * ANIMATION_VIEWER_SPLIT_BORDER_THICKNESS_MULT, 1.0f};

		_left_pane_bottom_right = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom_right, "left_pane_bottom_right");
		tree.attach(_left_pane_bottom, _left_pane_bottom_right);

		ui::layout_in_t& bottom_right_in = tree.in(_left_pane_bottom_right);
		bottom_right_in.size_mode_x		 = ui::axis_mode_e::fill;
		bottom_right_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		bottom_right_in.size_value		 = {1.0f, 1.0f};
		bottom_right_in.flow			 = ui::flow_e::column;
		bottom_right_in.child_spacing	 = 0.0f;

		const ui::widget_id_t toolbar_wrapper = ui.allocate_widget();
		ui.set_widget_debug_name(toolbar_wrapper, "animation_viewer_timeline_toolbar_wrapper");
		tree.attach(_left_pane_bottom_right, toolbar_wrapper);

		ui::layout_in_t& toolbar_wrapper_in = tree.in(toolbar_wrapper);
		toolbar_wrapper_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		toolbar_wrapper_in.size_mode_y		= ui::axis_mode_e::fixed;
		toolbar_wrapper_in.size_value		= {1.0f, header_height};
		toolbar_wrapper_in.child_margins	= {0.0f, 0.0f, 0.0f, 0.0f};

		_left_pane_bottom_right_toolbar = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom_right_toolbar, "left_pane_bottom_right_toolbar");
		tree.attach(toolbar_wrapper, _left_pane_bottom_right_toolbar);

		ui::layout_in_t& bottom_right_toolbar_in = tree.in(_left_pane_bottom_right_toolbar);
		bottom_right_toolbar_in.flags |= ui::wf_input | ui::wf_focusable | ui::wf_scroll_x;
		bottom_right_toolbar_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		bottom_right_toolbar_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		bottom_right_toolbar_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		bottom_right_toolbar_in.size_value		= {1.0f, 1.0f};
		paint.set_custom(_left_pane_bottom_right_toolbar, draw_timeline_toolbar, this);

		_timeline_toolbar_content = ui.allocate_widget();
		ui.set_widget_debug_name(_timeline_toolbar_content, "animation_viewer_timeline_toolbar_content");
		tree.attach(_left_pane_bottom_right_toolbar, _timeline_toolbar_content);

		ui::layout_in_t& toolbar_content_in = tree.in(_timeline_toolbar_content);
		toolbar_content_in.size_mode_x		= ui::axis_mode_e::fixed;
		toolbar_content_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		toolbar_content_in.size_value		= {ANIMATION_VIEWER_TIMELINE_PADDING * 2.0f, 1.0f};

		_left_pane_bottom_right_divider = editor_dividers_t::add_divider_hor(ui, _left_pane_bottom_right, theme.border_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_left_pane_bottom_right_divider, "left_pane_bottom_right_divider");

		_left_pane_bottom_right_body = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane_bottom_right_body, "left_pane_bottom_right_body");
		tree.attach(_left_pane_bottom_right, _left_pane_bottom_right_body);

		ui::layout_in_t& bottom_right_body_in = tree.in(_left_pane_bottom_right_body);
		bottom_right_body_in.flags |= ui::wf_input | ui::wf_focusable | ui::wf_scroll_x | ui::wf_scroll_y;
		bottom_right_body_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		bottom_right_body_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
		bottom_right_body_in.size_mode_y	 = ui::axis_mode_e::fill;
		bottom_right_body_in.size_value		 = {1.0f, 1.0f};
		bottom_right_body_in.flow			 = ui::flow_e::column;
		bottom_right_body_in.child_spacing	 = 0.0f;

		paint.set_rect(_left_pane_bottom_right_body, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		_timeline_body_content = ui.allocate_widget();
		ui.set_widget_debug_name(_timeline_body_content, "animation_viewer_timeline_body_content");
		tree.attach(_left_pane_bottom_right_body, _timeline_body_content);

		ui::layout_in_t& body_content_in = tree.in(_timeline_body_content);
		body_content_in.size_mode_x		 = ui::axis_mode_e::fixed;
		body_content_in.size_mode_y		 = ui::axis_mode_e::fixed;
		body_content_in.size_value		 = {ANIMATION_VIEWER_TIMELINE_PADDING * 2.0f, 0.0f};

		_timeline_cursor_body = ui.allocate_widget();
		ui.set_widget_debug_name(_timeline_cursor_body, "animation_viewer_timeline_cursor_body");
		tree.attach(_left_pane_bottom_right_body, _timeline_cursor_body);
		tree.draw_order(_timeline_cursor_body) = tree.draw_order(_left_pane_bottom_right_body) + 1;

		ui::layout_in_t& cursor_body_in = tree.in(_timeline_cursor_body);
		cursor_body_in.flags |= ui::wf_overlay;
		cursor_body_in.pos_mode_x  = ui::pos_mode_e::relative_in_parent;
		cursor_body_in.pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		cursor_body_in.size_mode_x = ui::axis_mode_e::parent_relative;
		cursor_body_in.size_mode_y = ui::axis_mode_e::parent_relative;
		cursor_body_in.size_value  = {1.0f, 1.0f};
		paint.set_custom(_timeline_cursor_body, draw_timeline_cursor_body, this);

		_left_pane_bottom_scrollbar.init(ui, {.target = _left_pane_bottom_right_body, .axes = editor_scrollbar_axis_xy});

		ui::listener_bundle_t timeline_listener = {};
		timeline_listener.user_data				= this;
		timeline_listener.on_press				= on_timeline_press;
		timeline_listener.on_drag_begin			= on_timeline_drag;
		timeline_listener.on_drag				= on_timeline_drag;
		timeline_listener.on_wheel				= on_timeline_wheel;
		timeline_listener.on_key				= on_timeline_key;
		ui.get_input().set_listener(_left_pane_bottom_right_body, timeline_listener);

		ui::listener_bundle_t timeline_toolbar_listener = {};
		timeline_toolbar_listener.user_data				= this;
		timeline_toolbar_listener.on_press				= on_timeline_press;
		timeline_toolbar_listener.on_drag_begin			= on_timeline_drag;
		timeline_toolbar_listener.on_drag				= on_timeline_drag;
		timeline_toolbar_listener.on_key				= on_timeline_key;
		timeline_toolbar_listener.on_wheel				= on_timeline_wheel;
		ui.get_input().set_listener(_left_pane_bottom_right_toolbar, timeline_toolbar_listener);

		_scrub_seconds_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_scrub_seconds_frame, "animation_scrub_time_tooltip");
		tree.attach(_left_pane_bottom_right, _scrub_seconds_frame);
		tree.draw_order(_scrub_seconds_frame) = tree.draw_order(_left_pane_bottom_right) + 3;

		ui::layout_in_t& scrub_frame_in = tree.in(_scrub_seconds_frame);

		scrub_frame_in.flags |= ui::wf_overlay;
		scrub_frame_in.pos_mode_x	 = ui::pos_mode_e::offset_in_parent;
		scrub_frame_in.pos_mode_y	 = ui::pos_mode_e::offset_in_parent;
		scrub_frame_in.size_mode_x	 = ui::axis_mode_e::sum_children;
		scrub_frame_in.size_mode_y	 = ui::axis_mode_e::fixed;
		scrub_frame_in.size_value.y	 = theme.item_height;
		scrub_frame_in.flow			 = ui::flow_e::row;
		scrub_frame_in.child_margins = {0.0f, theme.margin_horizontal * 1.5f, 0.0f, theme.margin_horizontal * 1.5f};

		ui::vg_rect_paint_t scrub_frame_rect{
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding,
			.outline_thickness = theme.outline_thickness,
		};

		scrub_frame_rect.fill_color_a.w	 = 0.0f;
		scrub_frame_rect.fill_color_b.w	 = 0.0f;
		scrub_frame_rect.outline_color.w = 0.0f;
		paint.set_rect(_scrub_seconds_frame, scrub_frame_rect);

		_scrub_seconds_label = ui.allocate_widget();
		tree.attach(_scrub_seconds_frame, _scrub_seconds_label);

		ui::layout_in_t& scrub_label_in = tree.in(_scrub_seconds_label);

		scrub_label_in.pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		scrub_label_in.pos_value.y = 0.5f;
		scrub_label_in.anchor_y	   = ui::anchor_e::center;

		ui.set_widget_text(_scrub_seconds_label, "0.00 (s)");
		paint.set_text(_scrub_seconds_label,
					   ui.widget_text(_scrub_seconds_label),
					   ui.widget_text_len(_scrub_seconds_label),
					   {
						   .font		= theme.font_default,
						   .color		= {theme.color_text0.x, theme.color_text0.y, theme.color_text0.z, 0.0f},
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		ui.set_pre_layout_tick(_left_pane_bottom, on_left_pane_bottom_scroll_sync, this);

		const editor_split_border_t::config_t pane_split_config{
			.on_drag   = on_pane_split_border_drag,
			.user_data = this,
			.direction = editor_split_border_direction_e::horizontal,
		};
		_pane_split_border.init(ui, _root, pane_split_config);

		ui::layout_in_t& pane_border_in = tree.in(_pane_split_border.get_root());
		pane_border_in.size_mode_x		= ui::axis_mode_e::fixed;
		pane_border_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		pane_border_in.size_value		= {theme.border_thickness * ANIMATION_VIEWER_SPLIT_BORDER_THICKNESS_MULT, 1.0f};

		_right_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_right_pane, "animation_viewer_right_pane");
		tree.attach(_root, _right_pane);

		ui::layout_in_t& right_in = tree.in(_right_pane);
		right_in.flags |= ui::wf_input | ui::wf_scroll_y;
		right_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		right_in.size_mode_x	 = ui::axis_mode_e::fill;
		right_in.size_mode_y	 = ui::axis_mode_e::parent_relative;
		right_in.size_value		 = {1.0f, 1.0f};

		_right_content = ui.allocate_widget();
		ui.set_widget_debug_name(_right_content, "animation_viewer_right_content");
		tree.attach(_right_pane, _right_content);
		tree.draw_order(_right_content) = tree.draw_order(_right_pane) + 1;

		ui::layout_in_t& right_content_in = tree.in(_right_content);
		right_content_in.flow			  = ui::flow_e::column;
		right_content_in.child_spacing	  = theme.item_spacing;
		right_content_in.child_margins	  = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};
		right_content_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		right_content_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		right_content_in.size_value		  = {1.0f, 1.0f};

		_event_scrollbar.init(ui, {.target = _right_pane, .axes = editor_scrollbar_axis_y});

		_animation_fold.init(ui, _right_content, {.label = "Animation", .folded = false});
		tree.in(_animation_fold.get_body()).child_spacing = 0.0f;

		void* data_object = &_data;
		_data_reflection.init(ui,
							  _animation_fold.get_body(),
							  {
								  .callbacks =
									  {
										  .edit_submitted = on_data_edit_submitted,
										  .user_data	  = this,
									  },
								  .objects	   = {.data = &data_object, .size = 1},
								  .type_id	   = type_id_t<panel_animation_data_t>::value,
								  .world	   = _world,
								  .block_edits = _animation_guid == NULL_SID,
							  });

		_events_fold.init(ui, _right_content, {.label = "Events", .badge = "0", .folded = false, .badge_pill = false});
		const ui::widget_id_t events_body	 = _events_fold.get_body();
		ui::layout_in_t&	  events_body_in = tree.in(events_body);
		events_body_in.child_spacing		 = theme.item_spacing;
		events_body_in.child_margins		 = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		const ui::widget_id_t actions = ui.allocate_widget();
		ui.set_widget_debug_name(actions, "animation_events_actions");
		tree.attach(events_body, actions);

		ui::layout_in_t& actions_in = tree.in(actions);
		actions_in.flow				= ui::flow_e::row;
		actions_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		actions_in.size_mode_y		= ui::axis_mode_e::fixed;
		actions_in.size_value		= {1.0f, theme.action_button_height};
		actions_in.child_spacing	= theme.item_spacing;

		_add_event_button.init(ui, actions, {.text = "Add New", .height = theme.action_button_height, .style = editor_widget_button_style_e::accent_subtle});
		_clear_events_button.init(ui, actions, {.text = "Clear All", .height = theme.action_button_height, .style = editor_widget_button_style_e::normal});
		tree.in(_add_event_button.get_root()).size_mode_x	 = ui::axis_mode_e::fill;
		tree.in(_clear_events_button.get_root()).size_mode_x = ui::axis_mode_e::fill;
		ui.get_input().set_listener(_add_event_button.get_root(), {.on_click = on_events_pressed, .user_data = this});
		ui.get_input().set_listener(_clear_events_button.get_root(), {.on_click = on_events_pressed, .user_data = this});

		_event_list = ui.allocate_widget();
		tree.attach(events_body, _event_list);
		ui.set_widget_debug_name(_event_list, "animation_events");

		ui::layout_in_t& events_in = tree.in(_event_list);
		events_in.flow			   = ui::flow_e::column;
		events_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		events_in.size_mode_y	   = ui::axis_mode_e::sum_children;
		events_in.size_value.x	   = 1.0f;
		events_in.child_spacing	   = theme.item_spacing;
		events_in.child_margins	   = {0.0f, 0.0f, 0.0f, 0.0f};

		ui.get_input().set_listener(_root, {.on_key = on_timeline_key, .user_data = this});

		rebuild_timeline(nullptr);
		refresh_event_fields();

		if (_animation_guid != NULL_SID)
			set_animation(_animation_guid, _asset_name.c_str());

		apply_pane_splits();
	}

	void editor_panel_animation_t::uninit()
	{
		editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);
		_asset_action_listener = {};

		if (_event_menu_open)
			editor_action_menu_controller_t::find(*_ui)->close_action_menu();

		editor_command_animation_events_edit_t::cancel(*this);
		editor_command_system_t::get().clear_user_data(this);
		clear_event_items();
		_event_expanded.resize(0);
		_event_scrollbar.uninit();
		_add_event_button.uninit();
		_clear_events_button.uninit();
		_events_fold.uninit();
		_reset_button.uninit();
		_data_reflection.uninit();
		_animation_fold.uninit();
		_world_view.uninit();
		_ui->clear_pre_layout_tick(_left_pane_bottom);
		_play_button.uninit();
		_left_pane_bottom_scrollbar.uninit();
		clear_joint_rows();
		_left_pane_bottom_split_border.uninit();
		_left_pane_split_border.uninit();
		_pane_split_border.uninit();
		_ui->deallocate_widget(_left_pane_top);
		_ui->deallocate_widget(_left_pane_bottom);
		_ui->deallocate_widget(_left_pane);
		_ui->deallocate_widget(_right_pane);
		_right_content	= NULL_WIDGET;
		_duration_label = NULL_WIDGET;
		_joints_focused = false;

		if (!_world.is_null())
			destroy_preview_world();

		_preview_skeleton = {};
		_animation		  = {};
		_events.resize(0);
		_joint_expanded.resize(0);
		_joint_rows.resize(0);
		_timeline_labels.resize(0);
		_timeline_keyframes.resize(0);
		_asset_name.resize(0);
		_data		= {};
		_is_playing = false;

		editor_panel_t::uninit();
	}

	void editor_panel_animation_t::set_animation(sid_t animation_guid, const char* asset_name)
	{
		if (!_world.is_null())
		{
			_world_view.set_edit_world({});
			destroy_preview_world();
		}

		if (_event_menu_open)
			editor_action_menu_controller_t::find(*_ui)->close_action_menu();

		if (_ui != nullptr)
		{
			editor_command_animation_events_edit_t::cancel(*this);
			editor_command_system_t::get().clear_user_data(this);
		}

		_event_expanded.resize(0);
		_events.resize(0);
		_animation			 = {};
		_scrubbing			 = false;
		_scrub_label_opacity = 0.0f;
		_joint_expanded.resize(0);
		_selected_event		   = UINT32_MAX;
		_selected_joint		   = SKELETON_JOINT_NO_PARENT;
		_timeline_cursor_frame = 0;
		_cursor_time		   = 0.0f;
		_duration			   = 0.0f;

		_animation_guid = animation_guid;
		set_sub_item_id(animation_guid);
		_asset_name		  = asset_name;
		_preview_skeleton = {};
		_data			  = {};
		_is_playing		  = false;

		if (_ui != nullptr)
			_play_button.set_toggled(false);

		if (_ui != nullptr && _animation_guid != NULL_SID)
			create_preview_world();
		else if (_ui != nullptr)
			refresh_joint_rows();

		if (_ui != nullptr)
		{
			refresh_data_reflection();
			refresh_event_fields();
		}

		refresh_title(_asset_name.c_str(), "A: ");
	}

	void editor_panel_animation_t::create_preview_world()
	{
		SFG_ASSERT(_world.is_null());
		SFG_ASSERT(_animation_guid != NULL_SID);

		const vec2u16_t		 render_resolution = editor_surface_controller_t::get().get_main_surface().swapchain_size;
		const world_config_t init_config{
			.world			= world_init_config_t::make_preview(render_resolution),
			.render_context = world_render_context_config_t::make_preview(render_resolution),
		};

		editor_world_controller_t& controller = editor_world_controller_t::get();

		_world = controller.create_world(init_config, editor_world_camera_type_e::orbit, editor_world_edit_type_e::view_with_debug);

		editor_world_t* const editor_world = controller.get_editor_world(_world);

		editor_world->set_preview_environment(editor_world_preview_environment_e::dark);

		_world_view.set_edit_world(_world);

		if (editor_asset_io_t::load_animation_def(_animation_guid, _animation))
		{
			_events.resize(_animation.event_count);

			std::copy_n(_animation.events, _animation.event_count, _events.begin());

			_data.target_skeleton = _animation.preview_skeleton;
		}
		else
			SFG_ERR("failed to load animation preview data: {0}", _animation_guid);

		refresh_preview_skeleton();
		create_display_entity();

		if (const mesh_internals_t* internals = resource_manager_t::get().find_internals<mesh_internals_t>(_preview_skeleton.preview_mesh))
			editor_world->fit_camera_to_bounds(internals->local_bounds);
	}
	void editor_panel_animation_t::destroy_preview_world()
	{
		SFG_ASSERT(!_world.is_null());

		editor_world_controller_t::get().destroy_world(_world);

		_world			= {};
		_display_entity = NULL_ENTITY_ID;
	}

	void editor_panel_animation_t::create_display_entity()
	{
		clear_display_entity();

		world_t& world	= editor_world_controller_t::get().get_editor_world(_world)->get_world();
		_display_entity = world.create_entity("animation_viewer_mesh");

		editor_world_util_t::set_skeleton_preview(world, _display_entity, _data.target_skeleton, _preview_skeleton.preview_mesh);
		component_animation_player_t& animation_player = world.get_component_table(type_id_t<component_animation_player_t>::value).add_or_get_as<component_animation_player_t>(_display_entity);
		animation_player.animation					   = _animation_guid;
		world_util_t::sync_resources(world);

		const animation_runtime_t* animation = resource_manager_t::get().find_runtime<animation_runtime_t>(_animation_guid);
		animation_player.scrub_ratio		 = animation != nullptr && animation->duration > 0.0f ? math::min(_cursor_time / animation->duration, 1.0f) : 0.0f;
		animation_player.speed_multiplier	 = _data.speed_multiplier;
		animation_player.is_looping			 = _is_playing;
		animation_player.is_scrub			 = !_is_playing;
		animation_player.in_place			 = _data.in_place;

		const f32 spotlight_y = _preview_skeleton.joints.empty() ? 5.0f : _preview_skeleton.local_bounds.bounds_max.y * 2.0f;

		editor_world_controller_t::get().get_editor_world(_world)->set_preview_spotlight_height(spotlight_y);
	}

	void editor_panel_animation_t::clear_display_entity()
	{
		if (_display_entity == NULL_ENTITY_ID)
			return;

		world_t& world = editor_world_controller_t::get().get_editor_world(_world)->get_world();
		world.destroy_entity(_display_entity);
		_display_entity = NULL_ENTITY_ID;
	}

	void editor_panel_animation_t::refresh_preview_skeleton()
	{
		_preview_skeleton = {};
		_joint_expanded.resize(0);
		_selected_joint = SKELETON_JOINT_NO_PARENT;

		if (_data.target_skeleton != NULL_RESOURCE_HANDLE)
			editor_asset_io_t::load_skeleton_def(_data.target_skeleton, _preview_skeleton);

		refresh_joint_rows();
	}

	void editor_panel_animation_t::refresh_joint_rows()
	{
		clear_joint_rows();

		const animation_def_t* animation   = _animation_guid == NULL_SID ? nullptr : &_animation;
		const u32			   joint_count = static_cast<u32>(_preview_skeleton.joints.size());

		rebuild_timeline(animation);
		_joint_rows.resize(joint_count);
		_joint_expanded.resize(joint_count, 1);

		for (u32 index = 0; index < joint_count; ++index)
		{
			joint_row_t& row	= _joint_rows[index];
			const u32	 parent = _preview_skeleton.joints[index].parent_index;

			row.owner = this;

			if (parent == SKELETON_JOINT_NO_PARENT)
				continue;

			row.next_sibling				= _joint_rows[parent].first_child;
			_joint_rows[parent].first_child = index;
		}

		frame_vector_t<u32> pending = {};

		pending.reserve(joint_count);

		for (u32 index = joint_count; index != 0; --index)
		{
			if (_preview_skeleton.joints[index - 1].parent_index == SKELETON_JOINT_NO_PARENT)
				pending.push_back(index - 1);
		}

		u32 visible_row_index = 0;

		while (!pending.empty())
		{
			const u32 index = pending.back();

			pending.pop_back();

			joint_row_t& row = _joint_rows[index];
			row.joint_index	 = index;
			row.is_alt		 = (visible_row_index++ & 1u) != 0;

			create_joint_row(index);

			if (animation != nullptr)
				append_joint_keyframes(*animation, index, row);

			row.right_root = _ui->allocate_widget();
			_ui->get_tree().attach(_left_pane_bottom_right_body, row.right_root);

			ui::layout_in_t& row_in = _ui->get_tree().in(row.right_root);

			row_in.size_mode_x = ui::axis_mode_e::fixed;
			row_in.size_mode_y = ui::axis_mode_e::fixed;
			row_in.size_value  = {_timeline_content_width, editor_theme_t::get().item_height};
			_ui->get_paint().set_custom(row.right_root, draw_timeline_joint_row, &row);

			if (!_joint_expanded[index])
				continue;

			for (u32 child = row.first_child; child != SKELETON_JOINT_NO_PARENT; child = _joint_rows[child].next_sibling)
			{
				_joint_rows[child].depth = row.depth + 1;
				pending.push_back(child);
			}
		}
	}

	void editor_panel_animation_t::clear_joint_rows()
	{
		for (const joint_row_t& row : _joint_rows)
		{
			if (row.left_root == NULL_WIDGET)
				continue;

			_ui->deallocate_widget(row.left_root);
			_ui->deallocate_widget(row.right_root);
		}

		_joint_rows.resize(0);
		_timeline_keyframes.resize(0);
	}

	void editor_panel_animation_t::create_joint_row(u32 joint_index)
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();
		joint_row_t&		  row	= _joint_rows[joint_index];

		row.left_root = _ui->allocate_widget();
		_ui->set_widget_debug_name(row.left_root, "skeleton_joint_row");
		tree.attach(_left_pane_bottom_left_body, row.left_root);
		tree.draw_order(row.left_root) = tree.draw_order(_left_pane_bottom_left_body) + 1;

		ui::layout_in_t& row_in = tree.in(row.left_root);

		row_in.flags |= ui::wf_input | ui::wf_focusable;
		row_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
		row_in.size_mode_y	 = ui::axis_mode_e::fixed;
		row_in.size_value	 = {1.0f, theme.item_height};
		row_in.flow			 = ui::flow_e::row;
		row_in.child_spacing = theme.item_spacing * 0.5f;
		row_in.child_margins = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal + static_cast<f32>(row.depth) * theme.indent_horizontal * 2.0f};

		const ui::listener_bundle_t row_listener{
			.on_click		 = on_joint_clicked,
			.on_double_click = on_joint_double_clicked,
			.on_focus_gain	 = on_joint_focus_gain,
			.on_focus_lose	 = on_joint_focus_lose,
			.on_wheel		 = on_timeline_wheel,
			.user_data		 = this,
		};

		_ui->get_input().set_listener(row.left_root, row_listener);
		update_joint_row_background(joint_index);

		row.fold_icon = _ui->allocate_widget();
		_ui->set_widget_debug_name(row.fold_icon, "skeleton_joint_fold");
		tree.attach(row.left_root, row.fold_icon);

		ui::layout_in_t& icon_in = tree.in(row.fold_icon);

		icon_in.pos_mode_y	= ui::pos_mode_e::relative_in_parent;
		icon_in.pos_value.y = 0.5f;
		icon_in.anchor_y	= ui::anchor_e::center;
		icon_in.size_mode_x = ui::axis_mode_e::fixed;
		icon_in.size_mode_y = ui::axis_mode_e::fixed;
		icon_in.size_value	= {theme.item_height, theme.item_height};

		const ui::widget_id_t fold_icon_text = _ui->allocate_widget();
		_ui->set_widget_debug_name(fold_icon_text, "skeleton_joint_fold_icon");
		tree.attach(row.fold_icon, fold_icon_text);
		tree.draw_order(fold_icon_text) = tree.draw_order(row.left_root) + 1;

		ui::layout_in_t& icon_text_in = tree.in(fold_icon_text);

		icon_text_in.pos_mode_x	 = ui::pos_mode_e::relative_in_parent;
		icon_text_in.pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
		icon_text_in.pos_value	 = {0.5f, 0.5f};
		icon_text_in.anchor_x	 = ui::anchor_e::center;
		icon_text_in.anchor_y	 = ui::anchor_e::center;
		icon_text_in.size_mode_x = ui::axis_mode_e::fixed;
		icon_text_in.size_mode_y = ui::axis_mode_e::fixed;

		editor_misc_widgets_t::set_tree_fold_icon(*_ui, fold_icon_text, row.first_child != SKELETON_JOINT_NO_PARENT, _joint_expanded[joint_index], theme.color_text1);

		const ui::widget_id_t label_id = _ui->allocate_widget();
		_ui->set_widget_debug_name(label_id, "skeleton_joint_name");
		tree.attach(row.left_root, label_id);
		tree.draw_order(label_id) = tree.draw_order(row.left_root) + 1;

		ui::layout_in_t& label_in = tree.in(label_id);

		label_in.pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y = 0.5f;
		label_in.anchor_y	 = ui::anchor_e::center;
		label_in.size_mode_x = ui::axis_mode_e::fill;
		label_in.size_mode_y = ui::axis_mode_e::fixed;

		const char* label = _preview_skeleton.joints[joint_index].name.c_str();

		_ui->set_widget_text(label_id, label[0] == '\0' ? "Unnamed Joint" : label);
		paint.set_text(label_id,
					   _ui->widget_text(label_id),
					   _ui->widget_text_len(label_id),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text0,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });
	}

	void editor_panel_animation_t::update_joint_row_background(u32 joint_index)
	{
		const joint_row_t& row		= _joint_rows[joint_index];
		const bool		   selected = joint_index == _selected_joint;

		editor_tree_row_style_e style = row.is_alt ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even;

		if (selected)
			style = _joints_focused ? editor_tree_row_style_e::selected_focused : editor_tree_row_style_e::selected_unfocused;

		editor_misc_widgets_t::set_tree_row_background(*_ui, row.left_root, style);
	}

	void editor_panel_animation_t::refresh_joint_backgrounds()
	{
		for (u32 i = 0; i < _joint_rows.size(); ++i)
		{
			if (_joint_rows[i].left_root != NULL_WIDGET)
				update_joint_row_background(i);
		}
	}

	void editor_panel_animation_t::update_timecode_label()
	{
		if (_ui == nullptr || _duration_label == NULL_WIDGET)
			return;

		const editor_theme_t& theme				= editor_theme_t::get();
		char				  duration_text[32] = {};

		std::snprintf(duration_text, sizeof(duration_text), "%.2fs / %.2fs", _cursor_time, _duration);
		_ui->set_widget_text(_duration_label, duration_text);
		_ui->get_paint().set_text(_duration_label,
								  _ui->widget_text(_duration_label),
								  _ui->widget_text_len(_duration_label),
								  {
									  .font		   = theme.font_default_mono,
									  .color	   = theme.color_text0,
									  .point_size  = theme.text_small_px_size,
									  .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
								  });
	}

	void editor_panel_animation_t::toggle_joint_fold(u32 joint_index)
	{
		if (_joint_rows[joint_index].first_child == SKELETON_JOINT_NO_PARENT)
			return;

		_joint_expanded[joint_index] = !_joint_expanded[joint_index];
		refresh_joint_rows();
		_ui->get_input().set_focus(_joint_rows[joint_index].left_root, false);
	}

	void editor_panel_animation_t::on_joint_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		const auto				  row	= std::find_if(panel._joint_rows.begin(), panel._joint_rows.end(), [id](const joint_row_t& value) { return value.left_root == id; });
		const u32				  index = static_cast<u32>(row - panel._joint_rows.begin());
		const ui::layout_out_t&	  fold	= panel._ui->get_tree().out(row->fold_icon);
		const rectf_t			  fold_bounds{fold.pos.x, fold.pos.y, fold.size.x, fold.size.y};

		if (fold_bounds.contains(pos))
		{
			panel.toggle_joint_fold(index);
			return;
		}

		panel._selected_joint = index;
		panel.refresh_joint_backgrounds();
	}

	void editor_panel_animation_t::on_joint_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		const auto				  row	= std::find_if(panel._joint_rows.begin(), panel._joint_rows.end(), [id](const joint_row_t& value) { return value.left_root == id; });

		panel.toggle_joint_fold(static_cast<u32>(row - panel._joint_rows.begin()));
	}

	void editor_panel_animation_t::on_joint_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		panel._joints_focused = true;
		panel.refresh_joint_backgrounds();
	}

	void editor_panel_animation_t::on_joint_focus_lose(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		panel._joints_focused = false;
		panel.refresh_joint_backgrounds();
	}

	void editor_panel_animation_t::rebuild_timeline(const animation_def_t* animation)
	{
		_timeline_labels.resize(0);
		_timeline_keyframes.resize(0);

		const f32 duration = animation == nullptr ? 0.0f : animation->duration;

		_duration = duration;
		update_timecode_label();

		_timeline_frame_count	= math::max(1u, static_cast<u32>(math::ceil(duration * ANIMATION_VIEWER_TIMELINE_FRAME_RATE)) + 1u);
		_timeline_content_width = ANIMATION_VIEWER_TIMELINE_PADDING * 2.0f + static_cast<f32>(_timeline_frame_count - 1u) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME;

		const u32 label_count = (_timeline_frame_count + ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL - 1u) / ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL + 1u;
		_timeline_labels.reserve(label_count);

		for (u32 frame = 0; frame < _timeline_frame_count; frame += ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL)
		{
			timeline_label_t& label = _timeline_labels.emplace_back();
			label.frame				= frame;

			const int written = std::snprintf(label.text, sizeof(label.text), "%u", frame);
			label.text_length = written > 0 ? static_cast<u8>(written) : 0;
		}

		const u32 last_frame = _timeline_frame_count - 1u;

		if (_timeline_labels.back().frame != last_frame)
		{
			timeline_label_t& label = _timeline_labels.emplace_back();
			label.frame				= last_frame;

			const int written = std::snprintf(label.text, sizeof(label.text), "%u", last_frame);
			label.text_length = written > 0 ? static_cast<u8>(written) : 0;
		}

		if (animation != nullptr)
		{
			size_t keyframe_count = 0;

			for (const animation_channel_v3_def_t& channel : animation->position_channels)
				keyframe_count += channel.keyframes.size() + channel.keyframes_spline.size();

			for (const animation_channel_q_def_t& channel : animation->rotation_channels)
				keyframe_count += channel.keyframes.size() + channel.keyframes_spline.size();

			for (const animation_channel_v3_def_t& channel : animation->scale_channels)
				keyframe_count += channel.keyframes.size() + channel.keyframes_spline.size();

			_timeline_keyframes.reserve(keyframe_count);
		}

		ui::layout_tree_t& tree							= _ui->get_tree();
		tree.in(_timeline_toolbar_content).size_value.x = _timeline_content_width;
		tree.in(_timeline_body_content).size_value.x	= _timeline_content_width;
		const f32 cursor_time							= math::min(_cursor_time, _duration);

		set_timeline_cursor_frame(math::min(_timeline_cursor_frame, last_frame));
		_cursor_time = cursor_time;
		update_animation_player();
	}

	void editor_panel_animation_t::append_joint_keyframes(const animation_def_t& animation, u32 joint_index, joint_row_t& row)
	{
		row.keyframe_start = static_cast<u32>(_timeline_keyframes.size());

		const auto append_time = [this](f32 time) {
			const f32 frame = math::round(time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE);
			_timeline_keyframes.push_back(static_cast<u32>(math::clamp(frame, 0.0f, static_cast<f32>(_timeline_frame_count - 1u))));
		};

		for (const animation_channel_v3_def_t& channel : animation.position_channels)
		{
			if (channel.node_index != static_cast<i32>(joint_index))
				continue;

			for (const animation_keyframe_v3_t& keyframe : channel.keyframes)
				append_time(keyframe.time);

			for (const animation_keyframe_v3_spline_t& keyframe : channel.keyframes_spline)
				append_time(keyframe.time);
		}

		for (const animation_channel_q_def_t& channel : animation.rotation_channels)
		{
			if (channel.node_index != static_cast<i32>(joint_index))
				continue;

			for (const animation_keyframe_q_t& keyframe : channel.keyframes)
				append_time(keyframe.time);

			for (const animation_keyframe_q_spline_t& keyframe : channel.keyframes_spline)
				append_time(keyframe.time);
		}

		for (const animation_channel_v3_def_t& channel : animation.scale_channels)
		{
			if (channel.node_index != static_cast<i32>(joint_index))
				continue;

			for (const animation_keyframe_v3_t& keyframe : channel.keyframes)
				append_time(keyframe.time);

			for (const animation_keyframe_v3_spline_t& keyframe : channel.keyframes_spline)
				append_time(keyframe.time);
		}

		auto keyframe_begin = _timeline_keyframes.begin() + row.keyframe_start;
		std::sort(keyframe_begin, _timeline_keyframes.end());
		const auto unique_end = std::unique(keyframe_begin, _timeline_keyframes.end());
		_timeline_keyframes.erase(unique_end, _timeline_keyframes.end());
		row.keyframe_count = static_cast<u32>(_timeline_keyframes.size()) - row.keyframe_start;
	}

	void editor_panel_animation_t::set_timeline_cursor_from_position(const vec2f_t& position)
	{
		const ui::layout_tree_t& tree	   = _ui->get_tree();
		const ui::layout_out_t&	 out	   = tree.out(_left_pane_bottom_right_body);
		const ui::layout_in_t&	 in		   = tree.in_const(_left_pane_bottom_right_body);
		const f32				 scale	   = ui::get_valid_scale(_ui->get_ui_scale());
		const f32				 content_x = (position.x - out.pos.x) / scale - in.scroll_offset.x - ANIMATION_VIEWER_TIMELINE_PADDING;
		const f32				 frame	   = math::round(content_x / ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME);

		set_timeline_cursor_frame(static_cast<u32>(math::clamp(frame, 0.0f, static_cast<f32>(_timeline_frame_count - 1u))));
	}

	void editor_panel_animation_t::set_timeline_cursor_frame(u32 frame)
	{
		_timeline_cursor_frame = frame;
		_cursor_time		   = math::min(static_cast<f32>(frame) / ANIMATION_VIEWER_TIMELINE_FRAME_RATE, _duration);

		const int written			  = std::snprintf(_timeline_cursor_label, sizeof(_timeline_cursor_label), "%u", frame);
		_timeline_cursor_label_length = written > 0 ? static_cast<u8>(written) : 0;

		update_timecode_label();
		update_animation_player();
	}

	void editor_panel_animation_t::set_playing(bool is_playing)
	{
		_is_playing = is_playing;
		_play_button.set_toggled(is_playing);
		update_animation_player();

		if (_display_entity != NULL_ENTITY_ID)
		{
			world_t&							 world	= editor_world_controller_t::get().get_editor_world(_world)->get_world();
			component_system_animation_player_t* player = world.get_component_table(type_id_t<component_system_animation_player_t>::value).find_as<component_system_animation_player_t>(_display_entity);

			if (player != nullptr)
				player->sample_time = _cursor_time;
		}
	}

	void editor_panel_animation_t::update_animation_player()
	{
		if (_display_entity == NULL_ENTITY_ID)
			return;

		world_t&					  world			   = editor_world_controller_t::get().get_editor_world(_world)->get_world();
		component_animation_player_t& animation_player = world.get_component_table(type_id_t<component_animation_player_t>::value).get_as<component_animation_player_t>(_display_entity);
		const animation_runtime_t*	  animation		   = resource_manager_t::get().find_runtime<animation_runtime_t>(_animation_guid);

		animation_player.animation		  = _animation_guid;
		animation_player.scrub_ratio	  = animation != nullptr && animation->duration > 0.0f ? math::min(_cursor_time / animation->duration, 1.0f) : 0.0f;
		animation_player.speed_multiplier = _data.speed_multiplier;
		animation_player.is_looping		  = _is_playing;
		animation_player.is_scrub		  = !_is_playing;
		animation_player.in_place		  = _data.in_place;
	}

	void editor_panel_animation_t::refresh_data_reflection()
	{
		void* data_object = &_data;

		_data_reflection.set_reflection({
			.callbacks =
				{
					.edit_submitted = on_data_edit_submitted,
					.user_data		= this,
				},
			.objects	 = {.data = &data_object, .size = 1},
			.type_id	 = type_id_t<panel_animation_data_t>::value,
			.world		 = _world,
			.block_edits = _animation_guid == NULL_SID,
		});
	}

	void editor_panel_animation_t::apply_pane_splits()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		tree.in(_left_pane).size_value.x			 = _pane_split;
		tree.in(_left_pane_top).size_value.y		 = _left_pane_split;
		tree.in(_left_pane_bottom_left).size_value.x = _left_pane_bottom_split;
	}

	void editor_panel_animation_t::draw_timeline_toolbar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_panel_animation_t& panel	   = *static_cast<editor_panel_animation_t*>(user_data);
		const ui::layout_tree_t&		tree	   = panel._ui->get_tree();
		const ui::layout_out_t&			out		   = tree.out(id);
		const ui::layout_in_t&			in		   = tree.in_const(id);
		const editor_theme_t&			theme	   = editor_theme_t::get();
		const f32						scale	   = ui::get_valid_scale(panel._ui->get_ui_scale());
		const u32						draw_order = tree.draw_order(id);
		ui::ui_render_state_t			state	   = {};
		state.pipeline							   = paint.get_pipelines().default_pipeline;

		canvas.push_clip(out.clip, ui::clip_mode_e::scissor_rect);

		const f32 ruler_bottom = out.pos.y + theme.item_area_height * scale;

		// two-tier header backgrounds: top ruler strip + lower dedicated event lane
		canvas.add_rect(out.pos, {out.pos.x + out.size.x, ruler_bottom}, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light}, state, draw_order);
		canvas.add_rect({out.pos.x, ruler_bottom}, out.pos + out.size, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame}, state, draw_order);
		canvas.add_rect({out.pos.x, ruler_bottom - scale}, {out.pos.x + out.size.x, ruler_bottom}, {.fill_color_a = theme.color_outline_light, .fill_color_b = theme.color_outline_light}, state, draw_order);

		const u32 clip_last_frame = panel._timeline_frame_count - 1u;
		const f32 clip_end_x	  = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(clip_last_frame) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + in.scroll_offset.x) * scale;

		if (clip_end_x < out.pos.x + out.size.x)
		{
			const vec4f_t dim_color = {0.0f, 0.0f, 0.0f, 0.35f};

			canvas.add_rect({clip_end_x, out.pos.y}, out.pos + out.size, {.fill_color_a = dim_color, .fill_color_b = dim_color}, state, draw_order);
			canvas.add_line({clip_end_x, out.pos.y}, {clip_end_x, out.pos.y + out.size.y}, {.color = theme.color_outline_light, .thickness = scale}, state, draw_order);
		}

		const ui::vg_line_paint_t minor_tick_paint{
			.color		  = theme.color_outline_light,
			.thickness	  = scale,
			.aa_thickness = theme.aa_thickness * scale,
		};
		const ui::vg_line_paint_t major_tick_paint{
			.color		  = theme.color_text2,
			.thickness	  = scale,
			.aa_thickness = theme.aa_thickness * scale,
		};
		const f32 visible_min_frame = ((out.clip.x - out.pos.x) / scale - in.scroll_offset.x - ANIMATION_VIEWER_TIMELINE_PADDING) / ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME;
		const f32 visible_max_frame = ((out.clip.x + out.clip.z - out.pos.x) / scale - in.scroll_offset.x - ANIMATION_VIEWER_TIMELINE_PADDING) / ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME;
		const u32 min_tick_frame	= visible_min_frame > 1.0f ? static_cast<u32>(visible_min_frame) - 1u : 0u;
		const u32 max_tick_frame	= math::min(clip_last_frame, visible_max_frame > 0.0f ? static_cast<u32>(visible_max_frame) + 1u : 0u);

		for (u32 frame = min_tick_frame; frame <= max_tick_frame; ++frame)
		{
			const f32  x		= out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(frame) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + in.scroll_offset.x) * scale;
			const bool is_major = (frame % ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL) == 0 || frame == clip_last_frame;
			const f32  tick_h	= (is_major ? ANIMATION_VIEWER_TIMELINE_MAJOR_TICK_HEIGHT : ANIMATION_VIEWER_TIMELINE_MINOR_TICK_HEIGHT) * scale;

			canvas.add_line({x, ruler_bottom - tick_h}, {x, ruler_bottom}, is_major ? major_tick_paint : minor_tick_paint, state, draw_order);
		}

		const u32  first_frame = visible_min_frame > ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL ? static_cast<u32>(visible_min_frame) - ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL : 0u;
		const u32  last_frame  = math::min(clip_last_frame, visible_max_frame > 0.0f ? static_cast<u32>(visible_max_frame) + ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL : 0u);
		const auto label_begin = std::lower_bound(panel._timeline_labels.begin(), panel._timeline_labels.end(), first_frame, [](const timeline_label_t& label, u32 frame) { return label.frame < frame; });
		const auto label_end   = std::upper_bound(label_begin, panel._timeline_labels.end(), last_frame, [](u32 frame, const timeline_label_t& label) { return frame < label.frame; });

		// shield playhead cap in upper ruler strip
		const f32 cursor_x	  = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + panel._cursor_time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + in.scroll_offset.x) * scale;
		const f32 head_half	  = ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_WIDTH * 0.5f * scale;
		const f32 tip_h		  = ANIMATION_VIEWER_TIMELINE_CURSOR_TIP_HEIGHT * scale;
		const f32 head_bottom = ruler_bottom - tip_h;
		const f32 head_top	  = head_bottom - ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_HEIGHT * scale;

		const ui::vg_rect_paint_t head_paint{
			.fill_color_a	   = theme.color_playhead_fill,
			.fill_color_b	   = theme.color_playhead_fill,
			.outline_color	   = theme.color_accent_green,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.aa_thickness	   = theme.aa_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect({cursor_x - head_half, head_top}, {cursor_x + head_half, head_bottom}, head_paint, state, draw_order + 1);

		const vec2f_t tip_path[3] = {
			{cursor_x - tip_h, head_bottom},
			{cursor_x + tip_h, head_bottom},
			{cursor_x, ruler_bottom},
		};

		canvas.add_convex({tip_path, 3}, {.fill_color_a = theme.color_accent_green, .fill_color_b = theme.color_accent_green, .aa_thickness = theme.aa_thickness * scale}, state, draw_order + 1);

		const font_runtime_t* mono_font = resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default_mono);
		const font_runtime_t* ui_font	= resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default);
		const font_runtime_t* font		= mono_font != nullptr && mono_font->face != nullptr ? mono_font : ui_font;

		// event diamonds + inline name pills in lower event strip
		const f32 event_y	 = ruler_bottom + (out.pos.y + out.size.y - ruler_bottom) * 0.5f;
		const f32 event_size = ANIMATION_VIEWER_EVENT_SIZE * scale;

		for (u32 index = 0; index < panel._events.size(); ++index)
		{
			const f32 x = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + panel._events[index].time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + in.scroll_offset.x) * scale;

			if (x + event_size < out.clip.x || x - event_size > out.clip.x + out.clip.z)
				continue;

			const bool	  is_selected = index == panel._selected_event;
			const vec4f_t color		  = is_selected ? theme.color_accent0_light : theme.color_accent0;
			const vec2f_t path[4]	  = {
				{x, event_y - event_size},
				{x + event_size, event_y},
				{x, event_y + event_size},
				{x - event_size, event_y},
			};

			if (is_selected)
			{
				const f32	  ring_size	   = event_size + 1.5f * scale;
				const vec2f_t ring_path[4] = {
					{x, event_y - ring_size},
					{x + ring_size, event_y},
					{x, event_y + ring_size},
					{x - ring_size, event_y},
				};

				canvas.add_convex({ring_path, 4}, {.fill_color_a = theme.color_text0, .fill_color_b = theme.color_text0, .aa_thickness = theme.aa_thickness * scale}, state, draw_order + 3);
			}

			canvas.add_convex({path, 4}, {.fill_color_a = color, .fill_color_b = color, .aa_thickness = theme.aa_thickness * scale}, state, draw_order + 3);

			if (ui_font != nullptr && ui_font->face != nullptr && panel._events[index].name[0] != '\0')
			{
				const ui::glyph_raster_mode_e raster_mode = editor_text_rasterization_t::get_rasterization_type();
				ui::ui_render_state_t		  text_state  = {};
				text_state.pipeline						  = paint.get_pipelines().text_pipeline;

				const ui::vg_text_paint_t pill_text_paint{
					.font		 = ui_font,
					.color		 = is_selected ? theme.color_button_accent_text : theme.color_text1,
					.size_px	 = theme.text_small_px_size * scale,
					.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
					.raster_mode = raster_mode,
				};
				const size_t  name_len	 = std::strlen(panel._events[index].name);
				const vec2f_t name_size	 = ui::vg_canvas_t::measure_text(panel._events[index].name, static_cast<u32>(name_len), pill_text_paint);
				const f32	  pill_pad_x = 5.0f * scale;
				const f32	  pill_h	 = 14.0f * scale;
				const f32	  pill_x	 = x + event_size + 4.0f * scale;
				const f32	  pill_y	 = event_y - pill_h * 0.5f;

				const ui::vg_rect_paint_t pill_rect{
					.fill_color_a	   = is_selected ? theme.color_accent0_dim : theme.color_frame_light,
					.fill_color_b	   = is_selected ? theme.color_accent0_dim : theme.color_frame_light,
					.outline_color	   = is_selected ? theme.color_accent0 : theme.color_outline_light,
					.rounding		   = theme.item_rounding * scale,
					.outline_thickness = theme.outline_thickness * scale,
					.rounding_segs	   = 4,
				};

				canvas.add_rect({pill_x, pill_y}, {pill_x + name_size.x + pill_pad_x * 2.0f, pill_y + pill_h}, pill_rect, state, draw_order + 3);
				canvas.add_text(panel._events[index].name, static_cast<u32>(name_len), {pill_x + pill_pad_x, event_y - name_size.y * 0.5f}, pill_text_paint, text_state, draw_order + 4);
			}
		}

		if (font != nullptr && font->face != nullptr)
		{
			const ui::glyph_raster_mode_e raster_mode = editor_text_rasterization_t::get_rasterization_type();
			ui::ui_render_state_t		  text_state  = {};
			text_state.pipeline						  = paint.get_pipelines().text_pipeline;

			const ui::vg_text_paint_t text_paint{
				.font		 = font,
				.color		 = theme.color_text1,
				.size_px	 = theme.text_small_px_size * scale,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
				.raster_mode = raster_mode,
			};

			for (auto label = label_begin; label != label_end; ++label)
			{
				const f32	  x			 = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(label->frame) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + in.scroll_offset.x) * scale;
				const vec2f_t label_size = ui::vg_canvas_t::measure_text(label->text, label->text_length, text_paint);
				const vec2f_t label_pos	 = {x - label_size.x * 0.5f, out.pos.y + ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_MARGIN * scale};
				canvas.add_text(label->text, label->text_length, label_pos, text_paint, text_state, draw_order);
			}

			const ui::vg_text_paint_t cursor_text_paint{
				.font		 = font,
				.color		 = vec4f_t::one,
				.size_px	 = theme.text_small_px_size * scale,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
				.raster_mode = raster_mode,
			};
			const vec2f_t cursor_label_size = ui::vg_canvas_t::measure_text(panel._timeline_cursor_label, panel._timeline_cursor_label_length, cursor_text_paint);
			const vec2f_t cursor_label_pos	= {
				cursor_x - cursor_label_size.x * 0.5f,
				head_top + (head_bottom - head_top - cursor_label_size.y) * 0.5f,
			};
			canvas.add_text(panel._timeline_cursor_label, panel._timeline_cursor_label_length, cursor_label_pos, cursor_text_paint, text_state, draw_order + 2);
		}

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_panel_animation_t::draw_timeline_joint_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const joint_row_t&				row			= *static_cast<joint_row_t*>(user_data);
		const editor_panel_animation_t& panel		= *row.owner;
		const ui::layout_tree_t&		tree		= panel._ui->get_tree();
		const ui::layout_out_t&			out			= tree.out(id);
		const editor_theme_t&			theme		= editor_theme_t::get();
		const f32						scale		= ui::get_valid_scale(panel._ui->get_ui_scale());
		const u32						draw_order	= tree.draw_order(id);
		const bool						is_selected = row.joint_index == panel._selected_joint;
		ui::ui_render_state_t			state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame}, state, draw_order);

		if (is_selected)
			canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = theme.color_tree_selected_b, .fill_color_b = theme.color_tree_selected_b}, state, draw_order);
		else if (row.is_alt)
			canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = theme.color_tree_row_alt, .fill_color_b = theme.color_tree_row_alt}, state, draw_order);

		canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, out.pos + out.size, {.fill_color_a = theme.color_tree_row_border, .fill_color_b = theme.color_tree_row_border}, state, draw_order);

		const f32 visible_min_frame = ((out.clip.x - out.pos.x) / scale - ANIMATION_VIEWER_TIMELINE_PADDING - ANIMATION_VIEWER_TIMELINE_KEY_SIZE) / ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME;
		const f32 visible_max_frame = ((out.clip.x + out.clip.z - out.pos.x) / scale - ANIMATION_VIEWER_TIMELINE_PADDING + ANIMATION_VIEWER_TIMELINE_KEY_SIZE) / ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME;
		const u32 first_frame		= visible_min_frame > 0.0f ? static_cast<u32>(visible_min_frame) : 0u;
		const u32 last_frame		= math::min(panel._timeline_frame_count - 1u, visible_max_frame > 0.0f ? static_cast<u32>(visible_max_frame) + 1u : 0u);

		// subtle 5-frame vertical gridlines
		const u32 first_grid = (first_frame / ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL) * ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL;

		for (u32 frame = first_grid; frame <= last_frame; frame += ANIMATION_VIEWER_TIMELINE_LABEL_INTERVAL)
		{
			const f32 x = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(frame) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME) * scale;
			canvas.add_line({x, out.pos.y}, {x, out.pos.y + out.size.y}, {.color = theme.color_tree_row_border, .thickness = scale}, state, draw_order);
		}

		const f32  center_y		  = out.pos.y + out.size.y * 0.5f;
		const auto keyframe_begin = panel._timeline_keyframes.begin() + row.keyframe_start;
		const auto keyframe_end	  = keyframe_begin + row.keyframe_count;

		// faint horizontal span bar linking first-to-last keyframe on this joint
		if (row.keyframe_count > 1)
		{
			const f32 span_x0	 = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(*keyframe_begin) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME) * scale;
			const f32 span_x1	 = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(*(keyframe_end - 1)) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME) * scale;
			vec4f_t	  span_color = theme.color_accent1;
			span_color.w		 = is_selected ? 0.36f : 0.18f;

			canvas.add_rect({span_x0, center_y - scale}, {span_x1, center_y + scale}, {.fill_color_a = span_color, .fill_color_b = span_color}, state, draw_order);
		}

		const f32					base_key_size = (is_selected ? ANIMATION_VIEWER_TIMELINE_KEY_SIZE + 0.5f : ANIMATION_VIEWER_TIMELINE_KEY_SIZE) * scale;
		const ui::vg_convex_paint_t key_paint{
			.fill_color_a = theme.color_accent1,
			.fill_color_b = theme.color_accent1,
			.aa_thickness = theme.aa_thickness * scale,
		};
		const ui::vg_convex_paint_t active_key_paint{
			.fill_color_a = theme.color_accent_green,
			.fill_color_b = theme.color_accent_green,
			.aa_thickness = theme.aa_thickness * scale,
		};
		auto keyframe = std::lower_bound(keyframe_begin, keyframe_end, first_frame);

		for (; keyframe != keyframe_end && *keyframe <= last_frame; ++keyframe)
		{
			const u32  frame	 = *keyframe;
			const bool at_cursor = frame == panel._timeline_cursor_frame;
			const f32  key_size	 = at_cursor ? base_key_size + 0.75f * scale : base_key_size;
			const f32  x		 = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(frame) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME) * scale;

			const vec2f_t path[4] = {
				{x, center_y - key_size},
				{x + key_size, center_y},
				{x, center_y + key_size},
				{x - key_size, center_y},
			};
			canvas.add_convex({path, 4}, at_cursor ? active_key_paint : key_paint, state, draw_order);
		}
	}

	void editor_panel_animation_t::draw_timeline_cursor_body(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_panel_animation_t& panel	   = *static_cast<editor_panel_animation_t*>(user_data);
		const ui::layout_tree_t&		tree	   = panel._ui->get_tree();
		const ui::layout_out_t&			out		   = tree.out(id);
		const ui::layout_in_t&			body_in	   = tree.in_const(panel._left_pane_bottom_right_body);
		const editor_theme_t&			theme	   = editor_theme_t::get();
		const f32						scale	   = ui::get_valid_scale(panel._ui->get_ui_scale());
		const u32						draw_order = tree.draw_order(id);
		ui::ui_render_state_t			state	   = {};
		state.pipeline							   = paint.get_pipelines().default_pipeline;

		canvas.push_clip(out.clip, ui::clip_mode_e::scissor_rect);

		const f32 clip_end_x = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + static_cast<f32>(panel._timeline_frame_count - 1u) * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + body_in.scroll_offset.x) * scale;

		if (clip_end_x < out.pos.x + out.size.x)
		{
			const vec4f_t dim_color = {0.0f, 0.0f, 0.0f, 0.35f};

			canvas.add_rect({clip_end_x, out.pos.y}, out.pos + out.size, {.fill_color_a = dim_color, .fill_color_b = dim_color}, state, draw_order);
			canvas.add_line({clip_end_x, out.pos.y}, {clip_end_x, out.pos.y + out.size.y}, {.color = theme.color_outline_light, .thickness = scale}, state, draw_order);
		}

		if (panel._selected_event != UINT32_MAX && panel._selected_event < panel._events.size())
		{
			const f32 event_x	  = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + panel._events[panel._selected_event].time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + body_in.scroll_offset.x) * scale;
			vec4f_t	  guide_color = theme.color_accent0_light;
			guide_color.w		  = 0.45f;

			canvas.add_line({event_x, out.pos.y}, {event_x, out.pos.y + out.size.y}, {.color = guide_color, .thickness = scale}, state, draw_order);
		}

		const f32 x			= out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + panel._cursor_time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + body_in.scroll_offset.x) * scale;
		const f32 tint_half = 6.0f * scale;

		canvas.add_rect({x - tint_half, out.pos.y}, {x + tint_half, out.pos.y + out.size.y}, {.fill_color_a = theme.color_playhead_tint, .fill_color_b = theme.color_playhead_tint}, state, draw_order);

		const ui::vg_line_paint_t line_paint{
			.color		  = theme.color_accent_green,
			.thickness	  = ANIMATION_VIEWER_TIMELINE_CURSOR_WIDTH * scale,
			.aa_thickness = theme.aa_thickness * scale,
		};

		canvas.add_line({x, out.pos.y}, {x, out.pos.y + out.size.y}, line_paint, state, draw_order);
		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_panel_animation_t::on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		if (action == editor_asset_action_e::metadata_changed)
		{
			if (std::find(asset_ids.begin(), asset_ids.end(), panel._data.target_skeleton) == asset_ids.end())
				return;

			const resource_handle_t previous_mesh = panel._preview_skeleton.preview_mesh;

			if (!editor_asset_io_t::load_editor_metadata(panel._data.target_skeleton, panel._preview_skeleton))
				return;

			if (previous_mesh == panel._preview_skeleton.preview_mesh)
				return;

			world_t& world = editor_world_controller_t::get().get_editor_world(panel._world)->get_world();

			if (panel._is_playing)
			{
				if (const auto* player = world.get_component_table<component_system_animation_player_t>().find_as_const<component_system_animation_player_t>(panel._display_entity))
					panel._cursor_time = player->sample_time;
			}

			panel.create_display_entity();

			auto& player	= world.get_component_table<component_animation_player_t>().get_as<component_animation_player_t>(panel._display_entity);
			player.is_scrub = true;
			world.tick_animation_logic(0.0f);
			player.is_scrub = !panel._is_playing;
			return;
		}

		if (action != editor_asset_action_e::deleted)
			return;

		bool animation_deleted = false;

		for (size_t i = 0; i < asset_ids.size; ++i)
		{
			if (asset_ids.data[i] == panel._animation_guid)
			{
				animation_deleted = true;
				break;
			}
		}

		if (!animation_deleted)
			return;

		editor_command_animation_events_edit_t::cancel(panel);
		editor_command_system_t::get().clear_user_data(&panel);

		panel._animation_guid = NULL_SID;
		panel._asset_name.resize(0);
		panel.set_sub_item_id(NULL_SID);

		editor_surface_controller_t::get().request_close_panel(&panel);
	}

	void editor_panel_animation_t::on_data_edit_submitted(void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		if (panel._animation.preview_skeleton != panel._data.target_skeleton)
		{
			panel.finish_event_edit();

			if (!editor_command_animation_events_edit_t::begin(panel))
			{
				panel._data.target_skeleton = panel._animation.preview_skeleton;
				panel.refresh_data_reflection();
				return;
			}

			panel._animation.preview_skeleton = panel._data.target_skeleton;
			editor_command_animation_events_edit_t::submit(panel, "Edit Animation Preview", false);
			panel.refresh_preview_skeleton();
			panel.create_display_entity();
			return;
		}

		panel.update_animation_player();
	}

	void editor_panel_animation_t::on_pane_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		const ui::layout_out_t&	  out	= panel._ui->get_tree().out(panel._root);

		panel._pane_split = math::clamp((pos.x - out.pos.x) / out.size.x, ANIMATION_VIEWER_PANE_SPLIT_MIN, ANIMATION_VIEWER_PANE_SPLIT_MAX);
		panel.apply_pane_splits();
	}

	void editor_panel_animation_t::on_left_pane_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		const ui::layout_out_t&	  out	= panel._ui->get_tree().out(panel._left_pane);

		panel._left_pane_split = math::clamp((pos.y - out.pos.y) / out.size.y, ANIMATION_VIEWER_LEFT_PANE_SPLIT_MIN, ANIMATION_VIEWER_LEFT_PANE_SPLIT_MAX);
		panel.apply_pane_splits();
	}

	void editor_panel_animation_t::on_left_pane_bottom_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		const ui::layout_out_t&	  out	= panel._ui->get_tree().out(panel._left_pane_bottom);

		panel._left_pane_bottom_split = math::clamp((pos.x - out.pos.x) / out.size.x, ANIMATION_VIEWER_LEFT_PANE_BOTTOM_SPLIT_MIN, ANIMATION_VIEWER_LEFT_PANE_BOTTOM_SPLIT_MAX);
		panel.apply_pane_splits();
	}

	void editor_panel_animation_t::on_left_pane_bottom_scroll_sync(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_panel_animation_t& panel			= *static_cast<editor_panel_animation_t*>(user_data);
		ui::layout_tree_t&		  tree			= ui.get_tree();
		const ui::layout_in_t&	  right_body_in = tree.in_const(panel._left_pane_bottom_right_body);

		if (tree.in_const(panel._left_pane_bottom_left_body).scroll_offset.y != right_body_in.scroll_offset.y)
			tree.in(panel._left_pane_bottom_left_body).scroll_offset.y = right_body_in.scroll_offset.y;

		if (tree.in_const(panel._left_pane_bottom_right_toolbar).scroll_offset.x != right_body_in.scroll_offset.x)
			tree.in(panel._left_pane_bottom_right_toolbar).scroll_offset.x = right_body_in.scroll_offset.x;

		if (panel._refresh_event_fields)
			panel.refresh_event_fields();

		const ui::widget_id_t pressed = ui.get_input().is_pressed(ui::mouse_button_e::left);

		panel._scrubbing		   = panel._scrubbing && (pressed == panel._left_pane_bottom_right_toolbar || pressed == panel._left_pane_bottom_right_body);
		panel._scrub_label_opacity = math::lerp(panel._scrub_label_opacity, panel._scrubbing ? 1.0f : 0.0f, 1.0f - std::exp(-14.0f * dt_seconds));

		const editor_theme_t& theme	   = editor_theme_t::get();
		const f32			  scale	   = ui::get_valid_scale(ui.get_ui_scale());
		const f32			  cursor_x = ANIMATION_VIEWER_TIMELINE_PADDING + panel._cursor_time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + right_body_in.scroll_offset.x;

		if (panel._scrubbing || panel._scrub_label_opacity > 0.001f)
		{
			char seconds_text[32] = {};

			std::snprintf(seconds_text, sizeof(seconds_text), "%.2f (s)", panel._cursor_time);
			ui.set_widget_text(panel._scrub_seconds_label, seconds_text);
		}

		ui.get_paint().def(panel._scrub_seconds_label).text.color.w = theme.color_text0.w * panel._scrub_label_opacity;

		ui::vg_rect_paint_t& frame_rect = ui.get_paint().def(panel._scrub_seconds_frame).rect;

		frame_rect.fill_color_a.w  = theme.color_frame.w * panel._scrub_label_opacity;
		frame_rect.fill_color_b.w  = theme.color_frame.w * panel._scrub_label_opacity;
		frame_rect.outline_color.w = theme.color_outline_light.w * panel._scrub_label_opacity;

		ui::layout_in_t& frame_in		 = tree.in(panel._scrub_seconds_frame);
		const f32		 available_width = tree.out(panel._left_pane_bottom_right).size.x / scale;
		const f32		 frame_width	 = tree.out(panel._scrub_seconds_frame).size.x / scale;

		frame_in.pos_value = {math::clamp(cursor_x + ANIMATION_VIEWER_TIMELINE_CURSOR_HEAD_WIDTH, 0.0f, math::max(0.0f, available_width - frame_width)), theme.item_area_height + theme.item_height + theme.item_spacing};

		if (!panel._is_playing || panel._display_entity == NULL_ENTITY_ID)
			return;

		const world_t&							   world				   = editor_world_controller_t::get().get_editor_world(panel._world)->get_world();
		const component_system_animation_player_t* system_animation_player = world.get_component_table(type_id_t<component_system_animation_player_t>::value).find_as_const<component_system_animation_player_t>(panel._display_entity);
		const animation_runtime_t*				   animation			   = resource_manager_t::get().find_runtime<animation_runtime_t>(panel._animation_guid);

		if (system_animation_player == nullptr || animation == nullptr || animation->duration <= 0.0f)
			return;

		const f32 frame = math::round(system_animation_player->sample_time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE);

		panel.set_timeline_cursor_frame(static_cast<u32>(math::clamp(frame, 0.0f, static_cast<f32>(panel._timeline_frame_count - 1u))));
		panel._cursor_time = system_animation_player->sample_time;
		panel.update_timecode_label();
	}

	void editor_panel_animation_t::on_play_pressed(bool toggled, void* user_data)
	{
		static_cast<editor_panel_animation_t*>(user_data)->set_playing(toggled);
	}

	void editor_panel_animation_t::on_timeline_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left && btn != ui::mouse_button_e::right)
			return;

		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		const u32				  event = panel.get_event_at_position(pos);

		router.set_focus(id, false);

		if (btn == ui::mouse_button_e::right)
		{
			panel.set_playing(false);

			if (event != UINT32_MAX)
				panel.select_event(event);

			panel.open_event_menu(pos, event != UINT32_MAX);
			return;
		}

		panel.select_event(event);
		panel.set_playing(false);
		panel._scrubbing = event == UINT32_MAX;

		if (event != UINT32_MAX)
		{
			panel.set_timeline_cursor_frame(static_cast<u32>(math::round(panel._events[event].time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE)));
			panel._cursor_time = panel._events[event].time;
			panel.update_animation_player();
		}
		else
			panel.set_timeline_cursor_from_position(pos);
	}

	void editor_panel_animation_t::on_timeline_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		if (router.is_pressed(ui::mouse_button_e::left) != id)
			return;

		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		panel._scrubbing				= true;
		panel.set_playing(false);
		panel.set_timeline_cursor_from_position(pos);
	}

	void editor_panel_animation_t::on_timeline_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);
		panel._left_pane_bottom_scrollbar.scroll_y(delta);
	}

	void editor_panel_animation_t::apply_events(vector_t<animation_event_def_t>&& events, u32 selected_event, resource_handle_t preview_skeleton)
	{
		if (_event_menu_open)
			editor_action_menu_controller_t::find(*_ui)->close_action_menu();

		const bool preview_changed = _animation.preview_skeleton != preview_skeleton;

		_animation.preview_skeleton = preview_skeleton;
		_event_expanded.resize(events.size(), false);
		_events				  = std::move(events);
		_selected_event		  = selected_event;
		_refresh_event_fields = true;

		if (preview_changed)
		{
			_data.target_skeleton = preview_skeleton;
			refresh_data_reflection();
			refresh_preview_skeleton();
			create_display_entity();
		}
	}

	void editor_panel_animation_t::select_event(u32 event_index)
	{
		finish_event_edit();
		_selected_event = event_index;
		refresh_event_selection();
	}

	void editor_panel_animation_t::clear_event_items()
	{
		for (event_item_t* item : _event_items)
		{
			item->reflection.uninit();
			item->fold.uninit();

			delete item;
		}

		_event_items.resize(0);
	}

	void editor_panel_animation_t::refresh_event_selection()
	{
		for (event_item_t* item : _event_items)
			item->fold.set_card_selected(item->index == _selected_event);
	}

	void editor_panel_animation_t::refresh_event_fields()
	{
		clear_event_items();
		_event_expanded.resize(_events.size(), false);
		_event_items.reserve(_events.size());

		ui::layout_tree_t& tree			  = _ui->get_tree();
		char			   count_text[16] = {};

		std::snprintf(count_text, sizeof(count_text), "%zu", _events.size());
		_events_fold.set_badge_text(count_text);

		for (u32 index = 0; index < _events.size(); ++index)
		{
			event_item_t* item			 = new event_item_t{};
			char		  badge_text[32] = {};

			item->owner = this;
			item->index = index;
			item->data	= _events[index];

			const char* event_name = item->data.name[0] != '\0' ? item->data.name : "Event";

			std::snprintf(badge_text, sizeof(badge_text), "%.2fs", item->data.time);

			item->fold.init(*_ui,
							_event_list,
							{
								.label				 = event_name,
								.badge				 = badge_text,
								.on_pressed			 = on_event_pressed,
								.on_fold_changed	 = on_event_fold_changed,
								.user_data			 = item,
								.folded				 = !_event_expanded[index],
								.remove_button		 = true,
								.card_style			 = true,
								.card_selected		 = index == _selected_event,
								.card_accent_diamond = true,
								.card_accent_rail	 = false,
								.badge_pill			 = false,
							});

			_ui->get_input().set_listener(item->fold.get_remove_button(), {.on_click = on_event_remove_pressed, .user_data = item});

			ui::layout_in_t& body_in = tree.in(item->fold.get_body());
			void*			 object	 = &item->data;

			body_in.child_spacing = 0.0f;
			body_in.child_margins = {0.0f, 0.0f, 0.0f, 0.0f};
			item->reflection.init(*_ui,
								  item->fold.get_body(),
								  {
									  .callbacks = {.edit_begin = on_event_edit_begin, .edited = on_event_edited, .edit_submitted = on_event_edit_submitted, .user_data = item},
									  .objects	 = {.data = &object, .size = 1},
									  .type_id	 = type_id_t<animation_event_def_t>::value,
								  });
			_event_items.push_back(item);
		}

		refresh_event_selection();

		if (_animation_guid == NULL_SID || _events.size() == MAX_CLIP_EVENTS)
			tree.in(_add_event_button.get_root()).flags |= ui::wf_disabled;
		else
			tree.in(_add_event_button.get_root()).flags &= ~ui::wf_disabled;

		if (_events.empty())
			tree.in(_clear_events_button.get_root()).flags |= ui::wf_disabled;
		else
			tree.in(_clear_events_button.get_root()).flags &= ~ui::wf_disabled;

		_play_button.set_disabled(_animation_guid == NULL_SID);
		_reset_button.set_disabled(_animation_guid == NULL_SID);
		_refresh_event_fields = false;
	}

	void editor_panel_animation_t::on_event_pressed(void* user_data)
	{
		const event_item_t& item = *static_cast<event_item_t*>(user_data);

		item.owner->select_event(item.index);
	}

	void editor_panel_animation_t::on_event_fold_changed(bool folded, void* user_data)
	{
		const event_item_t& item = *static_cast<event_item_t*>(user_data);

		item.owner->_event_expanded[item.index] = !folded;
	}

	void editor_panel_animation_t::on_event_remove_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		const event_item_t&		  item	= *static_cast<event_item_t*>(user_data);
		editor_panel_animation_t& panel = *item.owner;

		router.set_focus(panel._root, false);
		panel.select_event(item.index);
		panel.delete_event();
	}

	void editor_panel_animation_t::on_events_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		router.set_focus(panel._root, false);
		panel.finish_event_edit();

		if (id == panel._clear_events_button.get_root())
		{
			if (!editor_command_animation_events_edit_t::begin(panel))
				return;

			panel._events.resize(0);
			panel._event_expanded.resize(0);
			panel._selected_event = UINT32_MAX;
			editor_command_animation_events_edit_t::submit(panel, "Clear Animation Events", false);
			panel._refresh_event_fields = true;
			return;
		}

		const f32 time = panel._events.empty() ? 0.0f : panel.get_available_event_time(panel._events.back().time);

		if (time < 0.0f)
			return;

		panel.set_timeline_cursor_frame(static_cast<u32>(math::round(time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE)));
		panel._cursor_time = time;
		panel.add_event();
	}

	f32 editor_panel_animation_t::get_available_event_time(f32 time) const
	{
		const u32 max_offset = static_cast<u32>(_events.size()) + 1;

		for (u32 offset = 1; offset <= max_offset; ++offset)
		{
			const f32 delta	 = static_cast<f32>(offset) * ANIMATION_VIEWER_EVENT_GRANULARITY;
			const f32 after	 = time + delta;
			const f32 before = time - delta;

			if (after <= _duration && is_event_time_available(after))
				return after;

			if (before >= 0.0f && is_event_time_available(before))
				return before;
		}

		return -1.0f;
	}

	bool editor_panel_animation_t::is_event_time_available(f32 time, u32 ignored_event) const
	{
		const i32 tick = static_cast<i32>(math::round(time / ANIMATION_VIEWER_EVENT_GRANULARITY));

		for (u32 index = 0; index < _events.size(); ++index)
		{
			if (index != ignored_event && static_cast<i32>(math::round(_events[index].time / ANIMATION_VIEWER_EVENT_GRANULARITY)) == tick)
				return false;
		}

		return true;
	}

	u32 editor_panel_animation_t::get_event_at_position(const vec2f_t& position) const
	{
		const ui::layout_tree_t& tree = _ui->get_tree();
		const ui::layout_out_t&	 out  = tree.out(_left_pane_bottom_right_toolbar);
		const rectf_t			 bounds{out.pos.x, out.pos.y, out.size.x, out.size.y};

		if (!bounds.contains(position))
			return UINT32_MAX;

		const f32 scale			   = ui::get_valid_scale(_ui->get_ui_scale());
		const f32 scroll		   = tree.in_const(_left_pane_bottom_right_body).scroll_offset.x;
		const f32 ruler_bottom	   = out.pos.y + editor_theme_t::get().item_area_height * scale;
		const f32 center_y		   = ruler_bottom + (out.pos.y + out.size.y - ruler_bottom) * 0.5f;
		u32		  nearest		   = UINT32_MAX;
		f32		  nearest_distance = (ANIMATION_VIEWER_EVENT_SIZE + 3.0f) * scale;

		for (u32 index = 0; index < _events.size(); ++index)
		{
			const f32 x		   = out.pos.x + (ANIMATION_VIEWER_TIMELINE_PADDING + _events[index].time * ANIMATION_VIEWER_TIMELINE_FRAME_RATE * ANIMATION_VIEWER_TIMELINE_PIXELS_PER_FRAME + scroll) * scale;
			const f32 distance = math::abs(position.x - x) + math::abs(position.y - center_y);

			if (distance <= nearest_distance)
			{
				nearest_distance = distance;
				nearest			 = index;
			}
		}

		return nearest;
	}

	void editor_panel_animation_t::add_event()
	{
		finish_event_edit();

		if (_events.size() == MAX_CLIP_EVENTS || !is_event_time_available(_cursor_time) || !editor_command_animation_events_edit_t::begin(*this))
			return;

		_events.push_back({.name = "Event", .time = _cursor_time});
		_event_expanded.push_back(true);
		_selected_event = static_cast<u32>(_events.size() - 1);
		editor_command_animation_events_edit_t::submit(*this, "Add Animation Event", false);
		_refresh_event_fields = true;
	}

	void editor_panel_animation_t::duplicate_event()
	{
		if (_selected_event == UINT32_MAX || _events.size() == MAX_CLIP_EVENTS)
			return;

		finish_event_edit();

		const f32 duplicate_time = get_available_event_time(_events[_selected_event].time);

		if (duplicate_time < 0.0f || !editor_command_animation_events_edit_t::begin(*this))
			return;

		animation_event_def_t event = _events[_selected_event];

		event.time = duplicate_time;
		_events.push_back(event);
		_event_expanded.push_back(true);
		_selected_event = static_cast<u32>(_events.size() - 1);
		editor_command_animation_events_edit_t::submit(*this, "Duplicate Animation Event", false);
		_refresh_event_fields = true;
	}

	void editor_panel_animation_t::delete_event()
	{
		if (_selected_event == UINT32_MAX)
			return;

		finish_event_edit();

		if (!editor_command_animation_events_edit_t::begin(*this))
			return;

		_events.erase(_events.begin() + _selected_event);
		_event_expanded.erase(_event_expanded.begin() + _selected_event);
		_selected_event = UINT32_MAX;
		editor_command_animation_events_edit_t::submit(*this, "Delete Animation Event", false);
		_refresh_event_fields = true;
	}

	void editor_panel_animation_t::on_event_edit_begin(void* user_data)
	{
		const event_item_t&		  item	= *static_cast<event_item_t*>(user_data);
		editor_panel_animation_t& panel = *item.owner;

		panel.select_event(item.index);
		editor_command_animation_events_edit_t::begin(panel);
	}

	void editor_panel_animation_t::on_event_edited(void* user_data)
	{
		event_item_t&			  item	= *static_cast<event_item_t*>(user_data);
		editor_panel_animation_t& panel = *item.owner;

		if (!panel._edit_previous_stream)
			return;

		item.data.time = math::clamp(item.data.time, 0.0f, panel._duration);

		if (!panel.is_event_time_available(item.data.time, item.index))
			item.data.time = panel._events[item.index].time;

		panel._events[item.index] = item.data;

		const char* event_name	   = item.data.name[0] != '\0' ? item.data.name : "Event";
		char		badge_text[32] = {};

		std::snprintf(badge_text, sizeof(badge_text), "%.2fs", item.data.time);
		item.fold.set_text(event_name);
		item.fold.set_badge_text(badge_text);
	}

	void editor_panel_animation_t::on_event_edit_submitted(void* user_data)
	{
		const event_item_t& item = *static_cast<event_item_t*>(user_data);

		on_event_edited(user_data);
		item.owner->finish_event_edit();
	}

	void editor_panel_animation_t::finish_event_edit()
	{
		if (!_edit_previous_stream)
			return;

		editor_command_animation_events_edit_t::submit(*this, "Edit Animation Event", false);
	}

	void editor_panel_animation_t::open_event_menu(const vec2f_t& position, bool on_event)
	{
		static const editor_action_menu_row_desc_t add_actions[] = {
			{
				.text	 = "Add Event",
				.command = ANIMATION_VIEWER_ADD_EVENT,
			},
		};
		static const editor_action_menu_row_desc_t event_actions[] = {
			{
				.text	  = "Duplicate",
				.shortcut = "CTRL+D",
				.command  = ANIMATION_VIEWER_DUPLICATE_EVENT,
			},
			{
				.text	  = "Delete",
				.shortcut = "X / DEL",
				.command  = ANIMATION_VIEWER_DELETE_EVENT,
			},
		};

		static const editor_action_menu_row_desc_t full_add_actions[] = {
			{
				.text	  = "Add Event",
				.command  = ANIMATION_VIEWER_ADD_EVENT,
				.disabled = true,
			},
		};
		static const editor_action_menu_row_desc_t full_event_actions[] = {
			{
				.text	  = "Duplicate",
				.shortcut = "CTRL+D",
				.command  = ANIMATION_VIEWER_DUPLICATE_EVENT,
				.disabled = true,
			},
			{
				.text	  = "Delete",
				.shortcut = "X / DEL",
				.command  = ANIMATION_VIEWER_DELETE_EVENT,
			},
		};

		const bool full = _events.size() == MAX_CLIP_EVENTS;

		editor_action_menu_controller_t::find(*_ui)->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = on_event ? (full ? full_event_actions : event_actions) : (full ? full_add_actions : add_actions),
			.command_fn		   = on_event_menu_action,
			.command_user_data = this,
			.closed_fn		   = [](void* user_data) { static_cast<editor_panel_animation_t*>(user_data)->_event_menu_open = false; },
			.closed_user_data  = this,
			.pos			   = position,
			.row_count		   = static_cast<u16>(on_event ? 2 : 1),
		});
		_event_menu_open = true;
	}

	void editor_panel_animation_t::on_event_menu_action(u16 action, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		switch (action)
		{
		case ANIMATION_VIEWER_ADD_EVENT:
			panel.add_event();
			break;
		case ANIMATION_VIEWER_DUPLICATE_EVENT:
			panel.duplicate_event();
			break;
		case ANIMATION_VIEWER_DELETE_EVENT:
			panel.delete_event();
			break;
		}
	}

	void editor_panel_animation_t::on_timeline_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		if (ev.action != ui::key_action_e::press || panel._selected_event == UINT32_MAX || router.is_popup_scope_active())
			return;

		const bool ctrl = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (ev.key == static_cast<u16>(input_code_e::key_delete) || (!ctrl && ev.key == static_cast<u16>(input_code_e::key_x)))
			panel.delete_event();
		else if (ev.key == static_cast<u16>(input_code_e::key_d) && ctrl)
			panel.duplicate_event();
	}

	void editor_panel_animation_t::on_reset_pressed(bool toggled, void* user_data)
	{
		editor_panel_animation_t& panel = *static_cast<editor_panel_animation_t*>(user_data);

		panel.set_playing(false);
		panel.set_timeline_cursor_frame(0);

		if (panel._display_entity != NULL_ENTITY_ID)
		{
			world_t&							 world	= editor_world_controller_t::get().get_editor_world(panel._world)->get_world();
			component_system_animation_player_t* player = world.get_component_table(type_id_t<component_system_animation_player_t>::value).find_as<component_system_animation_player_t>(panel._display_entity);

			if (player != nullptr)
				player->sample_time = 0.0f;
		}
	}

	panel_animation_data_reflection_t::panel_animation_data_reflection_t()
	{
		reflection_registry_t::get().register_type({
			.name		  = "panel_animation_data_t",
			.display_name = "Animation",
			.fields =
				{
					{
						.name		  = "in_place",
						.display_name = "In Place",
						.offset		  = offsetof(panel_animation_data_t, in_place),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{.name		   = "target_skeleton",
					 .display_name = "Target Skeleton",
					 .sub_type_id  = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SKELETON,
					 .offset	   = offsetof(panel_animation_data_t, target_skeleton),
					 .size		   = sizeof(resource_handle_t),
					 .type		   = reflected_value_type_e::u64},
					{
						.name			   = "speed_multiplier",
						.display_name	   = "Speed Multiplier",
						.offset			   = offsetof(panel_animation_data_t, speed_multiplier),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = 0.0f,
						.max_clamp		   = 10.0f,
						.clamp_granularity = 0.1f,
						.type			   = reflected_value_type_e::f32,
					},
				},
			.type_id   = type_id_t<panel_animation_data_t>::value,
			.size	   = sizeof(panel_animation_data_t),
			.alignment = alignof(panel_animation_data_t),
		});
	}
}
