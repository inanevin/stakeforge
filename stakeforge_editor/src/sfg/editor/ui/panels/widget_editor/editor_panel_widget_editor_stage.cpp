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
#include "editor/editor_renderer.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>

#include <cstdio>
#include <cstring>

namespace sfg
{
	namespace
	{
#define WIDGET_STAGE_SNAP_STEP	 16.0f
#define WIDGET_STAGE_HANDLE_HALF 4.0f
#define WIDGET_STAGE_HANDLE_HIT	 7.0f

		const editor_dropdown_item_t ASPECT_ITEMS[] = {
			{.text = "16:9 1920x1080", .value = static_cast<u64>(widget_stage_aspect_e::hd_1080p)},
			{.text = "16:9 1280x720", .value = static_cast<u64>(widget_stage_aspect_e::hd_720p)},
			{.text = "16:10 1920x1200", .value = static_cast<u64>(widget_stage_aspect_e::widescreen_16_10)},
			{.text = "4:3 1280x960", .value = static_cast<u64>(widget_stage_aspect_e::standard_4_3)},
			{.text = "21:9 2560x1080", .value = static_cast<u64>(widget_stage_aspect_e::ultrawide_21_9)},
			{.text = "9:16 1080x1920", .value = static_cast<u64>(widget_stage_aspect_e::portrait_9_16)},
			{.text = "1:1 1024x1024", .value = static_cast<u64>(widget_stage_aspect_e::square_1024)},
		};

		const editor_dropdown_item_t ZOOM_ITEMS[] = {
			{.text = "Fit", .value = 0},
			{.text = "25%", .value = 25},
			{.text = "50%", .value = 50},
			{.text = "75%", .value = 75},
			{.text = "100%", .value = 100},
			{.text = "150%", .value = 150},
			{.text = "200%", .value = 200},
		};

		f32 snap_value(f32 v, bool enabled)
		{
			if (!enabled)
				return v;

			return math::floor(v / WIDGET_STAGE_SNAP_STEP + 0.5f) * WIDGET_STAGE_SNAP_STEP;
		}

		void draw_dashed_line(ui::vg_canvas_t& canvas, const vec2f_t& p0, const vec2f_t& p1, const vec4f_t& color, const ui::ui_render_state_t& state, u32 draw_order)
		{
			const vec2f_t delta	 = p1 - p0;
			const f32	  length = math::sqrt(delta.x * delta.x + delta.y * delta.y);

			if (length <= 0.5f)
				return;

			const vec2f_t		dir	 = {delta.x / length, delta.y / length};
			const f32			dash = 5.0f;
			const f32			gap	 = 4.0f;
			ui::vg_line_paint_t lp	 = {.color = color, .thickness = 1.0f};

			for (f32 d = 0.0f; d < length; d += dash + gap)
			{
				const f32	  d_end = math::min(d + dash, length);
				const vec2f_t a		= {p0.x + dir.x * d, p0.y + dir.y * d};
				const vec2f_t b		= {p0.x + dir.x * d_end, p0.y + dir.y * d_end};
				canvas.add_line(a, b, lp, state, draw_order);
			}
		}
	}

	void editor_panel_widget_editor_t::init_stage_pane(ui::ui_context& ui)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_stage_toolbar = ui.allocate_widget();
		ui.set_widget_debug_name(_stage_toolbar, "widget_stage_toolbar");
		tree.attach(_mid_pane, _stage_toolbar);

		ui::layout_in_t& tb_in = tree.in(_stage_toolbar);
		tb_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		tb_in.size_mode_y	   = ui::axis_mode_e::fixed;
		tb_in.size_value	   = {1.0f, theme.item_area_height + 2.0f};
		tb_in.flow			   = ui::flow_e::row;
		tb_in.child_spacing	   = theme.item_spacing;
		tb_in.child_margins	   = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		paint.set_rect(_stage_toolbar,
					   {
						   .fill_color_a	  = theme.color_frame_light,
						   .fill_color_b	  = theme.color_frame_light,
						   .outline_color	  = theme.color_editor_border,
						   .outline_thickness = theme.outline_thickness,
					   });

		_aspect_dropdown.init(ui,
							  _stage_toolbar,
							  {
								  .items	   = ASPECT_ITEMS,
								  .selected	   = on_aspect_get_selected,
								  .pressed	   = on_aspect_selected,
								  .user_data   = this,
								  .item_count  = static_cast<u16>(std::size(ASPECT_ITEMS)),
								  .width	   = editor_dropdown_width_e::fixed,
								  .pos_y	   = editor_dropdown_pos_y_e::center,
								  .fixed_width = 128.0f,
							  });

		_zoom_dropdown.init(ui,
							_stage_toolbar,
							{
								.items		 = ZOOM_ITEMS,
								.selected	 = on_zoom_get_selected,
								.pressed	 = on_zoom_selected,
								.user_data	 = this,
								.item_count	 = static_cast<u16>(std::size(ZOOM_ITEMS)),
								.width		 = editor_dropdown_width_e::fixed,
								.pos_y		 = editor_dropdown_pos_y_e::center,
								.fixed_width = 62.0f,
							});

		_backdrop_button.init(ui,
							  _stage_toolbar,
							  {
								  .text	  = "Backdrop",
								  .width  = {.mode = editor_widget_width_e::fixed, .value = 78.0f},
								  .height = theme.item_height,
								  .style  = editor_widget_button_style_e::normal,
							  });

		ui::layout_in_t& bg_btn_in = tree.in(_backdrop_button.get_root());
		bg_btn_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		bg_btn_in.pos_value.y	   = 0.5f;
		bg_btn_in.anchor_y		   = ui::anchor_e::center;

		ui::listener_bundle_t bg_listener = {};
		bg_listener.on_click			  = on_backdrop_click;
		bg_listener.user_data			  = this;
		ui.get_input().set_listener(_backdrop_button.get_root(), bg_listener);

		_guides_button.init(ui,
							_stage_toolbar,
							{
								.icon			= ICON_FRAME_DOTTED,
								.tooltip		= "Toggle Guides & Grid",
								.on_clicked		= on_guides_toggled,
								.user_data		= this,
								.size			= theme.item_height,
								.icon_size		= theme.icon_default_px_size,
								.style			= editor_icon_button_style_e::toolbar_accent,
								.toggle_enabled = true,
								.toggled		= _show_guides,
							});

		ui::layout_in_t& guides_in = tree.in(_guides_button.get_root());
		guides_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		guides_in.pos_value.y	   = 0.5f;
		guides_in.anchor_y		   = ui::anchor_e::center;

		_snap_button.init(ui,
						  _stage_toolbar,
						  {
							  .icon			  = ICON_MAGNET,
							  .tooltip		  = "Toggle Grid Snap (16px)",
							  .on_clicked	  = on_snap_toggled,
							  .user_data	  = this,
							  .size			  = theme.item_height,
							  .icon_size	  = theme.icon_default_px_size,
							  .style		  = editor_icon_button_style_e::toolbar_accent,
							  .toggle_enabled = true,
							  .toggled		  = _snap_enabled,
						  });

		ui::layout_in_t& snap_in = tree.in(_snap_button.get_root());
		snap_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		snap_in.pos_value.y		 = 0.5f;
		snap_in.anchor_y		 = ui::anchor_e::center;

		const ui::widget_id_t spacer = ui.allocate_widget();
		ui.set_widget_debug_name(spacer, "widget_stage_toolbar_spacer");
		tree.attach(_stage_toolbar, spacer);
		tree.in(spacer).size_mode_x = ui::axis_mode_e::fill;
		tree.in(spacer).size_mode_y = ui::axis_mode_e::fixed;
		tree.in(spacer).size_value	= {1.0f, 1.0f};

		_design_button.init(ui,
							_stage_toolbar,
							{
								.text	= "Design",
								.width	= {.mode = editor_widget_width_e::fixed, .value = 58.0f},
								.height = theme.item_height,
								.style	= editor_widget_button_style_e::accent_subtle,
							});

		ui::layout_in_t& design_in = tree.in(_design_button.get_root());
		design_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		design_in.pos_value.y	   = 0.5f;
		design_in.anchor_y		   = ui::anchor_e::center;

		ui::listener_bundle_t design_listener = {};
		design_listener.on_click			  = on_design_mode_click;
		design_listener.user_data			  = this;
		ui.get_input().set_listener(_design_button.get_root(), design_listener);

		_preview_button.init(ui,
							 _stage_toolbar,
							 {
								 .text	 = "Preview",
								 .width	 = {.mode = editor_widget_width_e::fixed, .value = 60.0f},
								 .height = theme.item_height,
								 .style	 = editor_widget_button_style_e::normal,
							 });

		ui::layout_in_t& preview_in = tree.in(_preview_button.get_root());
		preview_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		preview_in.pos_value.y		= 0.5f;
		preview_in.anchor_y			= ui::anchor_e::center;

		ui::listener_bundle_t preview_listener = {};
		preview_listener.on_click			   = on_preview_mode_click;
		preview_listener.user_data			   = this;
		ui.get_input().set_listener(_preview_button.get_root(), preview_listener);

		_stage_canvas = ui.allocate_widget();
		ui.set_widget_debug_name(_stage_canvas, "widget_stage_canvas");
		tree.attach(_mid_pane, _stage_canvas);

		ui::layout_in_t& canvas_in = tree.in(_stage_canvas);
		canvas_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_focusable;
		canvas_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		canvas_in.size_mode_y	   = ui::axis_mode_e::fill;
		canvas_in.size_value	   = {1.0f, 1.0f};
		canvas_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;

		paint.set_custom(_stage_canvas, on_stage_draw, this);

		ui::listener_bundle_t canvas_listener = {};
		canvas_listener.on_press			  = on_stage_press;
		canvas_listener.on_release			  = on_stage_release;
		canvas_listener.on_hover_move		  = on_stage_hover_move;
		canvas_listener.on_hover_exit		  = on_stage_hover_exit;
		canvas_listener.on_drag_begin		  = on_stage_drag_begin;
		canvas_listener.on_drag				  = on_stage_drag;
		canvas_listener.on_drag_end			  = on_stage_drag_end;
		canvas_listener.on_wheel			  = on_stage_wheel;
		canvas_listener.on_key				  = on_stage_key;
		canvas_listener.user_data			  = this;
		ui.get_input().set_listener(_stage_canvas, canvas_listener);

		refresh_stage_toolbar();
	}

	vec2u16_t editor_panel_widget_editor_t::get_stage_resolution() const
	{
		switch (_aspect_preset)
		{
		case widget_stage_aspect_e::hd_720p:
			return {1280, 720};
		case widget_stage_aspect_e::widescreen_16_10:
			return {1920, 1200};
		case widget_stage_aspect_e::standard_4_3:
			return {1280, 960};
		case widget_stage_aspect_e::ultrawide_21_9:
			return {2560, 1080};
		case widget_stage_aspect_e::portrait_9_16:
			return {1080, 1920};
		case widget_stage_aspect_e::square_1024:
			return {1024, 1024};
		default:
			return {1920, 1080};
		}
	}

	vec4f_t editor_panel_widget_editor_t::compute_stage_rect() const
	{
		const ui::layout_out_t& canvas_out = _ui->get_tree().out(_stage_canvas);
		const vec2u16_t			res		   = get_stage_resolution();
		const f32				res_w	   = static_cast<f32>(res.x);
		const f32				res_h	   = static_cast<f32>(res.y);

		if (canvas_out.size.x <= 8.0f || canvas_out.size.y <= 8.0f || res_w <= 0.0f || res_h <= 0.0f)
			return vec4f_t::zero;

		f32 scale = _stage_zoom;

		if (_zoom_fit)
		{
			const f32 pad	  = 36.0f;
			const f32 avail_w = math::max(16.0f, canvas_out.size.x - pad * 2.0f);
			const f32 avail_h = math::max(16.0f, canvas_out.size.y - pad * 2.0f);
			scale			  = math::min(avail_w / res_w, avail_h / res_h);
		}

		const f32 w = res_w * scale;
		const f32 h = res_h * scale;
		const f32 x = canvas_out.pos.x + (canvas_out.size.x - w) * 0.5f + (_zoom_fit ? 0.0f : _stage_pan.x);
		const f32 y = canvas_out.pos.y + (canvas_out.size.y - h) * 0.5f + (_zoom_fit ? 0.0f : _stage_pan.y);
		return {x, y, w, h};
	}

	vec2f_t editor_panel_widget_editor_t::screen_to_stage(const vec2f_t& screen_pos) const
	{
		const vec4f_t	rect = compute_stage_rect();
		const vec2u16_t res	 = get_stage_resolution();

		if (rect.z <= 0.0f || rect.w <= 0.0f)
			return vec2f_t::zero;

		return {
			(screen_pos.x - rect.x) * (static_cast<f32>(res.x) / rect.z),
			(screen_pos.y - rect.y) * (static_cast<f32>(res.y) / rect.w),
		};
	}

	vec2f_t editor_panel_widget_editor_t::stage_to_screen(const vec2f_t& stage_pos) const
	{
		const vec4f_t	rect = compute_stage_rect();
		const vec2u16_t res	 = get_stage_resolution();

		if (res.x == 0 || res.y == 0)
			return vec2f_t::zero;

		return {
			rect.x + stage_pos.x * (rect.z / static_cast<f32>(res.x)),
			rect.y + stage_pos.y * (rect.w / static_cast<f32>(res.y)),
		};
	}

	sid_t editor_panel_widget_editor_t::hit_test_stage_node(const vec2f_t& stage_pos) const
	{
		if (!_preview_ui_initialized)
			return NULL_SID;

		const ui::layout_tree_t&			tree = _preview_ui.get_tree();
		const span_t<const ui::widget_id_t> dfs	 = tree.get_dfs();

		for (size_t i = dfs.size; i > 0; --i)
		{
			const ui::widget_id_t wid = dfs.data[i - 1];

			if (wid == tree.get_root())
				continue;

			if ((tree.in_const(wid).flags & ui::wf_visible) == 0)
				continue;

			const vec4f_t b = tree.bounds(wid);

			if (stage_pos.x >= b.x && stage_pos.x <= b.x + b.z && stage_pos.y >= b.y && stage_pos.y <= b.y + b.w)
			{
				const sid_t node_guid = find_preview_node_guid(wid);

				if (node_guid != NULL_SID)
					return node_guid;
			}
		}

		return NULL_SID;
	}

	widget_stage_drag_mode_e editor_panel_widget_editor_t::hit_test_selection_handles(const vec2f_t& screen_pos) const
	{
		if (_selected_node_guid == NULL_SID || !_preview_ui_initialized)
			return widget_stage_drag_mode_e::none;

		const ui::widget_id_t wid = find_preview_widget(_selected_node_guid);

		if (wid == NULL_WIDGET)
			return widget_stage_drag_mode_e::none;

		const vec4f_t b	 = _preview_ui.get_tree().bounds(wid);
		const vec2f_t tl = stage_to_screen({b.x, b.y});
		const vec2f_t br = stage_to_screen({b.x + b.z, b.y + b.w});
		const f32	  mx = (tl.x + br.x) * 0.5f;
		const f32	  my = (tl.y + br.y) * 0.5f;

		const std::pair<vec2f_t, widget_stage_drag_mode_e> handles[] = {
			{{tl.x, tl.y}, widget_stage_drag_mode_e::resize_nw},
			{{mx, tl.y}, widget_stage_drag_mode_e::resize_n},
			{{br.x, tl.y}, widget_stage_drag_mode_e::resize_ne},
			{{br.x, my}, widget_stage_drag_mode_e::resize_e},
			{{br.x, br.y}, widget_stage_drag_mode_e::resize_se},
			{{mx, br.y}, widget_stage_drag_mode_e::resize_s},
			{{tl.x, br.y}, widget_stage_drag_mode_e::resize_sw},
			{{tl.x, my}, widget_stage_drag_mode_e::resize_w},
		};

		for (const auto& h : handles)
		{
			if (math::abs(screen_pos.x - h.first.x) <= WIDGET_STAGE_HANDLE_HIT && math::abs(screen_pos.y - h.first.y) <= WIDGET_STAGE_HANDLE_HIT)
				return h.second;
		}

		return widget_stage_drag_mode_e::none;
	}

	void editor_panel_widget_editor_t::refresh_stage_toolbar()
	{
		if (_ui == nullptr || _stage_toolbar == NULL_WIDGET)
			return;

		_aspect_dropdown.refresh_title();
		_zoom_dropdown.refresh_title();
		_guides_button.set_toggled(_show_guides);
		_snap_button.set_toggled(_snap_enabled);
		_design_button.set_style(_preview_mode ? editor_widget_button_style_e::normal : editor_widget_button_style_e::accent_subtle);
		_preview_button.set_style(_preview_mode ? editor_widget_button_style_e::accent_subtle : editor_widget_button_style_e::normal);
	}

	void editor_panel_widget_editor_t::apply_aspect_preset(widget_stage_aspect_e preset)
	{
		_aspect_preset = preset;

		if (_preview_target_id != 0)
			editor_app_t::get().get_renderer().resize_ui_preview_target(_preview_target_id, get_stage_resolution());

		_preview_dirty = true;
		refresh_stage_toolbar();
	}

	void editor_panel_widget_editor_t::set_preview_mode(bool preview_mode)
	{
		if (_preview_mode == preview_mode)
			return;

		_preview_mode  = preview_mode;
		_drag_mode	   = widget_stage_drag_mode_e::none;
		_preview_dirty = true;

		if (!preview_mode && _preview_ui_initialized)
			_preview_ui.on_mouse_move({-1.0f, -1.0f}, false);

		refresh_stage_toolbar();
	}

	void editor_panel_widget_editor_t::handle_stage_press(const vec2f_t& pos, ui::mouse_button_e btn)
	{
		if (_preview_mode)
		{
			_ui->get_input().set_focus(_stage_canvas, false);
			const vec2f_t stage_pos = screen_to_stage(pos);
			_preview_ui.on_mouse_move(stage_pos, true);
			_preview_ui.on_mouse_button(btn, true);
			return;
		}

		if (btn == ui::mouse_button_e::middle)
		{
			_drag_mode = widget_stage_drag_mode_e::pan;
			return;
		}

		if (btn != ui::mouse_button_e::left)
			return;

		const widget_stage_drag_mode_e handle = hit_test_selection_handles(pos);

		if (handle != widget_stage_drag_mode_e::none)
		{
			_drag_mode = handle;
			return;
		}

		const vec2f_t stage_pos = screen_to_stage(pos);
		const sid_t	  hit_guid	= hit_test_stage_node(stage_pos);
		const bool	  ctrl		= process::is_key_down(static_cast<u16>(input_code::key_lctrl)) || process::is_key_down(static_cast<u16>(input_code::key_rctrl));

		if (ctrl && hit_guid != NULL_SID)
			toggle_node_selection(hit_guid, false);
		else
			select_node(hit_guid, false);

		_ui->get_input().set_focus(_stage_canvas, false);
		_drag_mode = hit_guid != NULL_SID ? widget_stage_drag_mode_e::move : widget_stage_drag_mode_e::none;
	}

	void editor_panel_widget_editor_t::handle_stage_release(const vec2f_t& pos, ui::mouse_button_e btn)
	{
		if (_preview_mode)
		{
			const vec2f_t stage_pos = screen_to_stage(pos);
			_preview_ui.on_mouse_move(stage_pos, true);
			_preview_ui.on_mouse_button(btn, false);
			return;
		}

		if (_drag_mode != widget_stage_drag_mode_e::none)
			handle_stage_drag_end();
	}

	void editor_panel_widget_editor_t::handle_stage_move(const vec2f_t& pos)
	{
		const vec2f_t stage_pos = screen_to_stage(pos);

		if (_preview_mode)
		{
			_preview_ui.on_mouse_move(stage_pos, true);
			return;
		}

		if (_drag_mode == widget_stage_drag_mode_e::none)
			_hovered_node_guid = hit_test_stage_node(stage_pos);
	}

	void editor_panel_widget_editor_t::handle_stage_drag_begin(const vec2f_t& pos)
	{
		if (_preview_mode || _drag_mode == widget_stage_drag_mode_e::none || _drag_mode == widget_stage_drag_mode_e::pan)
			return;

		widget_node_def_t* node = _widget_def.find_node(_selected_node_guid);

		if (node == nullptr)
		{
			_drag_mode = widget_stage_drag_mode_e::none;
			return;
		}

		begin_property_edit();
		_drag_start_stage_pos = screen_to_stage(pos);

		const ui::widget_id_t wid = find_preview_widget(_selected_node_guid);

		if (wid != NULL_WIDGET)
		{
			const ui::layout_tree_t& ptree		= _preview_ui.get_tree();
			const ui::widget_id_t	 parent_wid = ptree.node(wid).parent;
			_drag_start_parent_bounds			= parent_wid != NULL_WIDGET ? ptree.bounds(parent_wid) : vec4f_t{0.0f, 0.0f, static_cast<f32>(get_stage_resolution().x), static_cast<f32>(get_stage_resolution().y)};

			if (_drag_mode == widget_stage_drag_mode_e::move)
			{
				const vec4f_t nb = ptree.bounds(wid);

				if (node->layout.pos_mode_x == ui::pos_mode_e::flow)
				{
					node->layout.pos_mode_x	 = ui::pos_mode_e::offset_in_parent;
					node->layout.anchor_x	 = ui::anchor_e::start;
					node->layout.pos_value.x = nb.x - _drag_start_parent_bounds.x;
				}

				if (node->layout.pos_mode_y == ui::pos_mode_e::flow)
				{
					node->layout.pos_mode_y	 = ui::pos_mode_e::offset_in_parent;
					node->layout.anchor_y	 = ui::anchor_e::start;
					node->layout.pos_value.y = nb.y - _drag_start_parent_bounds.y;
				}
			}
		}

		_drag_start_node_pos  = node->layout.pos_value;
		_drag_start_node_size = node->layout.size_value;
	}

	void editor_panel_widget_editor_t::handle_stage_drag(const vec2f_t& pos, const vec2f_t& delta)
	{
		if (_preview_mode)
		{
			_preview_ui.on_mouse_move(screen_to_stage(pos), true);
			return;
		}

		if (_drag_mode == widget_stage_drag_mode_e::pan)
		{
			_zoom_fit = false;
			_stage_pan += delta;
			refresh_stage_toolbar();
			return;
		}

		if (_drag_mode == widget_stage_drag_mode_e::none)
			return;

		widget_node_def_t* node = _widget_def.find_node(_selected_node_guid);

		if (node == nullptr)
			return;

		const vec2f_t cur_stage = screen_to_stage(pos);
		const vec2f_t stage_d	= cur_stage - _drag_start_stage_pos;
		const f32	  parent_w	= math::max(1.0f, _drag_start_parent_bounds.z);
		const f32	  parent_h	= math::max(1.0f, _drag_start_parent_bounds.w);

		if (_drag_mode == widget_stage_drag_mode_e::move)
		{
			if (node->layout.pos_mode_x == ui::pos_mode_e::relative_in_parent)
				node->layout.pos_value.x = snap_value(_drag_start_node_pos.x * parent_w + stage_d.x, _snap_enabled) / parent_w;
			else if (node->layout.pos_mode_x == ui::pos_mode_e::offset_in_parent || node->layout.pos_mode_x == ui::pos_mode_e::absolute_screen)
				node->layout.pos_value.x = snap_value(_drag_start_node_pos.x + stage_d.x, _snap_enabled);

			if (node->layout.pos_mode_y == ui::pos_mode_e::relative_in_parent)
				node->layout.pos_value.y = snap_value(_drag_start_node_pos.y * parent_h + stage_d.y, _snap_enabled) / parent_h;
			else if (node->layout.pos_mode_y == ui::pos_mode_e::offset_in_parent || node->layout.pos_mode_y == ui::pos_mode_e::absolute_screen)
				node->layout.pos_value.y = snap_value(_drag_start_node_pos.y + stage_d.y, _snap_enabled);

			_preview_dirty = true;
			return;
		}

		f32 dx = 0.0f;
		f32 dy = 0.0f;

		if (_drag_mode == widget_stage_drag_mode_e::resize_e || _drag_mode == widget_stage_drag_mode_e::resize_ne || _drag_mode == widget_stage_drag_mode_e::resize_se)
			dx = stage_d.x;
		else if (_drag_mode == widget_stage_drag_mode_e::resize_w || _drag_mode == widget_stage_drag_mode_e::resize_nw || _drag_mode == widget_stage_drag_mode_e::resize_sw)
			dx = -stage_d.x;

		if (_drag_mode == widget_stage_drag_mode_e::resize_s || _drag_mode == widget_stage_drag_mode_e::resize_sw || _drag_mode == widget_stage_drag_mode_e::resize_se)
			dy = stage_d.y;
		else if (_drag_mode == widget_stage_drag_mode_e::resize_n || _drag_mode == widget_stage_drag_mode_e::resize_nw || _drag_mode == widget_stage_drag_mode_e::resize_ne)
			dy = -stage_d.y;

		const bool is_corner  = _drag_mode == widget_stage_drag_mode_e::resize_nw || _drag_mode == widget_stage_drag_mode_e::resize_ne || _drag_mode == widget_stage_drag_mode_e::resize_se || _drag_mode == widget_stage_drag_mode_e::resize_sw;
		const bool shift_held = process::is_key_down(static_cast<u16>(input_code::key_lshift)) || process::is_key_down(static_cast<u16>(input_code::key_rshift));

		const f32 start_w = node->layout.size_mode_x == ui::axis_mode_e::parent_relative ? _drag_start_node_size.x * parent_w : _drag_start_node_size.x;
		const f32 start_h = node->layout.size_mode_y == ui::axis_mode_e::parent_relative ? _drag_start_node_size.y * parent_h : _drag_start_node_size.y;

		f32 new_w = start_w;
		f32 new_h = start_h;

		if (is_corner && shift_held && start_w > 0.0f && start_h > 0.0f)
		{
			const f32 aspect = start_w / start_h;

			if (math::abs(dx) / start_w >= math::abs(dy) / start_h)
			{
				new_w = math::max(4.0f, snap_value(start_w + dx, _snap_enabled));
				new_h = math::max(4.0f, new_w / aspect);
			}
			else
			{
				new_h = math::max(4.0f, snap_value(start_h + dy, _snap_enabled));
				new_w = math::max(4.0f, new_h * aspect);
			}
		}
		else
		{
			if (dx != 0.0f)
				new_w = math::max(4.0f, snap_value(start_w + dx, _snap_enabled));

			if (dy != 0.0f)
				new_h = math::max(4.0f, snap_value(start_h + dy, _snap_enabled));
		}

		if (dx != 0.0f || (is_corner && shift_held))
		{
			if (node->layout.size_mode_x == ui::axis_mode_e::fixed)
				node->layout.size_value.x = new_w;
			else if (node->layout.size_mode_x == ui::axis_mode_e::parent_relative)
				node->layout.size_value.x = math::clamp(new_w / parent_w, 0.01f, 4.0f);
		}

		if (dy != 0.0f || (is_corner && shift_held))
		{
			if (node->layout.size_mode_y == ui::axis_mode_e::fixed)
				node->layout.size_value.y = new_h;
			else if (node->layout.size_mode_y == ui::axis_mode_e::parent_relative)
				node->layout.size_value.y = math::clamp(new_h / parent_h, 0.01f, 4.0f);
		}

		_preview_dirty = true;
	}

	void editor_panel_widget_editor_t::handle_stage_drag_end()
	{
		const widget_stage_drag_mode_e finished = _drag_mode;
		_drag_mode								= widget_stage_drag_mode_e::none;

		if (finished != widget_stage_drag_mode_e::none && finished != widget_stage_drag_mode_e::pan)
		{
			submit_property_edit();
			_inspector_dirty = true;
		}
	}

	void editor_panel_widget_editor_t::handle_stage_wheel(f32 delta)
	{
		if (_preview_mode)
		{
			_preview_ui.on_wheel(delta);
			return;
		}

		if (_zoom_fit)
		{
			const vec4f_t	rect = compute_stage_rect();
			const vec2u16_t res	 = get_stage_resolution();
			_stage_zoom			 = res.x > 0 ? rect.z / static_cast<f32>(res.x) : 1.0f;
			_zoom_fit			 = false;
			_stage_pan			 = vec2f_t::zero;
		}

		_stage_zoom = math::clamp(_stage_zoom * (delta > 0.0f ? 1.12f : 0.89f), 0.15f, 4.0f);
		refresh_stage_toolbar();
	}

	void editor_panel_widget_editor_t::handle_stage_key(const ui::key_event_t& ev)
	{
		if (_preview_mode)
		{
			_preview_ui.on_key(ev);
			return;
		}

		if (ev.action != ui::key_action_e::press || _selected_node_guid == NULL_SID)
			return;

		const bool ctrl	 = process::is_key_down(static_cast<u16>(input_code::key_lctrl)) || process::is_key_down(static_cast<u16>(input_code::key_rctrl));
		const bool shift = ev.shift;

		if (ev.key == static_cast<u16>(input_code::key_delete))
		{
			delete_selected_nodes();
			return;
		}

		if (ev.key == static_cast<u16>(input_code::key_f2))
		{
			request_rename_node(_selected_node_guid);
			return;
		}

		if (ctrl && ev.key == static_cast<u16>(input_code::key_d))
		{
			duplicate_selected_nodes();
			return;
		}

		vec2f_t	  nudge = vec2f_t::zero;
		const f32 step	= shift ? 10.0f : 1.0f;

		if (ev.key == static_cast<u16>(input_code::key_left))
			nudge.x = -step;
		else if (ev.key == static_cast<u16>(input_code::key_right))
			nudge.x = step;
		else if (ev.key == static_cast<u16>(input_code::key_up))
			nudge.y = -step;
		else if (ev.key == static_cast<u16>(input_code::key_down))
			nudge.y = step;

		if (nudge.x == 0.0f && nudge.y == 0.0f)
			return;

		widget_node_def_t* node = _widget_def.find_node(_selected_node_guid);

		if (node == nullptr)
			return;

		const widget_def_t previous = _widget_def;
		const vec2u16_t	   res		= get_stage_resolution();

		if (node->layout.pos_mode_x == ui::pos_mode_e::relative_in_parent)
			node->layout.pos_value.x += nudge.x / static_cast<f32>(res.x);
		else if (node->layout.pos_mode_x == ui::pos_mode_e::offset_in_parent || node->layout.pos_mode_x == ui::pos_mode_e::absolute_screen)
			node->layout.pos_value.x += nudge.x;

		if (node->layout.pos_mode_y == ui::pos_mode_e::relative_in_parent)
			node->layout.pos_value.y += nudge.y / static_cast<f32>(res.y);
		else if (node->layout.pos_mode_y == ui::pos_mode_e::offset_in_parent || node->layout.pos_mode_y == ui::pos_mode_e::absolute_screen)
			node->layout.pos_value.y += nudge.y;

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::draw_stage_canvas(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas)
	{
		const editor_theme_t&	theme	   = editor_theme_t::get();
		const ui::layout_out_t& canvas_out = _ui->get_tree().out(id);

		if (canvas_out.size.x <= 4.0f || canvas_out.size.y <= 4.0f)
			return;

		const vec4f_t canvas_clip = {canvas_out.pos.x, canvas_out.pos.y, canvas_out.size.x, canvas_out.size.y};
		canvas.push_clip(canvas_clip, ui::clip_mode_e::scissor_rect);

		const u32					base_order	= _ui->get_tree().draw_order_const(id);
		const ui::ui_render_state_t solid_state = {.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t outer_bg{
			.fill_color_a = theme.color_frame_dark,
			.fill_color_b = theme.color_frame_dark,
		};

		canvas.add_rect(canvas_out.pos, canvas_out.pos + canvas_out.size, outer_bg, solid_state, base_order);

		const vec4f_t	stage	= compute_stage_rect();
		const vec2f_t	st_min	= {stage.x, stage.y};
		const vec2f_t	st_max	= {stage.x + stage.z, stage.y + stage.w};
		const vec2f_t	vis_min = {math::max(st_min.x, canvas_out.pos.x), math::max(st_min.y, canvas_out.pos.y)};
		const vec2f_t	vis_max = {math::min(st_max.x, canvas_out.pos.x + canvas_out.size.x), math::min(st_max.y, canvas_out.pos.y + canvas_out.size.y)};
		const vec2u16_t res		= get_stage_resolution();

		if (vis_max.x > vis_min.x && vis_max.y > vis_min.y)
		{
			if (_backdrop_mode == widget_stage_backdrop_e::checkerboard)
			{
				const vec4f_t c0   = color_utils_t::srgb_to_linear(color_t::from255(20.0f, 20.0f, 24.0f, 255.0f)).to_vector();
				const vec4f_t c1   = color_utils_t::srgb_to_linear(color_t::from255(28.0f, 28.0f, 34.0f, 255.0f)).to_vector();
				const f32	  tile = 16.0f;

				canvas.add_rect(vis_min, vis_max, {.fill_color_a = c0, .fill_color_b = c0}, solid_state, base_order);

				const u32 start_row = static_cast<u32>(math::max(0.0f, math::floor((vis_min.y - st_min.y) / tile)));
				const u32 end_row	= static_cast<u32>(math::max(0.0f, math::ceil((vis_max.y - st_min.y) / tile)));
				const u32 start_col = static_cast<u32>(math::max(0.0f, math::floor((vis_min.x - st_min.x) / tile)));
				const u32 end_col	= static_cast<u32>(math::max(0.0f, math::ceil((vis_max.x - st_min.x) / tile)));

				for (u32 row_idx = start_row; row_idx < end_row; ++row_idx)
				{
					const f32 y0 = math::max(st_min.y + static_cast<f32>(row_idx) * tile, vis_min.y);
					const f32 y1 = math::min(st_min.y + static_cast<f32>(row_idx + 1) * tile, vis_max.y);

					for (u32 col_idx = start_col; col_idx < end_col; ++col_idx)
					{
						if (((row_idx + col_idx) & 1u) == 0)
							continue;

						const f32 x0 = math::max(st_min.x + static_cast<f32>(col_idx) * tile, vis_min.x);
						const f32 x1 = math::min(st_min.x + static_cast<f32>(col_idx + 1) * tile, vis_max.x);
						canvas.add_rect({x0, y0}, {x1, y1}, {.fill_color_a = c1, .fill_color_b = c1}, solid_state, base_order);
					}
				}
			}
			else
			{
				vec4f_t fill = theme.color_frame;

				if (_backdrop_mode == widget_stage_backdrop_e::mid_gray)
					fill = color_utils_t::srgb_to_linear(color_t::from255(64.0f, 64.0f, 70.0f, 255.0f)).to_vector();
				else if (_backdrop_mode == widget_stage_backdrop_e::light)
					fill = color_utils_t::srgb_to_linear(color_t::from255(212.0f, 212.0f, 218.0f, 255.0f)).to_vector();

				canvas.add_rect(vis_min, vis_max, {.fill_color_a = fill, .fill_color_b = fill}, solid_state, base_order);
			}
		}

		const gpu_index_t preview_gpu_index = editor_app_t::get().get_renderer().get_ui_preview_gpu_index(_preview_target_id);

		if (preview_gpu_index != NULL_GPU_INDEX)
		{
			ui::ui_render_state_t tex_state		  = {.pipeline = paint.get_pipelines().texture_pipeline};
			tex_state.constants[0].type			  = ui::ui_resource_type_e::gpu_index;
			tex_state.constants[0].gpu_indices[0] = preview_gpu_index;

			canvas.add_rect(st_min, st_max, {.fill_color_a = {1.0f, 1.0f, 1.0f, 1.0f}, .fill_color_b = {1.0f, 1.0f, 1.0f, 1.0f}}, tex_state, base_order + 1);
		}

		const ui::vg_rect_paint_t stage_border{
			.outline_color	   = theme.color_outline_light,
			.outline_thickness = 1.0f,
			.filled			   = false,
		};

		canvas.add_rect(st_min, st_max, stage_border, solid_state, base_order + 2);

		const font_runtime_t* ui_font = resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default);

		if (ui_font != nullptr)
		{
			char title_buf[64] = {};
			std::snprintf(title_buf, sizeof(title_buf), "Stage Root (%ux%u)", res.x, res.y);

			const ui::ui_render_state_t text_state = {.pipeline = paint.get_pipelines().text_pipeline};
			const ui::vg_text_paint_t	tp{
				.font		 = ui_font,
				.color		 = theme.color_text1,
				.size_px	 = theme.text_small_px_size,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size),
				.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
			};

			canvas.add_text(title_buf, std::strlen(title_buf), {st_min.x, st_min.y - 16.0f}, tp, text_state, base_order + 3);
		}

		if (!_preview_mode && _preview_ui_initialized)
		{
			if (_hovered_node_guid != NULL_SID && !is_node_selected(_hovered_node_guid))
			{
				const ui::widget_id_t h_wid = find_preview_widget(_hovered_node_guid);

				if (h_wid != NULL_WIDGET)
				{
					const vec4f_t hb = _preview_ui.get_tree().bounds(h_wid);
					const vec2f_t a	 = stage_to_screen({hb.x, hb.y});
					const vec2f_t b	 = stage_to_screen({hb.x + hb.z, hb.y + hb.w});
					canvas.add_rect(a, b, {.outline_color = theme.color_accent1_dim, .outline_thickness = 1.0f, .filled = false}, solid_state, base_order + 2);
				}
			}

			for (const sid_t sel_guid : _selected_node_guids)
			{
				if (sel_guid == _selected_node_guid)
					continue;

				const ui::widget_id_t other_wid = find_preview_widget(sel_guid);

				if (other_wid != NULL_WIDGET)
				{
					const vec4f_t ob = _preview_ui.get_tree().bounds(other_wid);
					const vec2f_t a	 = stage_to_screen({ob.x, ob.y});
					const vec2f_t b	 = stage_to_screen({ob.x + ob.z, ob.y + ob.w});
					canvas.add_rect(a, b, {.outline_color = theme.color_accent0, .outline_thickness = 1.5f, .filled = false}, solid_state, base_order + 2);
				}
			}

			const ui::widget_id_t s_wid = _selected_node_guid != NULL_SID ? find_preview_widget(_selected_node_guid) : NULL_WIDGET;

			if (s_wid != NULL_WIDGET)
			{
				const vec4f_t sb = _preview_ui.get_tree().bounds(s_wid);
				const vec2f_t tl = stage_to_screen({sb.x, sb.y});
				const vec2f_t br = stage_to_screen({sb.x + sb.z, sb.y + sb.w});
				const f32	  mx = (tl.x + br.x) * 0.5f;
				const f32	  my = (tl.y + br.y) * 0.5f;

				if (_show_guides && vis_max.x > vis_min.x && vis_max.y > vis_min.y)
				{
					draw_dashed_line(canvas, {vis_min.x, my}, {vis_max.x, my}, theme.color_accent1_dim, solid_state, base_order + 2);
					draw_dashed_line(canvas, {mx, vis_min.y}, {mx, vis_max.y}, theme.color_accent1_dim, solid_state, base_order + 2);
				}

				canvas.add_rect(tl, br, {.outline_color = theme.color_accent0_light, .outline_thickness = 1.5f, .filled = false}, solid_state, base_order + 2);

				const vec2f_t handle_pts[] = {
					{tl.x, tl.y},
					{mx, tl.y},
					{br.x, tl.y},
					{br.x, my},
					{br.x, br.y},
					{mx, br.y},
					{tl.x, br.y},
					{tl.x, my},
				};

				const ui::vg_rect_paint_t handle_paint{
					.fill_color_a	   = {0.95f, 0.95f, 0.98f, 1.0f},
					.fill_color_b	   = {0.95f, 0.95f, 0.98f, 1.0f},
					.outline_color	   = theme.color_accent0,
					.outline_thickness = 1.0f,
				};

				for (const vec2f_t& hp : handle_pts)
					canvas.add_rect({hp.x - WIDGET_STAGE_HANDLE_HALF, hp.y - WIDGET_STAGE_HANDLE_HALF}, {hp.x + WIDGET_STAGE_HANDLE_HALF, hp.y + WIDGET_STAGE_HANDLE_HALF}, handle_paint, solid_state, base_order + 2);

				const ui::vg_line_paint_t anchor_lp = {.color = theme.color_accent1, .thickness = 1.5f};
				canvas.add_line({mx - 5.0f, my}, {mx + 5.0f, my}, anchor_lp, solid_state, base_order + 2);
				canvas.add_line({mx, my - 5.0f}, {mx, my + 5.0f}, anchor_lp, solid_state, base_order + 2);

				if (ui_font != nullptr)
				{
					char size_buf[48] = {};
					std::snprintf(size_buf, sizeof(size_buf), "%d x %d", static_cast<i32>(sb.z + 0.5f), static_cast<i32>(sb.w + 0.5f));

					const vec2f_t pill_min = {br.x - 24.0f, br.y + 6.0f};
					const vec2f_t pill_max = {pill_min.x + 66.0f, pill_min.y + 18.0f};

					canvas.add_rect(pill_min,
									pill_max,
									{
										.fill_color_a	   = theme.color_panel,
										.fill_color_b	   = theme.color_panel,
										.outline_color	   = theme.color_outline_light,
										.rounding		   = 3.0f,
										.outline_thickness = 1.0f,
										.rounding_segs	   = 4,
									},
									solid_state,
									base_order + 2);

					const ui::ui_render_state_t text_state = {.pipeline = paint.get_pipelines().text_pipeline};
					const ui::vg_text_paint_t	tp{
						.font		 = ui_font,
						.color		 = theme.color_text0,
						.size_px	 = theme.text_small_px_size,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					canvas.add_text(size_buf, std::strlen(size_buf), {pill_min.x + 6.0f, pill_min.y + 3.0f}, tp, text_state, base_order + 3);
				}
			}
		}

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_panel_widget_editor_t::on_aspect_selected(u16 value, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->apply_aspect_preset(static_cast<widget_stage_aspect_e>(value));
	}

	u16 editor_panel_widget_editor_t::on_aspect_get_selected(void* user_data)
	{
		return static_cast<u16>(static_cast<const editor_panel_widget_editor_t*>(user_data)->_aspect_preset);
	}

	void editor_panel_widget_editor_t::on_zoom_selected(u16 value, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (value == 0)
		{
			panel._zoom_fit	 = true;
			panel._stage_pan = vec2f_t::zero;
		}
		else
		{
			panel._zoom_fit	  = false;
			panel._stage_zoom = static_cast<f32>(value) * 0.01f;
		}

		panel.refresh_stage_toolbar();
	}

	u16 editor_panel_widget_editor_t::on_zoom_get_selected(void* user_data)
	{
		const editor_panel_widget_editor_t& panel = *static_cast<const editor_panel_widget_editor_t*>(user_data);

		if (panel._zoom_fit)
			return 0;

		return static_cast<u16>(panel._stage_zoom * 100.0f + 0.5f);
	}

	void editor_panel_widget_editor_t::on_backdrop_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);
		panel._backdrop_mode				= static_cast<widget_stage_backdrop_e>((static_cast<u8>(panel._backdrop_mode) + 1) % 4);
	}

	void editor_panel_widget_editor_t::on_guides_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->_show_guides = toggled;
	}

	void editor_panel_widget_editor_t::on_snap_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->_snap_enabled = toggled;
	}

	void editor_panel_widget_editor_t::on_design_mode_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->set_preview_mode(false);
	}

	void editor_panel_widget_editor_t::on_preview_mode_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->set_preview_mode(true);
	}

	void editor_panel_widget_editor_t::on_stage_draw(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->draw_stage_canvas(paint, id, canvas);
	}

	void editor_panel_widget_editor_t::on_stage_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_press(pos, btn);
	}

	void editor_panel_widget_editor_t::on_stage_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_release(pos, btn);
	}

	void editor_panel_widget_editor_t::on_stage_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_move(pos);
	}

	void editor_panel_widget_editor_t::on_stage_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);
		panel._hovered_node_guid			= NULL_SID;

		if (panel._preview_mode && panel._preview_ui_initialized)
			panel._preview_ui.on_mouse_move({-1.0f, -1.0f}, false);
	}

	void editor_panel_widget_editor_t::on_stage_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_drag_begin(pos);
	}

	void editor_panel_widget_editor_t::on_stage_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_drag(pos, delta);
	}

	void editor_panel_widget_editor_t::on_stage_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_drag_end();
	}

	void editor_panel_widget_editor_t::on_stage_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_wheel(delta);
	}

	void editor_panel_widget_editor_t::on_stage_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->handle_stage_key(ev);
	}
}
