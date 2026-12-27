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

#include "editor/ui/widgets/editor_widget_curve_edit.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>

namespace sfg
{
#define CURVE_EDIT_HEIGHT			248.0f
#define CURVE_EDIT_GRADIENT_HEIGHT	32.0f
#define CURVE_EDIT_GRADIENT_STRIP_H 15.0f
#define CURVE_EDIT_PRESET_HEIGHT	24.0f
#define CURVE_EDIT_KEY_RADIUS		5.0f
#define CURVE_EDIT_KEY_HIT_RADIUS	12.0f
#define CURVE_EDIT_STOP_HIT_RADIUS	11.0f
#define CURVE_EDIT_AXIS_LEFT		36.0f
#define CURVE_EDIT_AXIS_RIGHT		14.0f
#define CURVE_EDIT_AXIS_TOP			18.0f
#define CURVE_EDIT_AXIS_BOTTOM		22.0f
#define CURVE_EDIT_SNAP_STEP		0.05f
#define CURVE_EDIT_CHANNEL_CARD_W	28.0f
#define CURVE_EDIT_RANGE_BTN_W		38.0f
#define CURVE_EDIT_KEY_LABEL_COL_W	48.0f

	namespace
	{
		void emit_diamond(ui::vg_canvas_t& canvas, const vec2f_t& center, f32 radius, const vec4f_t& color, f32 aa_thickness, const ui::ui_render_state_t& state, u32 draw_order)
		{
			const vec2f_t points[4] = {
				{center.x, center.y - radius},
				{center.x + radius, center.y},
				{center.x, center.y + radius},
				{center.x - radius, center.y},
			};

			canvas.add_convex({points, 4}, {.fill_color_a = color, .fill_color_b = color, .aa_thickness = aa_thickness}, state, draw_order);
		}

		void emit_segment_area_fill(ui::vg_canvas_t& canvas, const vec2f_t& p0, const vec2f_t& p1, f32 v0, f32 v1, f32 zero_y, const vec4f_t& channel_color, const ui::ui_render_state_t& state, u32 draw_order)
		{
			const auto emit_same_side = [&](const vec2f_t& a, const vec2f_t& b, f32 peak_mag, bool above) {
				const f32 top_alpha	   = 0.04f + math::clamp(peak_mag, 0.0f, 1.0f) * 0.22f;
				const f32 bottom_alpha = 0.01f;

				if (math::abs(b.x - a.x) < 0.25f)
					return;

				if (above)
				{
					const f32 min_y = math::min(a.y, b.y);

					if (zero_y - min_y < 0.5f)
						return;

					const vec2f_t quad[4] = {a, b, {b.x, zero_y}, {a.x, zero_y}};

					const ui::vg_convex_paint_t fill_paint{
						.fill_color_a = {channel_color.x, channel_color.y, channel_color.z, top_alpha},
						.fill_color_b = {channel_color.x, channel_color.y, channel_color.z, bottom_alpha},
						.gradient	  = ui::vg_gradient_e::vertical,
					};

					canvas.add_convex({quad, 4}, fill_paint, state, draw_order);
				}
				else
				{
					const f32 max_y = math::max(a.y, b.y);

					if (max_y - zero_y < 0.5f)
						return;

					const vec2f_t quad[4] = {{a.x, zero_y}, {b.x, zero_y}, b, a};

					const ui::vg_convex_paint_t fill_paint{
						.fill_color_a = {channel_color.x, channel_color.y, channel_color.z, bottom_alpha},
						.fill_color_b = {channel_color.x, channel_color.y, channel_color.z, top_alpha},
						.gradient	  = ui::vg_gradient_e::vertical,
					};

					canvas.add_convex({quad, 4}, fill_paint, state, draw_order);
				}
			};

			if ((v0 > 0.0f && v1 < 0.0f) || (v0 < 0.0f && v1 > 0.0f))
			{
				const f32	  t_cross = v0 / (v0 - v1);
				const vec2f_t cross	  = {p0.x + (p1.x - p0.x) * t_cross, zero_y};
				emit_same_side(p0, cross, math::abs(v0), v0 > 0.0f);
				emit_same_side(cross, p1, math::abs(v1), v1 > 0.0f);
				return;
			}

			const bool above = (v0 > 0.0f) || (v1 > 0.0f);
			emit_same_side(p0, p1, math::max(math::abs(v0), math::abs(v1)), above);
		}

		void draw_checkerboard(ui::vg_canvas_t& canvas, const rectf_t& rect, f32 tile_size, const ui::ui_render_state_t& state, u32 draw_order)
		{
			const vec4f_t dark_tile	 = {0.015f, 0.015f, 0.015f, 1.0f};
			const vec4f_t light_tile = {0.042f, 0.042f, 0.042f, 1.0f};

			canvas.add_rect({rect.x, rect.y}, {rect.x + rect.w, rect.y + rect.h}, {.fill_color_a = dark_tile, .fill_color_b = dark_tile}, state, draw_order);

			const f32 step = math::max(tile_size, 3.0f);
			u32		  row  = 0;

			for (f32 y = rect.y; y < rect.y + rect.h; y += step, ++row)
			{
				const f32 y1  = math::min(y + step, rect.y + rect.h);
				u32		  col = 0;

				for (f32 x = rect.x; x < rect.x + rect.w; x += step, ++col)
				{
					if (((row + col) & 1u) == 0)
						continue;

					const f32 x1 = math::min(x + step, rect.x + rect.w);
					canvas.add_rect({x, y}, {x1, y1}, {.fill_color_a = light_tile, .fill_color_b = light_tile}, state, draw_order);
				}
			}
		}

		ui::widget_id_t make_card_row(ui::ui_context_t& ui, ui::widget_id_t parent, const char* debug_name, const char* label_text, u32 label_draw_order)
		{
			ui::layout_tree_t&	  tree	= ui.get_tree();
			ui::paint_layer_t&	  paint = ui.get_paint();
			const editor_theme_t& theme = editor_theme_t::get();

			const ui::widget_id_t row = ui.allocate_widget();
			ui.set_widget_debug_name(row, debug_name);
			tree.attach(parent, row);

			ui::layout_in_t& row_in = tree.in(row);
			row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			row_in.size_mode_y		= ui::axis_mode_e::fixed;
			row_in.size_value		= {1.0f, theme.item_height};
			row_in.flow				= ui::flow_e::row;
			row_in.child_spacing	= theme.item_spacing;

			const ui::widget_id_t label_box = ui.allocate_widget();
			ui.set_widget_debug_name(label_box, "curve_key_row_label_box");
			tree.attach(row, label_box);

			ui::layout_in_t& label_box_in = tree.in(label_box);
			label_box_in.size_mode_x	  = ui::axis_mode_e::fixed;
			label_box_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
			label_box_in.size_value		  = {CURVE_EDIT_KEY_LABEL_COL_W, 1.0f};

			const ui::widget_id_t label = ui.allocate_widget();
			ui.set_widget_debug_name(label, "curve_key_row_label");
			tree.attach(label_box, label);
			tree.draw_order(label) = label_draw_order;

			ui::layout_in_t& label_in = tree.in(label);
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;

			ui.set_widget_text(label, label_text);

			paint.set_text(label,
						   ui.widget_text(label),
						   ui.widget_text_len(label),
						   {
							   .font		= theme.font_default,
							   .color		= theme.color_text_label,
							   .point_size	= theme.text_default_px_size,
							   .spacing		= 0,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });

			return row;
		}
	}

	void editor_widget_curve_edit_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, span_t<curve_def_t> curves, const editor_widget_callbacks_t& callbacks)
	{
		SFG_ASSERT(curves.size != 0);

		_ui		   = &ui;
		_curves	   = curves;
		_callbacks = callbacks;

		const editor_theme_t& theme = editor_theme_t::get();
		ui::layout_tree_t&	  tree	= ui.get_tree();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "curve_edit");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = theme.item_spacing;
		root_in.child_margins	 = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		init_toolbar(ui);
		init_canvas(ui);
		init_gradient_bar(ui);
		init_key_card(ui);
		init_presets(ui);

		set_curves(curves, true);
	}

	void editor_widget_curve_edit_t::uninit()
	{
		editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(*_ui);

		tooltips->clear_tooltip(_canvas);
		tooltips->clear_tooltip(_gradient_bar);
		tooltips->clear_tooltip(_range_bipolar_btn);
		tooltips->clear_tooltip(_range_unipolar_btn);

		for (u32 i = 0; i < PRESET_COUNT; ++i)
		{
			tooltips->clear_tooltip(_preset_buttons[i]);
			_preset_buttons[i]	= NULL_WIDGET;
			_preset_contexts[i] = {};
		}

		for (u32 i = 0; i < MAX_CHANNELS; ++i)
		{
			_channel_buttons[i].uninit();
			_value_inputs[i].uninit();
			_channel_contexts[i] = {};
		}

		_snap_button.uninit();
		_reset_button.uninit();
		_prev_key_btn.uninit();
		_next_key_btn.uninit();
		_add_key_btn.uninit();
		_delete_key_btn.uninit();
		_time_input.uninit();
		_color_field.uninit();
		_alpha_input.uninit();

		_ui->deallocate_widget(_root);

		_selected_keys.resize(0);
		_marquee_base_selection.resize(0);
		_drag_initial_keys.resize(0);

		_ui					  = nullptr;
		_curves				  = {};
		_callbacks			  = {};
		_key_value_proxy	  = vec4f_t::zero;
		_key_color_proxy	  = color_t::white;
		_hover_pos			  = vec2f_t::zero;
		_marquee_start		  = vec2f_t::zero;
		_marquee_curr		  = vec2f_t::zero;
		_drag_start_pos		  = vec2f_t::zero;
		_key_time_proxy		  = 0.0f;
		_drag_last_dt		  = 0.0f;
		_drag_last_dv		  = 0.0f;
		_selected_key		  = UINT32_MAX;
		_active_channel		  = 0;
		_hovered_key		  = UINT32_MAX;
		_hovered_channel	  = 0;
		_drag_anchor_index	  = 0;
		_root				  = NULL_WIDGET;
		_toolbar			  = NULL_WIDGET;
		_range_group		  = NULL_WIDGET;
		_range_bipolar_btn	  = NULL_WIDGET;
		_range_bipolar_label  = NULL_WIDGET;
		_range_unipolar_btn	  = NULL_WIDGET;
		_range_unipolar_label = NULL_WIDGET;
		_canvas				  = NULL_WIDGET;
		_gradient_bar		  = NULL_WIDGET;
		_key_card			  = NULL_WIDGET;
		_key_header_label	  = NULL_WIDGET;
		_value_row			  = NULL_WIDGET;
		_color_row			  = NULL_WIDGET;
		_alpha_row			  = NULL_WIDGET;
		_preset_row			  = NULL_WIDGET;
		_dragging			  = false;
		_dragging_gradient	  = false;
		_marquee_selecting	  = false;
		_hovering_canvas	  = false;
		_snap_enabled		  = false;
		_unipolar_range		  = false;
		_syncing_key_inputs	  = false;
	}

	void editor_widget_curve_edit_t::init_toolbar(ui::ui_context_t& ui)
	{
		ui::layout_tree_t&			 tree	  = ui.get_tree();
		ui::paint_layer_t&			 paint	  = ui.get_paint();
		const editor_theme_t&		 theme	  = editor_theme_t::get();
		editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(ui);

		_toolbar = ui.allocate_widget();
		ui.set_widget_debug_name(_toolbar, "curve_edit_toolbar");
		tree.attach(_root, _toolbar);

		ui::layout_in_t& toolbar_in = tree.in(_toolbar);
		toolbar_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		toolbar_in.size_mode_y		= ui::axis_mode_e::fixed;
		toolbar_in.size_value		= {1.0f, theme.item_area_height};
		toolbar_in.flow				= ui::flow_e::row;
		toolbar_in.child_spacing	= theme.item_spacing * 0.75f;
		toolbar_in.child_margins	= {0.0f, theme.margin_horizontal * 0.75f, 0.0f, theme.margin_horizontal * 0.75f};

		paint.set_custom(_toolbar, draw_toolbar, this);

		const char* const default_labels[MAX_CHANNELS] = {"X", "Y", "Z", "W"};
		const vec4f_t	  default_colors[MAX_CHANNELS] = {theme.color_accent0_light, theme.color_accent_green, theme.color_accent1, theme.color_highlight};

		for (u32 i = 0; i < MAX_CHANNELS; ++i)
		{
			_channel_contexts[i] = {.edit = this, .index = i};

			_channel_buttons[i].init(ui,
									 _toolbar,
									 {
										 .accent_color				 = default_colors[i],
										 .icon						 = default_labels[i],
										 .toggled_icon				 = default_labels[i],
										 .tooltip					 = "Focus channel",
										 .on_clicked				 = on_channel_clicked,
										 .user_data					 = &_channel_contexts[i],
										 .size						 = theme.item_height,
										 .width						 = CURVE_EDIT_CHANNEL_CARD_W,
										 .icon_size					 = theme.text_small_px_size,
										 .style						 = editor_icon_button_style_e::channel_card,
										 .toggle_enabled			 = true,
										 .toggled					 = i == 0,
										 .use_regular_font			 = true,
										 .keep_accent_when_untoggled = true,
									 });
		}

		const ui::widget_id_t spacer = ui.allocate_widget();
		ui.set_widget_debug_name(spacer, "curve_edit_toolbar_spacer");
		tree.attach(_toolbar, spacer);

		ui::layout_in_t& spacer_in = tree.in(spacer);
		spacer_in.size_mode_x	   = ui::axis_mode_e::fill;
		spacer_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		spacer_in.size_value	   = {1.0f, 1.0f};

		_range_group = ui.allocate_widget();
		ui.set_widget_debug_name(_range_group, "curve_edit_range_group");
		tree.attach(_toolbar, _range_group);

		ui::layout_in_t& range_in = tree.in(_range_group);
		range_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		range_in.pos_value.y	  = 0.5f;
		range_in.anchor_y		  = ui::anchor_e::center;
		range_in.size_mode_x	  = ui::axis_mode_e::fixed;
		range_in.size_mode_y	  = ui::axis_mode_e::fixed;
		range_in.size_value		  = {CURVE_EDIT_RANGE_BTN_W * 2.0f + 1.0f, theme.item_height};
		range_in.flow			  = ui::flow_e::row;
		range_in.child_spacing	  = 1.0f;

		const auto make_range_btn = [&](const char* debug_name, const char* text, const char* tooltip, ui::on_mouse_fn on_click_fn, ui::widget_id_t& out_btn, ui::widget_id_t& out_label) {
			out_btn = ui.allocate_widget();
			ui.set_widget_debug_name(out_btn, debug_name);
			tree.attach(_range_group, out_btn);

			ui::layout_in_t& btn_in = tree.in(out_btn);
			btn_in.flags			= ui::wf_visible | ui::wf_input;
			btn_in.size_mode_x		= ui::axis_mode_e::fixed;
			btn_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			btn_in.size_value		= {CURVE_EDIT_RANGE_BTN_W, 1.0f};

			ui.get_input().set_listener(out_btn, {.on_click = on_click_fn, .user_data = this});
			tooltips->set_tooltip(out_btn, {.text = tooltip});

			out_label = ui.allocate_widget();
			ui.set_widget_debug_name(out_label, "curve_edit_range_label");
			tree.attach(out_btn, out_label);
			tree.draw_order(out_label) = tree.draw_order(out_btn) + 1;

			ui::layout_in_t& lbl_in = tree.in(out_label);
			lbl_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			lbl_in.pos_value		= {0.5f, 0.5f};
			lbl_in.anchor_x			= ui::anchor_e::center;
			lbl_in.anchor_y			= ui::anchor_e::center;
			ui.set_widget_text(out_label, text);
			paint.set_state_source(out_label, out_btn);
		};

		make_range_btn("curve_edit_range_bipolar", "-1..1", "View and clamp values in [-1, 1]", on_range_bipolar_clicked, _range_bipolar_btn, _range_bipolar_label);
		make_range_btn("curve_edit_range_unipolar", "0..1", "View and clamp values in [0, 1]", on_range_unipolar_clicked, _range_unipolar_btn, _range_unipolar_label);

		_snap_button.init(ui,
						  _toolbar,
						  {
							  .frame_color			 = theme.color_frame_light,
							  .outline_color		 = theme.color_outline_light,
							  .toggled_frame_color	 = theme.color_icon_btn_accent_bg,
							  .toggled_outline_color = theme.color_icon_btn_accent_border,
							  .hover_color			 = theme.color_panel_light,
							  .toggled_hover_color	 = theme.color_icon_btn_accent_hover,
							  .press_color			 = theme.color_frame,
							  .icon_color			 = theme.color_text0,
							  .disabled_color		 = theme.color_text_disabled,
							  .toggled_icon_color	 = theme.color_accent2,
							  .icon					 = ICON_MAGNET,
							  .toggled_icon			 = ICON_MAGNET,
							  .tooltip				 = "Snap keys to 0.05 grid (or hold Ctrl while dragging)",
							  .on_clicked			 = on_snap_toggled,
							  .user_data			 = this,
							  .size					 = theme.item_height,
							  .icon_size			 = theme.text_small_px_size,
							  .rounding				 = theme.item_rounding,
							  .style				 = editor_icon_button_style_e::custom,
							  .toggle_enabled		 = true,
							  .toggled				 = _snap_enabled,
						  });

		_reset_button.init(ui,
						   _toolbar,
						   {
							   .icon	   = ICON_RESET,
							   .tooltip	   = "Reset curve to default linear ramp",
							   .on_clicked = on_reset_clicked,
							   .user_data  = this,
							   .size	   = theme.item_height,
							   .icon_size  = theme.text_small_px_size,
							   .style	   = editor_icon_button_style_e::toolbar,
						   });
	}

	void editor_widget_curve_edit_t::init_canvas(ui::ui_context_t& ui)
	{
		ui::layout_tree_t& tree = ui.get_tree();

		_canvas = ui.allocate_widget();
		ui.set_widget_debug_name(_canvas, "curve_edit_canvas");
		tree.attach(_root, _canvas);

		ui::layout_in_t& canvas_in = tree.in(_canvas);
		canvas_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_focusable;
		canvas_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		canvas_in.size_mode_y	   = ui::axis_mode_e::fixed;
		canvas_in.size_value	   = {1.0f, CURVE_EDIT_HEIGHT};
		canvas_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;

		ui.get_paint().set_custom(_canvas, draw_canvas, this);

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_press			   = on_canvas_press;
		listener.on_double_click	   = on_canvas_double_click;
		listener.on_hover_enter		   = on_canvas_hover_move;
		listener.on_hover_move		   = on_canvas_hover_move;
		listener.on_hover_exit		   = on_canvas_hover_exit;
		listener.on_drag_begin		   = on_canvas_drag_begin;
		listener.on_drag			   = on_canvas_drag;
		listener.on_drag_end		   = on_canvas_drag_end;
		listener.on_key				   = on_canvas_key;
		ui.get_input().set_listener(_canvas, listener);

		editor_tooltip_controller_t::find(ui)->set_tooltip(_canvas, {.text = "Double-click to add key. Drag empty space to marquee-select. Drag keys to move (Ctrl snaps). Right-click or X/Del to remove."});
	}

	void editor_widget_curve_edit_t::init_gradient_bar(ui::ui_context_t& ui)
	{
		ui::layout_tree_t& tree = ui.get_tree();

		_gradient_bar = ui.allocate_widget();
		ui.set_widget_debug_name(_gradient_bar, "curve_edit_gradient_bar");
		tree.attach(_root, _gradient_bar);

		ui::layout_in_t& grad_in = tree.in(_gradient_bar);
		grad_in.flags			 = ui::wf_visible | ui::wf_input;
		grad_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		grad_in.size_mode_y		 = ui::axis_mode_e::fixed;
		grad_in.size_value		 = {1.0f, CURVE_EDIT_GRADIENT_HEIGHT};

		ui.get_paint().set_custom(_gradient_bar, draw_gradient_bar, this);

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_press			   = on_gradient_press;
		listener.on_double_click	   = on_gradient_double_click;
		listener.on_drag_begin		   = on_gradient_drag_begin;
		listener.on_drag			   = on_gradient_drag;
		listener.on_drag_end		   = on_gradient_drag_end;
		ui.get_input().set_listener(_gradient_bar, listener);

		editor_tooltip_controller_t::find(ui)->set_tooltip(_gradient_bar, {.text = "Drag color stop to retime. Double-click to insert stop. Right-click stop to remove."});
	}

	void editor_widget_curve_edit_t::init_key_card(ui::ui_context_t& ui)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_key_card = ui.allocate_widget();
		ui.set_widget_debug_name(_key_card, "curve_edit_key_card");
		tree.attach(_root, _key_card);

		ui::layout_in_t& card_in = tree.in(_key_card);
		card_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		card_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		card_in.size_value		 = {1.0f, 1.0f};
		card_in.flow			 = ui::flow_e::column;
		card_in.child_spacing	 = theme.item_spacing;
		card_in.child_margins	 = {theme.margin_vertical * 1.5f, theme.margin_horizontal, theme.margin_vertical * 1.5f, theme.margin_horizontal};

		paint.set_custom(_key_card, draw_key_card, this);

		const u32 label_order = tree.draw_order(_key_card) + 1;

		// header row
		const ui::widget_id_t header = ui.allocate_widget();
		ui.set_widget_debug_name(header, "curve_edit_key_header");
		tree.attach(_key_card, header);

		ui::layout_in_t& header_in = tree.in(header);
		header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		header_in.size_mode_y	   = ui::axis_mode_e::fixed;
		header_in.size_value	   = {1.0f, theme.item_height};
		header_in.flow			   = ui::flow_e::row;
		header_in.child_spacing	   = theme.item_spacing * 0.5f;

		_key_header_label = ui.allocate_widget();
		ui.set_widget_debug_name(_key_header_label, "curve_edit_key_header_label");
		tree.attach(header, _key_header_label);
		tree.draw_order(_key_header_label) = label_order;

		ui::layout_in_t& header_label_in = tree.in(_key_header_label);
		header_label_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		header_label_in.pos_value.y		 = 0.5f;
		header_label_in.anchor_y		 = ui::anchor_e::center;

		const ui::widget_id_t header_spacer = ui.allocate_widget();
		ui.set_widget_debug_name(header_spacer, "curve_edit_key_header_spacer");
		tree.attach(header, header_spacer);

		ui::layout_in_t& header_spacer_in = tree.in(header_spacer);
		header_spacer_in.size_mode_x	  = ui::axis_mode_e::fill;
		header_spacer_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		header_spacer_in.size_value		  = {1.0f, 1.0f};

		_prev_key_btn.init(ui,
						   header,
						   {
							   .icon	   = ICON_DD_LEFT,
							   .tooltip	   = "Select previous key",
							   .on_clicked = on_prev_key_clicked,
							   .user_data  = this,
							   .size	   = theme.item_height,
							   .icon_size  = theme.text_small_px_size,
							   .style	   = editor_icon_button_style_e::toolbar,
						   });

		_next_key_btn.init(ui,
						   header,
						   {
							   .icon	   = ICON_DD_RIGHT,
							   .tooltip	   = "Select next key",
							   .on_clicked = on_next_key_clicked,
							   .user_data  = this,
							   .size	   = theme.item_height,
							   .icon_size  = theme.text_small_px_size,
							   .style	   = editor_icon_button_style_e::toolbar,
						   });

		_add_key_btn.init(ui,
						  header,
						  {
							  .icon		  = ICON_PLUS,
							  .tooltip	  = "Insert key after selected",
							  .on_clicked = on_add_key_clicked,
							  .user_data  = this,
							  .size		  = theme.item_height,
							  .icon_size  = theme.text_small_px_size,
							  .style	  = editor_icon_button_style_e::toolbar,
						  });

		_delete_key_btn.init(ui,
							 header,
							 {
								 .icon		 = ICON_TRASH,
								 .tooltip	 = "Delete selected key",
								 .on_clicked = on_delete_key_clicked,
								 .user_data	 = this,
								 .size		 = theme.item_height,
								 .icon_size	 = theme.text_small_px_size,
								 .style		 = editor_icon_button_style_e::toolbar,
							 });

		// time row
		const ui::widget_id_t time_row = make_card_row(ui, _key_card, "curve_edit_time_row", "Time", label_order);
		u8*					  time_ptr = reinterpret_cast<u8*>(&_key_time_proxy);

		_time_input.init(ui,
						 time_row,
						 {
							 .field =
								 {
									 .fields	 = {.data = &time_ptr, .size = 1},
									 .field_size = sizeof(f32),
									 .type		 = editor_input_field_field_type_e::pod_number,
									 .is_slider	 = true,
								 },
							 .callbacks =
								 {
									 .edit_begin	 = on_key_field_edit_begin,
									 .edited		 = on_key_time_edited,
									 .edit_submitted = on_key_field_edit_submitted,
									 .user_data		 = this,
								 },
							 .increment		= 0.005f,
							 .min_value		= 0.0f,
							 .max_value		= 1.0f,
							 .is_clamped	= true,
							 .use_monospace = true,
						 });

		ui::layout_in_t& time_input_in = tree.in(_time_input.get_root());
		time_input_in.size_mode_x	   = ui::axis_mode_e::fill;
		time_input_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		time_input_in.size_value	   = {1.0f, 1.0f};

		// vector value row
		_value_row								   = make_card_row(ui, _key_card, "curve_edit_value_row", "Value", label_order);
		const char* const axis_names[MAX_CHANNELS] = {"X", "Y", "Z", "W"};
		const vec4f_t	  axis_cols[MAX_CHANNELS]  = {theme.color_accent0_light, theme.color_accent_green, theme.color_accent1, theme.color_highlight};

		for (u32 i = 0; i < MAX_CHANNELS; ++i)
		{
			u8* value_ptr = reinterpret_cast<u8*>(&(&_key_value_proxy.x)[i]);

			_value_inputs[i].init(ui,
								  _value_row,
								  {
									  .field =
										  {
											  .fields	  = {.data = &value_ptr, .size = 1},
											  .field_size = sizeof(f32),
											  .type		  = editor_input_field_field_type_e::pod_number,
										  },
									  .callbacks =
										  {
											  .edit_begin	  = on_key_field_edit_begin,
											  .edited		  = on_key_value_edited,
											  .edit_submitted = on_key_field_edit_submitted,
											  .user_data	  = this,
										  },
									  .accent_strip_color = axis_cols[i],
									  .placeholder		  = axis_names[i],
									  .increment		  = 0.01f,
									  .min_value		  = -1.0f,
									  .max_value		  = 1.0f,
									  .is_clamped		  = true,
									  .use_monospace	  = true,
								  });

			ui::layout_in_t& val_in = tree.in(_value_inputs[i].get_root());
			val_in.size_mode_x		= ui::axis_mode_e::fill;
			val_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			val_in.size_value		= {1.0f, 1.0f};
		}

		// color + alpha rows (shown for color curves)
		_color_row		   = make_card_row(ui, _key_card, "curve_edit_color_row", "Color", label_order);
		color_t* color_ptr = &_key_color_proxy;

		_color_field.init(ui,
						  _color_row,
						  {
							  .field = {.fields = {.data = &color_ptr, .size = 1}},
							  .width = {.mode = editor_widget_width_e::fill},
							  .callbacks =
								  {
									  .edit_begin	  = on_key_field_edit_begin,
									  .edited		  = on_key_color_edited,
									  .edit_submitted = on_key_field_edit_submitted,
									  .user_data	  = this,
								  },
						  });

		_alpha_row	  = make_card_row(ui, _key_card, "curve_edit_alpha_row", "Alpha", label_order);
		u8* alpha_ptr = reinterpret_cast<u8*>(&_key_value_proxy.w);

		_alpha_input.init(ui,
						  _alpha_row,
						  {
							  .field =
								  {
									  .fields	  = {.data = &alpha_ptr, .size = 1},
									  .field_size = sizeof(f32),
									  .type		  = editor_input_field_field_type_e::pod_number,
									  .is_slider  = true,
								  },
							  .callbacks =
								  {
									  .edit_begin	  = on_key_field_edit_begin,
									  .edited		  = on_key_alpha_edited,
									  .edit_submitted = on_key_field_edit_submitted,
									  .user_data	  = this,
								  },
							  .accent_strip_color = theme.color_highlight,
							  .increment		  = 0.01f,
							  .min_value		  = 0.0f,
							  .max_value		  = 1.0f,
							  .is_clamped		  = true,
							  .use_monospace	  = true,
						  });

		ui::layout_in_t& alpha_in = tree.in(_alpha_input.get_root());
		alpha_in.size_mode_x	  = ui::axis_mode_e::fill;
		alpha_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		alpha_in.size_value		  = {1.0f, 1.0f};
	}

	void editor_widget_curve_edit_t::init_presets(ui::ui_context_t& ui)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_preset_row = ui.allocate_widget();
		ui.set_widget_debug_name(_preset_row, "curve_edit_presets");
		tree.attach(_root, _preset_row);

		ui::layout_in_t& row_in = tree.in(_preset_row);
		row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		row_in.size_mode_y		= ui::axis_mode_e::fixed;
		row_in.size_value		= {1.0f, CURVE_EDIT_PRESET_HEIGHT};
		row_in.flow				= ui::flow_e::row;
		row_in.child_spacing	= theme.item_spacing;

		for (u32 i = 0; i < PRESET_COUNT; ++i)
		{
			_preset_contexts[i] = {.edit = this, .index = i};

			const ui::widget_id_t btn = ui.allocate_widget();
			ui.set_widget_debug_name(btn, "curve_edit_preset_btn");
			tree.attach(_preset_row, btn);

			ui::layout_in_t& btn_in = tree.in(btn);
			btn_in.flags			= ui::wf_visible | ui::wf_input;
			btn_in.size_mode_x		= ui::axis_mode_e::fill;
			btn_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			btn_in.size_value		= {1.0f, 1.0f};

			paint.set_custom(btn, draw_preset, &_preset_contexts[i]);
			ui.get_input().set_listener(btn, {.on_click = on_preset_clicked, .user_data = &_preset_contexts[i]});
			_preset_buttons[i] = btn;
		}
	}

	void editor_widget_curve_edit_t::set_curves(span_t<curve_def_t> curves, bool reset_view)
	{
		SFG_ASSERT(curves.size != 0);

		_curves			   = curves;
		_dragging		   = false;
		_dragging_gradient = false;
		_marquee_selecting = false;
		_hovered_key	   = UINT32_MAX;
		_drag_initial_keys.resize(0);
		_marquee_base_selection.resize(0);

		const curve_def_t& primary		 = _curves.data[0];
		const u32		   channel_count = get_channel_count();

		if (reset_view)
		{
			_active_channel = is_color_curve() ? 3u : 0u;
			_selected_keys.resize(0);

			if (primary.keys.empty())
				_selected_key = UINT32_MAX;
			else
			{
				_selected_key = 0u;
				_selected_keys.push_back(0u);
			}

			if (is_color_curve())
			{
				_unipolar_range = true;
			}
			else
			{
				bool has_negative = false;

				for (const curve_key_t& key : primary.keys)
				{
					for (u32 ch = 0; ch < channel_count; ++ch)
					{
						if ((&key.value.x)[ch] < 0.0f)
						{
							has_negative = true;
							break;
						}
					}

					if (has_negative)
						break;
				}

				_unipolar_range = !has_negative && primary.type == curve_type_e::x;
			}
		}
		else
		{
			if (_active_channel >= channel_count)
				_active_channel = is_color_curve() ? 3u : 0u;

			const u32 key_count = static_cast<u32>(primary.keys.size());

			for (size_t i = _selected_keys.size(); i > 0; --i)
			{
				if (_selected_keys[i - 1] >= key_count)
					_selected_keys.erase(_selected_keys.begin() + static_cast<ptrdiff_t>(i - 1));
			}

			if (key_count == 0)
			{
				_selected_key = UINT32_MAX;
				_selected_keys.resize(0);
			}
			else if (_selected_keys.empty())
			{
				_selected_key = _selected_key != UINT32_MAX && _selected_key < key_count ? _selected_key : key_count - 1u;
				_selected_keys.push_back(_selected_key);
			}
			else if (_selected_key == UINT32_MAX || _selected_key >= key_count || !is_key_selected(_selected_key))
			{
				_selected_key = _selected_keys.front();
			}

			if (is_color_curve())
				_unipolar_range = true;
		}

		refresh_layout_for_type();
		sync_key_inspector();
	}

	void editor_widget_curve_edit_t::refresh_layout_for_type()
	{
		ui::layout_tree_t&			 tree		   = _ui->get_tree();
		editor_tooltip_controller_t* tooltips	   = editor_tooltip_controller_t::find(*_ui);
		const bool					 color_mode	   = is_color_curve();
		const u32					 channel_count = get_channel_count();

		tree.set_visible(_gradient_bar, color_mode);
		tree.set_visible(_value_row, !color_mode);
		tree.set_visible(_color_row, color_mode);
		tree.set_visible(_alpha_row, color_mode);

		for (u32 i = 0; i < MAX_CHANNELS; ++i)
			tree.set_visible(_value_inputs[i].get_root(), !color_mode && i < channel_count);

		const char* const vector_preset_tips[PRESET_COUNT] = {
			"Preset: Constant 1.0 (active channel)",
			"Preset: Ramp Up (active channel)",
			"Preset: Ramp Down (active channel)",
			"Preset: Bell Peak (active channel)",
			"Preset: Smooth Ramp (active channel)",
		};
		const char* const color_preset_tips[PRESET_COUNT] = {
			"Preset: Warm Fire Gradient",
			"Preset: Magenta-Cyan Gradient",
			"Preset: White Fade Out",
			"Preset: Fade In & Out (Bell Alpha)",
			"Preset: Fade In (Alpha)",
		};

		for (u32 i = 0; i < PRESET_COUNT; ++i)
			tooltips->set_tooltip(_preset_buttons[i], {.text = color_mode ? color_preset_tips[i] : vector_preset_tips[i]});

		refresh_channel_cards();
		refresh_range_buttons();
	}

	void editor_widget_curve_edit_t::refresh_channel_cards()
	{
		ui::layout_tree_t& tree			 = _ui->get_tree();
		const bool		   color_mode	 = is_color_curve();
		const u32		   channel_count = get_channel_count();

		const char* const vec_labels[MAX_CHANNELS]	 = {"X", "Y", "Z", "W"};
		const char* const color_labels[MAX_CHANNELS] = {"R", "G", "B", "A"};

		for (u32 i = 0; i < MAX_CHANNELS; ++i)
		{
			const bool visible = i < channel_count;
			tree.set_visible(_channel_buttons[i].get_root(), visible);

			if (!visible)
				continue;

			const char* label = color_mode ? color_labels[i] : vec_labels[i];
			_channel_buttons[i].set_icon(label, label);
			_channel_buttons[i].set_accent_color(get_channel_color(i));
			_channel_buttons[i].set_toggled(i == _active_channel);
		}
	}

	void editor_widget_curve_edit_t::refresh_range_buttons()
	{
		ui::layout_tree_t&	  tree		 = _ui->get_tree();
		ui::paint_layer_t&	  paint		 = _ui->get_paint();
		const editor_theme_t& theme		 = editor_theme_t::get();
		const bool			  color_mode = is_color_curve();

		tree.set_visible(_range_bipolar_btn, !color_mode);
		tree.in(_range_group).size_value.x = color_mode ? CURVE_EDIT_RANGE_BTN_W : CURVE_EDIT_RANGE_BTN_W * 2.0f + 1.0f;

		const auto style_btn = [&](ui::widget_id_t btn, ui::widget_id_t lbl, bool active) {
			const ui::vg_rect_paint_t rect{
				.fill_color_a	   = active ? theme.color_panel_light : theme.color_frame,
				.fill_color_b	   = active ? theme.color_panel_light : theme.color_frame,
				.outline_color	   = active ? theme.color_panel_light2 : theme.color_outline_light,
				.rounding		   = theme.item_rounding,
				.outline_thickness = theme.outline_thickness,
				.rounding_segs	   = 4,
			};

			paint.set_rect(btn, rect);
			paint.set_hover_color(btn, active ? theme.color_panel_light1 : theme.color_panel);
			paint.set_press_color(btn, theme.color_frame);

			paint.set_text(lbl,
						   _ui->widget_text(lbl),
						   _ui->widget_text_len(lbl),
						   {
							   .font		= theme.font_default_mono,
							   .color		= active ? theme.color_text0 : theme.color_text1,
							   .point_size	= theme.text_small_px_size,
							   .spacing		= 0,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
		};

		style_btn(_range_bipolar_btn, _range_bipolar_label, !color_mode && !_unipolar_range);
		style_btn(_range_unipolar_btn, _range_unipolar_label, color_mode || _unipolar_range);
	}

	void editor_widget_curve_edit_t::sync_key_inspector()
	{
		const curve_def_t&	  curve		= _curves.data[0];
		const editor_theme_t& theme		= editor_theme_t::get();
		ui::layout_tree_t&	  tree		= _ui->get_tree();
		const u32			  sel_count = static_cast<u32>(_selected_keys.size());
		const bool			  has_key	= _selected_key != UINT32_MAX && _selected_key < curve.keys.size() && sel_count > 0;
		const bool			  multi_sel = sel_count > 1;
		const u32			  key_count = static_cast<u32>(curve.keys.size());

		char header_buf[48] = {};

		if (multi_sel)
			std::snprintf(header_buf, sizeof(header_buf), "%u / %u selected", sel_count, key_count);
		else if (has_key)
			std::snprintf(header_buf, sizeof(header_buf), "Key %u / %u", _selected_key + 1u, key_count);
		else
			std::snprintf(header_buf, sizeof(header_buf), "No Key Selected");

		_ui->set_widget_text(_key_header_label, header_buf);

		_ui->get_paint().set_text(_key_header_label,
								  _ui->widget_text(_key_header_label),
								  _ui->widget_text_len(_key_header_label),
								  {
									  .font		   = theme.font_default_mono,
									  .color	   = has_key ? theme.color_text0 : theme.color_text2,
									  .point_size  = theme.text_default_px_size,
									  .spacing	   = 0,
									  .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
								  });

		_prev_key_btn.set_disabled(!has_key || _selected_key == 0);
		_next_key_btn.set_disabled(!has_key || _selected_key + 1 >= key_count);
		_delete_key_btn.set_disabled(!has_key || key_count <= 1);

		const bool fields_disabled = !has_key || multi_sel;

		const auto set_disabled = [&](ui::widget_id_t widget, bool disabled) {
			if (disabled)
				tree.in(widget).flags |= ui::wf_disabled;
			else
				tree.in(widget).flags &= ~ui::wf_disabled;
		};

		set_disabled(_time_input.get_root(), fields_disabled);

		for (u32 i = 0; i < MAX_CHANNELS; ++i)
			set_disabled(_value_inputs[i].get_root(), fields_disabled);

		set_disabled(_color_field.get_root(), fields_disabled);
		set_disabled(_alpha_input.get_root(), fields_disabled);

		if (fields_disabled)
			return;

		_syncing_key_inputs	   = true;
		const curve_key_t& key = curve.keys[_selected_key];
		_key_time_proxy		   = key.time;
		_key_value_proxy	   = key.value;
		_key_color_proxy	   = {key.value.x, key.value.y, key.value.z, key.value.w};

		if (!_time_input.is_editing())
			_time_input.refresh_field_data();

		if (is_color_curve())
		{
			_color_field.refresh_field_data();

			if (!_alpha_input.is_editing())
				_alpha_input.refresh_field_data();
		}
		else
		{
			for (u32 i = 0; i < get_channel_count(); ++i)
			{
				if (!_value_inputs[i].is_editing())
					_value_inputs[i].refresh_field_data();
			}
		}

		_syncing_key_inputs = false;
	}

	void editor_widget_curve_edit_t::copy_primary_keys()
	{
		for (size_t curve_index = 1; curve_index < _curves.size; ++curve_index)
			_curves.data[curve_index].keys = _curves.data[0].keys;
	}

	bool editor_widget_curve_edit_t::is_key_selected(u32 key_index) const
	{
		return std::find(_selected_keys.begin(), _selected_keys.end(), key_index) != _selected_keys.end();
	}

	void editor_widget_curve_edit_t::clear_selection()
	{
		_selected_keys.resize(0);
		_selected_key = UINT32_MAX;
	}

	void editor_widget_curve_edit_t::keep_selected_key_sorted()
	{
		curve_def_t& curve = _curves.data[0];

		if (_selected_key == UINT32_MAX || _selected_key >= curve.keys.size())
			return;

		const u32 old_selected = _selected_key;

		while (_selected_key > 0 && curve.keys[_selected_key].time < curve.keys[_selected_key - 1].time)
		{
			std::swap(curve.keys[_selected_key], curve.keys[_selected_key - 1]);
			--_selected_key;
		}

		while (_selected_key + 1 < curve.keys.size() && curve.keys[_selected_key].time > curve.keys[_selected_key + 1].time)
		{
			std::swap(curve.keys[_selected_key], curve.keys[_selected_key + 1]);
			++_selected_key;
		}

		if (old_selected != _selected_key)
		{
			_selected_keys.resize(0);
			_selected_keys.push_back(_selected_key);
		}
	}

	void editor_widget_curve_edit_t::sort_and_remap_selection()
	{
		vector_t<curve_key_t>& keys = _curves.data[0].keys;

		if (keys.size() <= 1)
			return;

		frame_vector_t<u32> order = {};
		order.resize(keys.size());

		for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
			order[i] = i;

		std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return keys[a].time < keys[b].time; });

		frame_vector_t<u32>			inv	   = {};
		frame_vector_t<curve_key_t> sorted = {};
		inv.resize(keys.size());
		sorted.reserve(keys.size());

		for (u32 new_idx = 0; new_idx < static_cast<u32>(order.size()); ++new_idx)
		{
			inv[order[new_idx]] = new_idx;
			sorted.push_back(keys[order[new_idx]]);
		}

		for (size_t i = 0; i < keys.size(); ++i)
			keys[i] = sorted[i];

		if (_selected_key < inv.size())
			_selected_key = inv[_selected_key];

		for (u32& sel : _selected_keys)
		{
			if (sel < inv.size())
				sel = inv[sel];
		}

		for (drag_key_snapshot_t& snap : _drag_initial_keys)
		{
			if (snap.key_index < inv.size())
				snap.key_index = inv[snap.key_index];
		}
	}

	void editor_widget_curve_edit_t::select_key(u32 key_index, u32 channel)
	{
		_selected_keys.resize(0);

		if (key_index != UINT32_MAX)
			_selected_keys.push_back(key_index);

		_selected_key	= key_index;
		_active_channel = channel;
		refresh_channel_cards();
		sync_key_inspector();
	}

	void editor_widget_curve_edit_t::select_all_keys()
	{
		const curve_def_t& curve = _curves.data[0];
		_selected_keys.resize(0);
		_selected_keys.reserve(curve.keys.size());

		for (u32 i = 0; i < static_cast<u32>(curve.keys.size()); ++i)
			_selected_keys.push_back(i);

		_selected_key = curve.keys.empty() ? UINT32_MAX : 0u;
		sync_key_inspector();
	}

	void editor_widget_curve_edit_t::update_marquee_selection()
	{
		const rectf_t	   plot	 = get_plot_rect();
		const curve_def_t& curve = _curves.data[0];
		const f32		   min_x = math::min(_marquee_start.x, _marquee_curr.x);
		const f32		   max_x = math::max(_marquee_start.x, _marquee_curr.x);
		const f32		   min_y = math::min(_marquee_start.y, _marquee_curr.y);
		const f32		   max_y = math::max(_marquee_start.y, _marquee_curr.y);

		_selected_keys.assign(_marquee_base_selection.begin(), _marquee_base_selection.end());

		for (u32 k = 0; k < static_cast<u32>(curve.keys.size()); ++k)
		{
			const curve_key_t& key = curve.keys[k];
			const f32		   kx  = plot.x + key.time * plot.w;
			const f32		   ky  = value_to_screen_y(plot, (&key.value.x)[_active_channel]);

			if (kx < min_x || kx > max_x || ky < min_y || ky > max_y)
				continue;

			if (!is_key_selected(k))
				_selected_keys.push_back(k);
		}

		if (_selected_keys.empty())
			_selected_key = UINT32_MAX;
		else if (_selected_key == UINT32_MAX || !is_key_selected(_selected_key))
			_selected_key = _selected_keys.front();

		sync_key_inspector();
	}

	void editor_widget_curve_edit_t::add_key_at(f32 time, f32 active_channel_value, bool override_active_channel)
	{
		curve_def_t& curve = _curves.data[0];
		const f32	 t	   = math::clamp(time, 0.0f, 1.0f);
		vec4f_t		 value = curve.evaluate(t);

		if (override_active_channel)
			(&value.x)[_active_channel] = math::clamp(active_channel_value, get_min_value(), get_max_value());

		if (_callbacks.edit_begin != nullptr)
			_callbacks.edit_begin(_callbacks.user_data);

		curve.keys.push_back({.value = value, .time = t});
		_selected_key = static_cast<u32>(curve.keys.size() - 1);
		_selected_keys.resize(0);
		_selected_keys.push_back(_selected_key);
		keep_selected_key_sorted();
		copy_primary_keys();
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);

		if (_callbacks.edit_submitted != nullptr)
			_callbacks.edit_submitted(_callbacks.user_data);
	}

	void editor_widget_curve_edit_t::delete_key(u32 key_index)
	{
		curve_def_t& curve = _curves.data[0];

		if (curve.keys.size() <= 1 || key_index >= curve.keys.size())
			return;

		if (_callbacks.edit_begin != nullptr)
			_callbacks.edit_begin(_callbacks.user_data);

		curve.keys.erase(curve.keys.begin() + static_cast<ptrdiff_t>(key_index));
		copy_primary_keys();

		const u32 next_sel = key_index >= curve.keys.size() ? static_cast<u32>(curve.keys.size() - 1) : key_index;
		_selected_key	   = next_sel;
		_selected_keys.resize(0);
		_selected_keys.push_back(next_sel);
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);

		if (_callbacks.edit_submitted != nullptr)
			_callbacks.edit_submitted(_callbacks.user_data);
	}

	void editor_widget_curve_edit_t::delete_selected_keys()
	{
		curve_def_t& curve = _curves.data[0];

		if (_selected_keys.empty() || curve.keys.size() <= 1)
			return;

		frame_vector_t<u32> sorted(_selected_keys.begin(), _selected_keys.end());
		std::sort(sorted.begin(), sorted.end(), [](u32 a, u32 b) { return a > b; });

		if (_callbacks.edit_begin != nullptr)
			_callbacks.edit_begin(_callbacks.user_data);

		u32 last_erased = 0;

		for (u32 idx : sorted)
		{
			if (curve.keys.size() <= 1)
				break;

			if (idx >= curve.keys.size())
				continue;

			curve.keys.erase(curve.keys.begin() + static_cast<ptrdiff_t>(idx));
			last_erased = idx;
		}

		copy_primary_keys();

		const u32 next_sel = last_erased >= curve.keys.size() ? static_cast<u32>(curve.keys.size() - 1) : last_erased;
		_selected_key	   = next_sel;
		_selected_keys.resize(0);
		_selected_keys.push_back(next_sel);
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);

		if (_callbacks.edit_submitted != nullptr)
			_callbacks.edit_submitted(_callbacks.user_data);
	}

	void editor_widget_curve_edit_t::apply_preset(u32 preset_index)
	{
		curve_def_t& curve = _curves.data[0];

		if (_callbacks.edit_begin != nullptr)
			_callbacks.edit_begin(_callbacks.user_data);

		if (is_color_curve())
		{
			curve.keys.resize(0);

			switch (preset_index)
			{
			case 0:
				curve.keys.push_back({.value = {1.0f, 0.92f, 0.35f, 1.0f}, .time = 0.0f});
				curve.keys.push_back({.value = {1.0f, 0.28f, 0.03f, 1.0f}, .time = 0.45f});
				curve.keys.push_back({.value = {0.45f, 0.02f, 0.01f, 0.0f}, .time = 1.0f});
				break;
			case 1:
				curve.keys.push_back({.value = {0.72f, 0.02f, 0.48f, 1.0f}, .time = 0.0f});
				curve.keys.push_back({.value = {0.10f, 0.52f, 1.0f, 0.9f}, .time = 0.55f});
				curve.keys.push_back({.value = {0.10f, 0.52f, 1.0f, 0.0f}, .time = 1.0f});
				break;
			case 2:
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 1.0f}, .time = 0.0f});
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 0.0f}, .time = 1.0f});
				break;
			case 3:
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 0.0f}, .time = 0.0f});
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 1.0f}, .time = 0.25f});
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 1.0f}, .time = 0.75f});
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 0.0f}, .time = 1.0f});
				break;
			default:
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 0.0f}, .time = 0.0f});
				curve.keys.push_back({.value = {1.0f, 1.0f, 1.0f, 1.0f}, .time = 1.0f});
				break;
			}
		}
		else
		{
			const u32  ch			  = _active_channel;
			const auto set_preset_pts = [&](span_t<const vec2f_t> pts) {
				vector_t<curve_key_t> next_keys = {};
				next_keys.reserve(pts.size);

				for (size_t i = 0; i < pts.size; ++i)
				{
					vec4f_t v  = curve.evaluate(pts.data[i].x);
					(&v.x)[ch] = pts.data[i].y;
					next_keys.push_back({.value = v, .time = pts.data[i].x});
				}

				curve.keys = std::move(next_keys);
			};

			switch (preset_index)
			{
			case 0: {
				const vec2f_t pts[2] = {{0.0f, 1.0f}, {1.0f, 1.0f}};
				set_preset_pts({pts, 2});
				break;
			}
			case 1: {
				const vec2f_t pts[2] = {{0.0f, 0.0f}, {1.0f, 1.0f}};
				set_preset_pts({pts, 2});
				break;
			}
			case 2: {
				const vec2f_t pts[2] = {{0.0f, 1.0f}, {1.0f, 0.0f}};
				set_preset_pts({pts, 2});
				break;
			}
			case 3: {
				const vec2f_t pts[5] = {{0.0f, 0.0f}, {0.25f, 0.72f}, {0.5f, 1.0f}, {0.75f, 0.72f}, {1.0f, 0.0f}};
				set_preset_pts({pts, 5});
				break;
			}
			default: {
				const vec2f_t pts[5] = {{0.0f, 0.0f}, {0.25f, 0.12f}, {0.5f, 0.5f}, {0.75f, 0.88f}, {1.0f, 1.0f}};
				set_preset_pts({pts, 5});
				break;
			}
			}
		}

		_selected_key = 0;
		_selected_keys.resize(0);
		_selected_keys.push_back(0);
		copy_primary_keys();
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);

		if (_callbacks.edit_submitted != nullptr)
			_callbacks.edit_submitted(_callbacks.user_data);
	}

	void editor_widget_curve_edit_t::reset_curve()
	{
		curve_def_t& curve = _curves.data[0];

		if (_callbacks.edit_begin != nullptr)
			_callbacks.edit_begin(_callbacks.user_data);

		curve.keys.resize(0);

		if (is_color_curve())
		{
			curve.keys.push_back({.value = vec4f_t::one, .time = 0.0f});
			curve.keys.push_back({.value = vec4f_t::one, .time = 1.0f});
		}
		else
		{
			curve.keys.push_back({.value = vec4f_t::zero, .time = 0.0f});
			curve.keys.push_back({.value = vec4f_t::one, .time = 1.0f});
		}

		_selected_key = 0;
		_selected_keys.resize(0);
		_selected_keys.push_back(0);
		copy_primary_keys();
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);

		if (_callbacks.edit_submitted != nullptr)
			_callbacks.edit_submitted(_callbacks.user_data);
	}

	u32 editor_widget_curve_edit_t::get_channel_count() const
	{
		switch (_curves.data[0].type)
		{
		case curve_type_e::x:
			return 1;
		case curve_type_e::xy:
			return 2;
		case curve_type_e::xyz:
			return 3;
		default:
			return 4;
		}
	}

	bool editor_widget_curve_edit_t::is_color_curve() const
	{
		return _curves.data[0].type == curve_type_e::color;
	}

	f32 editor_widget_curve_edit_t::get_min_value() const
	{
		return (is_color_curve() || _unipolar_range) ? 0.0f : -1.0f;
	}

	f32 editor_widget_curve_edit_t::get_max_value() const
	{
		return 1.0f;
	}

	bool editor_widget_curve_edit_t::is_snap_active() const
	{
		return _snap_enabled || process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
	}

	vec4f_t editor_widget_curve_edit_t::get_channel_color(u32 channel) const
	{
		const editor_theme_t& theme = editor_theme_t::get();

		if (is_color_curve())
		{
			switch (channel)
			{
			case 0:
				return theme.color_accent_err_light;
			case 1:
				return theme.color_accent_green;
			case 2:
				return theme.color_accent1;
			default:
				return theme.color_highlight;
			}
		}

		switch (channel)
		{
		case 0:
			return theme.color_accent0_light;
		case 1:
			return theme.color_accent_green;
		case 2:
			return theme.color_accent1;
		default:
			return theme.color_highlight;
		}
	}

	rectf_t editor_widget_curve_edit_t::get_plot_rect() const
	{
		const ui::layout_out_t& out	  = _ui->get_tree().out(_canvas);
		const f32				scale = ui::get_valid_scale(_ui->get_ui_scale());

		return {
			out.pos.x + CURVE_EDIT_AXIS_LEFT * scale,
			out.pos.y + CURVE_EDIT_AXIS_TOP * scale,
			math::max(1.0f, out.size.x - (CURVE_EDIT_AXIS_LEFT + CURVE_EDIT_AXIS_RIGHT) * scale),
			math::max(1.0f, out.size.y - (CURVE_EDIT_AXIS_TOP + CURVE_EDIT_AXIS_BOTTOM) * scale),
		};
	}

	rectf_t editor_widget_curve_edit_t::get_gradient_strip_rect() const
	{
		const ui::layout_out_t& out	  = _ui->get_tree().out(_gradient_bar);
		const f32				scale = ui::get_valid_scale(_ui->get_ui_scale());

		return {
			out.pos.x + CURVE_EDIT_AXIS_LEFT * scale,
			out.pos.y + 2.0f * scale,
			math::max(1.0f, out.size.x - (CURVE_EDIT_AXIS_LEFT + CURVE_EDIT_AXIS_RIGHT) * scale),
			CURVE_EDIT_GRADIENT_STRIP_H * scale,
		};
	}

	f32 editor_widget_curve_edit_t::value_to_screen_y(const rectf_t& plot, f32 value) const
	{
		const f32 min_v = get_min_value();
		const f32 max_v = get_max_value();
		const f32 norm	= (value - min_v) / (max_v - min_v);
		return plot.y + (1.0f - norm) * plot.h;
	}

	f32 editor_widget_curve_edit_t::screen_y_to_value(const rectf_t& plot, f32 y) const
	{
		const f32 min_v = get_min_value();
		const f32 max_v = get_max_value();
		const f32 norm	= 1.0f - (y - plot.y) / plot.h;
		return math::clamp(min_v + norm * (max_v - min_v), min_v, max_v);
	}

	bool editor_widget_curve_edit_t::find_key(const vec2f_t& position, f32 radius, u32& out_key, u32& out_channel) const
	{
		const rectf_t	   plot			 = get_plot_rect();
		const curve_def_t& curve		 = _curves.data[0];
		const u32		   channel_count = get_channel_count();
		const f32		   radius_sqr	 = radius * radius;
		f32				   best_dist_sqr = radius_sqr;
		bool			   found		 = false;

		// prioritize active channel when keys overlap at the same screen location
		for (u32 pass = 0; pass < 2; ++pass)
		{
			for (u32 key_index = 0; key_index < curve.keys.size(); ++key_index)
			{
				for (u32 channel = 0; channel < channel_count; ++channel)
				{
					if ((pass == 0 && channel != _active_channel) || (pass == 1 && channel == _active_channel))
						continue;

					const curve_key_t& key			= curve.keys[key_index];
					const f32		   value		= (&key.value.x)[channel];
					const vec2f_t	   key_pos		= {plot.x + key.time * plot.w, value_to_screen_y(plot, value)};
					const f32		   distance_sqr = (key_pos - position).magnitude_sqr();

					if (distance_sqr > best_dist_sqr)
						continue;

					best_dist_sqr = distance_sqr;
					out_key		  = key_index;
					out_channel	  = channel;
					found		  = true;
				}
			}

			if (found)
				return true;
		}

		return false;
	}

	bool editor_widget_curve_edit_t::find_gradient_stop(const vec2f_t& position, f32 radius, u32& out_key) const
	{
		const rectf_t	   strip	 = get_gradient_strip_rect();
		const curve_def_t& curve	 = _curves.data[0];
		f32				   best_dist = radius;
		bool			   found	 = false;

		for (u32 key_index = 0; key_index < curve.keys.size(); ++key_index)
		{
			const f32 sx   = strip.x + curve.keys[key_index].time * strip.w;
			const f32 dist = math::abs(position.x - sx);

			if (dist > best_dist)
				continue;

			best_dist = dist;
			out_key	  = key_index;
			found	  = true;
		}

		return found;
	}

	void editor_widget_curve_edit_t::apply_canvas_position(const vec2f_t& position)
	{
		const rectf_t plot	= get_plot_rect();
		curve_def_t&  curve = _curves.data[0];
		const f32	  min_v = get_min_value();
		const f32	  max_v = get_max_value();

		if (_drag_initial_keys.size() <= 1)
		{
			curve_key_t& key = curve.keys[_selected_key];
			f32			 t	 = math::clamp((position.x - plot.x) / plot.w, 0.0f, 1.0f);
			f32			 v	 = screen_y_to_value(plot, position.y);

			if (is_snap_active())
			{
				t = math::clamp(math::round(t / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP, 0.0f, 1.0f);
				v = math::clamp(math::round(v / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP, min_v, max_v);
			}

			key.time						= t;
			(&key.value.x)[_active_channel] = v;
			keep_selected_key_sorted();
		}
		else
		{
			const f32 v_span = max_v - min_v;
			f32		  dt	 = (position.x - _drag_start_pos.x) / plot.w;
			f32		  dv	 = -((position.y - _drag_start_pos.y) / plot.h) * v_span;

			if (is_snap_active() && _drag_anchor_index < _drag_initial_keys.size())
			{
				const drag_key_snapshot_t& anchor = _drag_initial_keys[_drag_anchor_index];
				const f32				   snap_t = math::round((anchor.time + dt) / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP;
				const f32				   snap_v = math::round((anchor.value + dv) / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP;
				dt								  = snap_t - anchor.time;
				dv								  = snap_v - anchor.value;
			}

			f32 min_dt = -1.0f;
			f32 max_dt = 1.0f;
			f32 min_dv = -v_span;
			f32 max_dv = v_span;

			for (const drag_key_snapshot_t& snap : _drag_initial_keys)
			{
				min_dt = math::max(min_dt, -snap.time);
				max_dt = math::min(max_dt, 1.0f - snap.time);
				min_dv = math::max(min_dv, min_v - snap.value);
				max_dv = math::min(max_dv, max_v - snap.value);
			}

			dt			  = math::clamp(dt, min_dt, max_dt);
			dv			  = math::clamp(dv, min_dv, max_dv);
			_drag_last_dt = dt;
			_drag_last_dv = dv;

			for (const drag_key_snapshot_t& snap : _drag_initial_keys)
			{
				if (snap.key_index >= curve.keys.size())
					continue;

				curve.keys[snap.key_index].time						   = math::clamp(snap.time + dt, 0.0f, 1.0f);
				(&curve.keys[snap.key_index].value.x)[_active_channel] = math::clamp(snap.value + dv, min_v, max_v);
			}

			sort_and_remap_selection();
		}

		copy_primary_keys();
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);
	}

	void editor_widget_curve_edit_t::apply_gradient_position(const vec2f_t& position)
	{
		const rectf_t strip = get_gradient_strip_rect();
		curve_def_t&  curve = _curves.data[0];
		f32			  t		= math::clamp((position.x - strip.x) / strip.w, 0.0f, 1.0f);

		if (is_snap_active())
			t = math::clamp(math::round(t / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP, 0.0f, 1.0f);

		curve.keys[_selected_key].time = t;
		keep_selected_key_sorted();
		copy_primary_keys();
		sync_key_inspector();

		if (_callbacks.edited != nullptr)
			_callbacks.edited(_callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_channel_clicked(bool toggled, void* user_data)
	{
		const indexed_context_t& ctx = *static_cast<const indexed_context_t*>(user_data);
		ctx.edit->_active_channel	 = ctx.index;
		ctx.edit->refresh_channel_cards();
	}

	void editor_widget_curve_edit_t::on_range_bipolar_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		edit._unipolar_range			 = false;
		edit.refresh_range_buttons();
	}

	void editor_widget_curve_edit_t::on_range_unipolar_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		edit._unipolar_range			 = true;
		edit.refresh_range_buttons();
	}

	void editor_widget_curve_edit_t::on_snap_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_widget_curve_edit_t*>(user_data)->_snap_enabled = toggled;
	}

	void editor_widget_curve_edit_t::on_reset_clicked(bool toggled, void* user_data)
	{
		static_cast<editor_widget_curve_edit_t*>(user_data)->reset_curve();
	}

	void editor_widget_curve_edit_t::on_prev_key_clicked(bool toggled, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._selected_key != UINT32_MAX && edit._selected_key > 0)
			edit.select_key(edit._selected_key - 1, edit._active_channel);
	}

	void editor_widget_curve_edit_t::on_next_key_clicked(bool toggled, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._selected_key != UINT32_MAX && edit._selected_key + 1 < edit._curves.data[0].keys.size())
			edit.select_key(edit._selected_key + 1, edit._active_channel);
	}

	void editor_widget_curve_edit_t::on_add_key_clicked(bool toggled, void* user_data)
	{
		editor_widget_curve_edit_t& edit  = *static_cast<editor_widget_curve_edit_t*>(user_data);
		const curve_def_t&			curve = edit._curves.data[0];
		f32							t	  = 0.5f;

		if (edit._selected_key != UINT32_MAX && edit._selected_key < curve.keys.size())
		{
			if (edit._selected_key + 1 < curve.keys.size())
				t = (curve.keys[edit._selected_key].time + curve.keys[edit._selected_key + 1].time) * 0.5f;
			else if (curve.keys[edit._selected_key].time < 0.98f)
				t = (curve.keys[edit._selected_key].time + 1.0f) * 0.5f;
			else if (edit._selected_key > 0)
				t = (curve.keys[edit._selected_key - 1].time + curve.keys[edit._selected_key].time) * 0.5f;
		}

		edit.add_key_at(t, 0.0f, false);
	}

	void editor_widget_curve_edit_t::on_delete_key_clicked(bool toggled, void* user_data)
	{
		static_cast<editor_widget_curve_edit_t*>(user_data)->delete_selected_keys();
	}

	void editor_widget_curve_edit_t::on_preset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		const indexed_context_t& ctx = *static_cast<const indexed_context_t*>(user_data);
		ctx.edit->apply_preset(ctx.index);
	}

	void editor_widget_curve_edit_t::on_canvas_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		editor_widget_curve_edit_t& edit	= *static_cast<editor_widget_curve_edit_t*>(user_data);
		const bool					shift	= process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);
		u32							key		= UINT32_MAX;
		u32							channel = 0;

		if (!edit.find_key(pos, CURVE_EDIT_KEY_HIT_RADIUS * ui::get_valid_scale(edit._ui->get_ui_scale()), key, channel))
		{
			if (button == ui::mouse_button_e::left && !shift)
			{
				edit.clear_selection();
				edit.sync_key_inspector();
			}

			return;
		}

		if (button == ui::mouse_button_e::right)
		{
			if (!edit.is_key_selected(key))
				edit.select_key(key, channel);

			edit.delete_selected_keys();
			return;
		}

		if (shift)
		{
			const auto it = std::find(edit._selected_keys.begin(), edit._selected_keys.end(), key);

			if (it != edit._selected_keys.end())
			{
				edit._selected_keys.erase(it);

				if (edit._selected_key == key)
					edit._selected_key = edit._selected_keys.empty() ? UINT32_MAX : edit._selected_keys.back();
			}
			else
			{
				edit._selected_keys.push_back(key);
				edit._selected_key	 = key;
				edit._active_channel = channel;
				edit.refresh_channel_cards();
			}

			edit.sync_key_inspector();
			return;
		}

		if (edit.is_key_selected(key) && edit._selected_keys.size() > 1)
		{
			edit._selected_key	 = key;
			edit._active_channel = channel;
			edit.refresh_channel_cards();
			edit.sync_key_inspector();
			return;
		}

		edit.select_key(key, channel);
	}

	void editor_widget_curve_edit_t::on_canvas_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		const rectf_t				plot = edit.get_plot_rect();
		f32							t	 = math::clamp((pos.x - plot.x) / plot.w, 0.0f, 1.0f);
		f32							v	 = edit.screen_y_to_value(plot, pos.y);

		if (edit.is_snap_active())
		{
			t = math::clamp(math::round(t / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP, 0.0f, 1.0f);
			v = math::clamp(math::round(v / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP, edit.get_min_value(), edit.get_max_value());
		}

		edit.add_key_at(t, v, true);
	}

	void editor_widget_curve_edit_t::on_canvas_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		edit._hovering_canvas			 = true;
		edit._hover_pos					 = pos;
		u32 key							 = UINT32_MAX;
		u32 channel						 = 0;

		if (edit.find_key(pos, CURVE_EDIT_KEY_HIT_RADIUS * ui::get_valid_scale(edit._ui->get_ui_scale()), key, channel))
		{
			edit._hovered_key	  = key;
			edit._hovered_channel = channel;
		}
		else
		{
			edit._hovered_key = UINT32_MAX;
		}
	}

	void editor_widget_curve_edit_t::on_canvas_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		edit._hovering_canvas			 = false;
		edit._hovered_key				 = UINT32_MAX;
	}

	void editor_widget_curve_edit_t::on_canvas_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		if (router.is_pressed(ui::mouse_button_e::left) != id)
			return;

		editor_widget_curve_edit_t& edit	  = *static_cast<editor_widget_curve_edit_t*>(user_data);
		const vec2f_t				press_pos = pos - delta;
		u32							key		  = UINT32_MAX;
		u32							channel	  = 0;

		if (!edit.find_key(press_pos, CURVE_EDIT_KEY_HIT_RADIUS * ui::get_valid_scale(edit._ui->get_ui_scale()), key, channel))
		{
			const bool shift = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

			edit._marquee_selecting = true;
			edit._marquee_start		= press_pos;
			edit._marquee_curr		= pos;
			edit._marquee_base_selection.resize(0);

			if (shift)
				edit._marquee_base_selection.assign(edit._selected_keys.begin(), edit._selected_keys.end());

			edit.update_marquee_selection();
			return;
		}

		if (!edit.is_key_selected(key))
		{
			edit.select_key(key, channel);
		}
		else
		{
			edit._selected_key	 = key;
			edit._active_channel = channel;
			edit.refresh_channel_cards();
		}

		const curve_def_t& curve = edit._curves.data[0];
		edit._drag_initial_keys.resize(0);
		edit._drag_initial_keys.reserve(edit._selected_keys.size());
		edit._drag_anchor_index = 0;

		for (u32 i = 0; i < static_cast<u32>(edit._selected_keys.size()); ++i)
		{
			const u32 sel_idx = edit._selected_keys[i];

			if (sel_idx >= curve.keys.size())
				continue;

			if (sel_idx == key)
				edit._drag_anchor_index = static_cast<u32>(edit._drag_initial_keys.size());

			edit._drag_initial_keys.push_back({
				.key_index = sel_idx,
				.time	   = curve.keys[sel_idx].time,
				.value	   = (&curve.keys[sel_idx].value.x)[edit._active_channel],
			});
		}

		edit._drag_start_pos = press_pos;
		edit._drag_last_dt	 = 0.0f;
		edit._drag_last_dv	 = 0.0f;
		edit._dragging		 = true;

		if (edit._callbacks.edit_begin != nullptr)
			edit._callbacks.edit_begin(edit._callbacks.user_data);

		edit.apply_canvas_position(pos);
	}

	void editor_widget_curve_edit_t::on_canvas_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._marquee_selecting)
		{
			edit._marquee_curr = pos;
			edit.update_marquee_selection();
		}
		else if (edit._dragging)
		{
			edit.apply_canvas_position(pos);
		}
	}

	void editor_widget_curve_edit_t::on_canvas_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._marquee_selecting)
		{
			edit._marquee_selecting = false;
			edit._marquee_base_selection.resize(0);
			return;
		}

		if (!edit._dragging)
			return;

		edit._dragging = false;
		edit._drag_initial_keys.resize(0);

		if (edit._callbacks.edit_submitted != nullptr)
			edit._callbacks.edit_submitted(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_canvas_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action == ui::key_action_e::release)
			return;

		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		const bool					ctrl = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (ev.action == ui::key_action_e::press && ctrl && ev.key == static_cast<u16>(input_code_e::key_a))
		{
			edit.select_all_keys();
			return;
		}

		if (edit._selected_keys.empty())
			return;

		const bool is_delete = ev.key == static_cast<u16>(input_code_e::key_delete) || ev.key == static_cast<u16>(input_code_e::key_backspace) || (!ctrl && ev.key == static_cast<u16>(input_code_e::key_x));

		if (ev.action == ui::key_action_e::press && is_delete)
			edit.delete_selected_keys();
		else if (ev.key == static_cast<u16>(input_code_e::key_left) && edit._selected_key != UINT32_MAX && edit._selected_key > 0)
			edit.select_key(edit._selected_key - 1, edit._active_channel);
		else if (ev.key == static_cast<u16>(input_code_e::key_right) && edit._selected_key != UINT32_MAX && edit._selected_key + 1 < edit._curves.data[0].keys.size())
			edit.select_key(edit._selected_key + 1, edit._active_channel);
	}

	void editor_widget_curve_edit_t::on_gradient_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		u32							key	 = UINT32_MAX;

		if (!edit.find_gradient_stop(pos, CURVE_EDIT_STOP_HIT_RADIUS * ui::get_valid_scale(edit._ui->get_ui_scale()), key))
			return;

		edit.select_key(key, edit._active_channel);

		if (button == ui::mouse_button_e::right)
			edit.delete_key(key);
	}

	void editor_widget_curve_edit_t::on_gradient_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		editor_widget_curve_edit_t& edit  = *static_cast<editor_widget_curve_edit_t*>(user_data);
		const rectf_t				strip = edit.get_gradient_strip_rect();
		f32							t	  = math::clamp((pos.x - strip.x) / strip.w, 0.0f, 1.0f);

		if (edit.is_snap_active())
			t = math::clamp(math::round(t / CURVE_EDIT_SNAP_STEP) * CURVE_EDIT_SNAP_STEP, 0.0f, 1.0f);

		edit.add_key_at(t, 0.0f, false);
	}

	void editor_widget_curve_edit_t::on_gradient_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);
		u32							key	 = UINT32_MAX;

		if (!edit.find_gradient_stop(pos, CURVE_EDIT_STOP_HIT_RADIUS * ui::get_valid_scale(edit._ui->get_ui_scale()), key))
			return;

		edit.select_key(key, edit._active_channel);
		edit._dragging_gradient = true;

		if (edit._callbacks.edit_begin != nullptr)
			edit._callbacks.edit_begin(edit._callbacks.user_data);

		edit.apply_gradient_position(pos);
	}

	void editor_widget_curve_edit_t::on_gradient_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._dragging_gradient)
			edit.apply_gradient_position(pos);
	}

	void editor_widget_curve_edit_t::on_gradient_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (!edit._dragging_gradient)
			return;

		edit._dragging_gradient = false;

		if (edit._callbacks.edit_submitted != nullptr)
			edit._callbacks.edit_submitted(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_key_field_edit_begin(void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._syncing_key_inputs)
			return;

		if (edit._callbacks.edit_begin != nullptr)
			edit._callbacks.edit_begin(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_key_time_edited(void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._syncing_key_inputs || edit._selected_key == UINT32_MAX || edit._selected_key >= edit._curves.data[0].keys.size())
			return;

		edit._curves.data[0].keys[edit._selected_key].time = math::clamp(edit._key_time_proxy, 0.0f, 1.0f);
		edit.keep_selected_key_sorted();
		edit.copy_primary_keys();
		edit.sync_key_inspector();

		if (edit._callbacks.edited != nullptr)
			edit._callbacks.edited(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_key_value_edited(void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._syncing_key_inputs || edit._selected_key == UINT32_MAX || edit._selected_key >= edit._curves.data[0].keys.size())
			return;

		const f32 min_v = edit.get_min_value();
		const f32 max_v = edit.get_max_value();

		for (u32 i = 0; i < edit.get_channel_count(); ++i)
			(&edit._key_value_proxy.x)[i] = math::clamp((&edit._key_value_proxy.x)[i], min_v, max_v);

		edit._curves.data[0].keys[edit._selected_key].value = edit._key_value_proxy;
		edit.copy_primary_keys();

		if (edit._callbacks.edited != nullptr)
			edit._callbacks.edited(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_key_color_edited(void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._syncing_key_inputs || edit._selected_key == UINT32_MAX || edit._selected_key >= edit._curves.data[0].keys.size())
			return;

		const vec4f_t clamped{
			math::clamp(edit._key_color_proxy.x, 0.0f, 1.0f),
			math::clamp(edit._key_color_proxy.y, 0.0f, 1.0f),
			math::clamp(edit._key_color_proxy.z, 0.0f, 1.0f),
			math::clamp(edit._key_color_proxy.w, 0.0f, 1.0f),
		};

		edit._curves.data[0].keys[edit._selected_key].value = clamped;
		edit._key_value_proxy								= clamped;
		edit.copy_primary_keys();

		edit._syncing_key_inputs = true;

		if (!edit._alpha_input.is_editing())
			edit._alpha_input.refresh_field_data();

		edit._syncing_key_inputs = false;

		if (edit._callbacks.edited != nullptr)
			edit._callbacks.edited(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_key_alpha_edited(void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._syncing_key_inputs || edit._selected_key == UINT32_MAX || edit._selected_key >= edit._curves.data[0].keys.size())
			return;

		const f32 alpha										  = math::clamp(edit._key_value_proxy.w, 0.0f, 1.0f);
		edit._curves.data[0].keys[edit._selected_key].value.w = alpha;
		edit._key_color_proxy.w								  = alpha;
		edit.copy_primary_keys();

		edit._syncing_key_inputs = true;
		edit._color_field.refresh_field_data();
		edit._syncing_key_inputs = false;

		if (edit._callbacks.edited != nullptr)
			edit._callbacks.edited(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::on_key_field_edit_submitted(void* user_data)
	{
		editor_widget_curve_edit_t& edit = *static_cast<editor_widget_curve_edit_t*>(user_data);

		if (edit._syncing_key_inputs)
			return;

		if (edit._callbacks.edit_submitted != nullptr)
			edit._callbacks.edit_submitted(edit._callbacks.user_data);
	}

	void editor_widget_curve_edit_t::draw_toolbar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_curve_edit_t& edit = *static_cast<const editor_widget_curve_edit_t*>(user_data);
		const ui::layout_out_t&			  out  = edit._ui->get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const editor_theme_t&		theme	   = editor_theme_t::get();
		const f32					scale	   = ui::get_valid_scale(edit._ui->get_ui_scale());
		const u32					draw_order = edit._ui->get_tree().draw_order(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t bar_rect{
			.fill_color_a	   = theme.color_subgroup_body,
			.fill_color_b	   = theme.color_subgroup_body,
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect(out.pos, out.pos + out.size, bar_rect, state, draw_order);
	}

	void editor_widget_curve_edit_t::draw_canvas(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_curve_edit_t& edit		 = *static_cast<const editor_widget_curve_edit_t*>(user_data);
		const ui::layout_out_t&			  out		 = edit._ui->get_tree().out(id);
		const editor_theme_t&			  theme		 = editor_theme_t::get();
		const f32						  scale		 = ui::get_valid_scale(edit._ui->get_ui_scale());
		const u32						  draw_order = edit._ui->get_tree().draw_order(id);
		const rectf_t					  plot		 = edit.get_plot_rect();
		const ui::ui_render_state_t		  state{.pipeline = paint.get_pipelines().default_pipeline};

		// frame background
		const ui::vg_rect_paint_t frame_rect{
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect(out.pos, out.pos + out.size, frame_rect, state, draw_order);

		// hierarchical grid lines
		const ui::vg_line_paint_t minor_grid{.color = theme.color_frame_light, .thickness = scale};
		const ui::vg_line_paint_t major_grid{.color = theme.color_panel, .thickness = scale};
		const ui::vg_line_paint_t zero_grid{.color = theme.color_panel_light1, .thickness = 1.25f * scale};

		for (u32 i = 0; i <= 8; ++i)
		{
			const f32				   frac	 = static_cast<f32>(i) * 0.125f;
			const f32				   x	 = plot.x + plot.w * frac;
			const ui::vg_line_paint_t& style = (i & 1u) == 0 ? major_grid : minor_grid;
			canvas.add_line({x, plot.y}, {x, plot.y + plot.h}, style, state, draw_order);
		}

		for (u32 i = 0; i <= 8; ++i)
		{
			const f32				   frac	 = static_cast<f32>(i) * 0.125f;
			const f32				   y	 = plot.y + plot.h * frac;
			const bool				   is_0	 = (!edit.is_color_curve() && !edit._unipolar_range) ? (i == 4) : (i == 8);
			const ui::vg_line_paint_t& style = is_0 ? zero_grid : ((i & 1u) == 0 ? major_grid : minor_grid);
			canvas.add_line({plot.x, y}, {plot.x + plot.w, y}, style, state, draw_order);
		}

		// subtle cursor hover crosshair
		if (edit._hovering_canvas && !edit._dragging && edit._hover_pos.x >= plot.x && edit._hover_pos.x <= plot.x + plot.w && edit._hover_pos.y >= plot.y && edit._hover_pos.y <= plot.y + plot.h)
		{
			vec4f_t cross_col = theme.color_panel_light2;
			cross_col.w		  = 0.35f;
			const ui::vg_line_paint_t cross_line{.color = cross_col, .thickness = scale};
			canvas.add_line({edit._hover_pos.x, plot.y}, {edit._hover_pos.x, plot.y + plot.h}, cross_line, state, draw_order);
			canvas.add_line({plot.x, edit._hover_pos.y}, {plot.x + plot.w, edit._hover_pos.y}, cross_line, state, draw_order);
		}

		const curve_def_t& curve		 = edit._curves.data[0];
		const u32		   channel_count = edit.get_channel_count();
		const f32		   zero_y		 = edit.value_to_screen_y(plot, 0.0f);
		const bool		   step_mode	 = curve.interpolation == curve_interpolation_e::step;

		// draw area fill for active channel, then inactive curves, then active curve on top
		if (!curve.keys.empty())
		{
			const vec4f_t active_color = edit.get_channel_color(edit._active_channel);

			const auto draw_channel_curve = [&](u32 ch, bool is_active) {
				vec4f_t col = edit.get_channel_color(ch);

				if (!is_active)
					col.w = 0.55f;

				const ui::vg_line_paint_t line_paint{
					.color		  = col,
					.thickness	  = (is_active ? 2.1f : 1.3f) * scale,
					.aa_thickness = theme.aa_thickness * scale,
				};

				const f32	  first_val = (&curve.keys.front().value.x)[ch];
				const f32	  first_x	= plot.x + curve.keys.front().time * plot.w;
				const f32	  first_y	= edit.value_to_screen_y(plot, first_val);
				const vec2f_t start_pt	= {plot.x, first_y};

				if (curve.keys.front().time > MATH_EPS)
				{
					const vec2f_t end_pt = {first_x, first_y};

					if (is_active)
						emit_segment_area_fill(canvas, start_pt, end_pt, first_val, first_val, zero_y, active_color, state, draw_order);

					canvas.add_line(start_pt, end_pt, line_paint, state, draw_order);
				}

				for (size_t k = 1; k < curve.keys.size(); ++k)
				{
					const f32	  v0 = (&curve.keys[k - 1].value.x)[ch];
					const f32	  v1 = (&curve.keys[k].value.x)[ch];
					const vec2f_t p0 = {plot.x + curve.keys[k - 1].time * plot.w, edit.value_to_screen_y(plot, v0)};
					const vec2f_t p1 = {plot.x + curve.keys[k].time * plot.w, edit.value_to_screen_y(plot, v1)};

					if (step_mode)
					{
						const vec2f_t mid = {p1.x, p0.y};

						if (is_active)
							emit_segment_area_fill(canvas, p0, mid, v0, v0, zero_y, active_color, state, draw_order);

						canvas.add_line(p0, mid, line_paint, state, draw_order);
						canvas.add_line(mid, p1, line_paint, state, draw_order);
					}
					else
					{
						if (is_active)
							emit_segment_area_fill(canvas, p0, p1, v0, v1, zero_y, active_color, state, draw_order);

						canvas.add_line(p0, p1, line_paint, state, draw_order);
					}
				}

				const f32 last_val = (&curve.keys.back().value.x)[ch];
				const f32 last_x   = plot.x + curve.keys.back().time * plot.w;
				const f32 last_y   = edit.value_to_screen_y(plot, last_val);

				if (curve.keys.back().time < 1.0f - MATH_EPS)
				{
					const vec2f_t p0 = {last_x, last_y};
					const vec2f_t p1 = {plot.x + plot.w, last_y};

					if (is_active)
						emit_segment_area_fill(canvas, p0, p1, last_val, last_val, zero_y, active_color, state, draw_order);

					canvas.add_line(p0, p1, line_paint, state, draw_order);
				}
			};

			for (u32 ch = 0; ch < channel_count; ++ch)
			{
				if (ch != edit._active_channel)
					draw_channel_curve(ch, false);
			}

			draw_channel_curve(edit._active_channel, true);

			// vertical drop guides for selected keys
			vec4f_t guide = theme.color_panel_light2;
			guide.w		  = 0.55f;

			for (u32 sel_idx : edit._selected_keys)
			{
				if (sel_idx >= curve.keys.size())
					continue;

				const curve_key_t& sel_key = curve.keys[sel_idx];
				const f32		   sel_x   = plot.x + sel_key.time * plot.w;
				const f32		   sel_y   = edit.value_to_screen_y(plot, (&sel_key.value.x)[edit._active_channel]);
				canvas.add_line({sel_x, sel_y}, {sel_x, plot.y + plot.h}, {.color = guide, .thickness = scale}, state, draw_order);
			}

			// diamond keyframe handles (inactive channels first, active channel on top)
			const auto draw_channel_keys = [&](u32 ch, bool is_active) {
				const vec4f_t ch_col = edit.get_channel_color(ch);

				for (u32 k = 0; k < curve.keys.size(); ++k)
				{
					const curve_key_t& key		= curve.keys[k];
					const f32		   val		= (&key.value.x)[ch];
					const vec2f_t	   pos		= {plot.x + key.time * plot.w, edit.value_to_screen_y(plot, val)};
					const bool		   selected = is_active && edit.is_key_selected(k);
					const bool		   hovered	= k == edit._hovered_key && ch == edit._hovered_channel;

					if (selected)
					{
						const f32 outer_r = (CURVE_EDIT_KEY_RADIUS + 2.0f) * scale;
						const f32 inner_r = (CURVE_EDIT_KEY_RADIUS + 0.5f) * scale;
						emit_diamond(canvas, pos, outer_r, theme.color_text0, theme.aa_thickness * scale, state, draw_order);
						emit_diamond(canvas, pos, inner_r, theme.color_highlight, theme.aa_thickness * scale, state, draw_order);
					}
					else
					{
						if (hovered)
						{
							vec4f_t halo = theme.color_text0;
							halo.w		 = 0.65f;
							emit_diamond(canvas, pos, (CURVE_EDIT_KEY_RADIUS + 1.5f) * scale, halo, theme.aa_thickness * scale, state, draw_order);
						}

						vec4f_t border_col = ch_col;

						if (!is_active)
							border_col.w = 0.72f;

						const f32 outer_r = (is_active ? CURVE_EDIT_KEY_RADIUS : CURVE_EDIT_KEY_RADIUS - 0.8f) * scale;
						const f32 core_r  = math::max(1.5f * scale, outer_r - 1.8f * scale);
						emit_diamond(canvas, pos, outer_r, border_col, theme.aa_thickness * scale, state, draw_order);
						emit_diamond(canvas, pos, core_r, theme.color_frame, theme.aa_thickness * scale, state, draw_order);
					}
				}
			};

			for (u32 ch = 0; ch < channel_count; ++ch)
			{
				if (ch != edit._active_channel)
					draw_channel_keys(ch, false);
			}

			draw_channel_keys(edit._active_channel, true);
		}

		// marquee selection box
		if (edit._marquee_selecting)
		{
			const vec2f_t min_p{
				math::clamp(math::min(edit._marquee_start.x, edit._marquee_curr.x), plot.x, plot.x + plot.w),
				math::clamp(math::min(edit._marquee_start.y, edit._marquee_curr.y), plot.y, plot.y + plot.h),
			};
			const vec2f_t max_p{
				math::clamp(math::max(edit._marquee_start.x, edit._marquee_curr.x), plot.x, plot.x + plot.w),
				math::clamp(math::max(edit._marquee_start.y, edit._marquee_curr.y), plot.y, plot.y + plot.h),
			};

			vec4f_t box_fill = theme.color_accent1;
			box_fill.w		 = 0.16f;

			const ui::vg_rect_paint_t marquee_rect{
				.fill_color_a	   = box_fill,
				.fill_color_b	   = box_fill,
				.outline_color	   = theme.color_accent1,
				.outline_thickness = scale,
			};

			canvas.add_rect(min_p, max_p, marquee_rect, state, draw_order + 1);
		}

		// axis labels and floating readout pill
		const font_runtime_t* font = resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default_mono);

		if (font == nullptr || font->face == nullptr)
			return;

		const ui::glyph_raster_mode_e raster_mode = editor_text_rasterization_t::get_rasterization_type();
		const ui::ui_render_state_t	  text_state{.pipeline = paint.get_pipelines().text_pipeline};

		const ui::vg_text_paint_t axis_paint{
			.font		 = font,
			.color		 = theme.color_text2,
			.size_px	 = theme.text_small_px_size * scale,
			.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
			.raster_mode = raster_mode,
		};

		const bool		   unipolar				= edit.is_color_curve() || edit._unipolar_range;
		const char* const  y_labels_bipolar[5]	= {"-1.0", "-0.5", "0.0", "0.5", "1.0"};
		const char* const  y_labels_unipolar[5] = {"0.0", "0.25", "0.5", "0.75", "1.0"};
		const char* const* y_labels				= unipolar ? y_labels_unipolar : y_labels_bipolar;
		const char* const  x_labels[5]			= {"0.0", "0.25", "0.5", "0.75", "1.0"};
		const f32		   label_margin			= 5.0f * scale;

		for (u32 i = 0; i < 5; ++i)
		{
			const size_t  len  = std::strlen(y_labels[i]);
			const vec2f_t size = ui::vg_canvas_t::measure_text(y_labels[i], len, axis_paint);

			const vec2f_t pos{
				plot.x - size.x - label_margin,
				math::clamp(plot.y + plot.h * (1.0f - static_cast<f32>(i) * 0.25f) - size.y * 0.5f, out.pos.y + 2.0f * scale, out.pos.y + out.size.y - size.y - 2.0f * scale),
			};

			canvas.add_text(y_labels[i], len, pos, axis_paint, text_state, draw_order + 2);
		}

		for (u32 i = 0; i < 5; ++i)
		{
			const size_t  len  = std::strlen(x_labels[i]);
			const vec2f_t size = ui::vg_canvas_t::measure_text(x_labels[i], len, axis_paint);

			const vec2f_t pos{
				math::clamp(plot.x + plot.w * static_cast<f32>(i) * 0.25f - size.x * 0.5f, out.pos.x + 2.0f * scale, out.pos.x + out.size.x - size.x - 2.0f * scale),
				plot.y + plot.h + label_margin,
			};

			canvas.add_text(x_labels[i], len, pos, axis_paint, text_state, draw_order + 2);
		}

		// floating coordinate pill above selected key(s)
		if (edit._selected_key != UINT32_MAX && edit._selected_key < curve.keys.size() && !edit._selected_keys.empty() && !edit._marquee_selecting)
		{
			const curve_key_t& key			 = curve.keys[edit._selected_key];
			const f32		   key_value	 = (&key.value.x)[edit._active_channel];
			const vec2f_t	   key_pos		 = {plot.x + key.time * plot.w, edit.value_to_screen_y(plot, key_value)};
			const char* const  vec_names[4]	 = {"X", "Y", "Z", "W"};
			const char* const  col_names[4]	 = {"R", "G", "B", "A"};
			const char*		   ch_name		 = edit.is_color_curve() ? col_names[edit._active_channel] : vec_names[edit._active_channel];
			char			   pill_text[64] = {};
			int				   pill_len		 = 0;

			if (edit._selected_keys.size() > 1)
			{
				if (edit._dragging)
					pill_len = std::snprintf(pill_text, sizeof(pill_text), "%u keys  dT %+.2f  d%s %+.2f", static_cast<u32>(edit._selected_keys.size()), static_cast<double>(edit._drag_last_dt), ch_name, static_cast<double>(edit._drag_last_dv));
				else
					pill_len = std::snprintf(pill_text, sizeof(pill_text), "%u keys selected", static_cast<u32>(edit._selected_keys.size()));
			}
			else
			{
				pill_len = std::snprintf(pill_text, sizeof(pill_text), "T %.2f  %s %.2f", static_cast<double>(key.time), ch_name, static_cast<double>(key_value));
			}

			const ui::vg_text_paint_t pill_paint{
				.font		 = font,
				.color		 = theme.color_text0,
				.size_px	 = theme.text_small_px_size * scale,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
				.raster_mode = raster_mode,
			};

			const vec2f_t text_size = ui::vg_canvas_t::measure_text(pill_text, static_cast<size_t>(pill_len), pill_paint);
			const f32	  pad_x		= 6.0f * scale;
			const f32	  pad_y		= 3.0f * scale;
			const vec2f_t box_size	= {text_size.x + pad_x * 2.0f, text_size.y + pad_y * 2.0f};
			f32			  box_y		= key_pos.y - box_size.y - 10.0f * scale;

			if (box_y < out.pos.y + 4.0f * scale)
				box_y = key_pos.y + 10.0f * scale;

			const vec2f_t box_pos{
				math::clamp(key_pos.x - box_size.x * 0.5f, plot.x, math::max(plot.x, plot.x + plot.w - box_size.x)),
				math::clamp(box_y, out.pos.y + 4.0f * scale, math::max(out.pos.y + 4.0f * scale, out.pos.y + out.size.y - box_size.y - 4.0f * scale)),
			};

			vec4f_t pill_bg = theme.color_frame_dark;
			pill_bg.w		= 0.92f;

			const ui::vg_rect_paint_t pill_rect{
				.fill_color_a	   = pill_bg,
				.fill_color_b	   = pill_bg,
				.outline_color	   = edit._dragging ? theme.color_highlight : theme.color_panel_light1,
				.rounding		   = theme.item_rounding * scale,
				.outline_thickness = theme.outline_thickness * scale,
				.rounding_segs	   = 4,
			};

			canvas.add_rect(box_pos, box_pos + box_size, pill_rect, state, draw_order + 1);
			canvas.add_text(pill_text, static_cast<size_t>(pill_len), {box_pos.x + pad_x, box_pos.y + pad_y}, pill_paint, text_state, draw_order + 2);
		}
	}

	void editor_widget_curve_edit_t::draw_gradient_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_curve_edit_t& edit = *static_cast<const editor_widget_curve_edit_t*>(user_data);
		const ui::layout_out_t&			  out  = edit._ui->get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const editor_theme_t&		theme	   = editor_theme_t::get();
		const f32					scale	   = ui::get_valid_scale(edit._ui->get_ui_scale());
		const u32					draw_order = edit._ui->get_tree().draw_order(id);
		const rectf_t				strip	   = edit.get_gradient_strip_rect();
		const curve_def_t&			curve	   = edit._curves.data[0];
		const bool					step_mode  = curve.interpolation == curve_interpolation_e::step;
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		draw_checkerboard(canvas, strip, 5.0f * scale, state, draw_order);

		if (!curve.keys.empty())
		{
			const auto clamp_col = [](const vec4f_t& v) -> vec4f_t {
				return {
					math::clamp(v.x, 0.0f, 1.0f),
					math::clamp(v.y, 0.0f, 1.0f),
					math::clamp(v.z, 0.0f, 1.0f),
					math::clamp(v.w, 0.0f, 1.0f),
				};
			};

			const vec4f_t first_col = clamp_col(curve.keys.front().value);
			const f32	  first_x	= strip.x + curve.keys.front().time * strip.w;

			if (curve.keys.front().time > MATH_EPS)
				canvas.add_rect({strip.x, strip.y}, {first_x, strip.y + strip.h}, {.fill_color_a = first_col, .fill_color_b = first_col}, state, draw_order);

			for (size_t k = 1; k < curve.keys.size(); ++k)
			{
				const f32	  x0 = strip.x + curve.keys[k - 1].time * strip.w;
				const f32	  x1 = strip.x + curve.keys[k].time * strip.w;
				const vec4f_t c0 = clamp_col(curve.keys[k - 1].value);
				const vec4f_t c1 = step_mode ? c0 : clamp_col(curve.keys[k].value);

				const ui::vg_rect_paint_t seg_rect{
					.fill_color_a = c0,
					.fill_color_b = c1,
					.gradient	  = step_mode ? ui::vg_gradient_e::none : ui::vg_gradient_e::horizontal,
				};

				canvas.add_rect({x0, strip.y}, {x1, strip.y + strip.h}, seg_rect, state, draw_order);
			}

			const vec4f_t last_col = clamp_col(curve.keys.back().value);
			const f32	  last_x   = strip.x + curve.keys.back().time * strip.w;

			if (curve.keys.back().time < 1.0f - MATH_EPS)
				canvas.add_rect({last_x, strip.y}, {strip.x + strip.w, strip.y + strip.h}, {.fill_color_a = last_col, .fill_color_b = last_col}, state, draw_order);
		}

		// outline around gradient strip
		const ui::vg_rect_paint_t border_rect{
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
			.filled			   = false,
		};

		canvas.add_rect({strip.x, strip.y}, {strip.x + strip.w, strip.y + strip.h}, border_rect, state, draw_order);

		// stop pins along bottom edge
		const f32 pin_top	 = strip.y + strip.h + 2.0f * scale;
		const f32 pin_half_w = 4.0f * scale;
		const f32 pin_h		 = 9.0f * scale;

		for (u32 k = 0; k < curve.keys.size(); ++k)
		{
			const curve_key_t& key		= curve.keys[k];
			const f32		   sx		= strip.x + key.time * strip.w;
			const bool		   selected = edit.is_key_selected(k);

			if (selected)
				canvas.add_line({sx, strip.y}, {sx, strip.y + strip.h}, {.color = theme.color_text0, .thickness = 1.5f * scale}, state, draw_order);

			const vec4f_t stop_fill{
				math::clamp(key.value.x, 0.0f, 1.0f),
				math::clamp(key.value.y, 0.0f, 1.0f),
				math::clamp(key.value.z, 0.0f, 1.0f),
				1.0f,
			};

			const vec2f_t tip[3] = {
				{sx, pin_top},
				{sx + pin_half_w, pin_top + 3.5f * scale},
				{sx - pin_half_w, pin_top + 3.5f * scale},
			};

			const vec4f_t pin_edge = selected ? theme.color_highlight : theme.color_panel_light2;
			canvas.add_convex({tip, 3}, {.fill_color_a = pin_edge, .fill_color_b = pin_edge, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);

			const ui::vg_rect_paint_t pin_body{
				.fill_color_a	   = stop_fill,
				.fill_color_b	   = stop_fill,
				.outline_color	   = selected ? theme.color_text0 : theme.color_outline_light,
				.rounding		   = scale,
				.outline_thickness = (selected ? 1.5f : 1.0f) * scale,
				.rounding_segs	   = 2,
			};

			canvas.add_rect({sx - pin_half_w, pin_top + 3.0f * scale}, {sx + pin_half_w, pin_top + pin_h}, pin_body, state, draw_order);
		}
	}

	void editor_widget_curve_edit_t::draw_key_card(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_curve_edit_t& edit = *static_cast<const editor_widget_curve_edit_t*>(user_data);
		const ui::layout_out_t&			  out  = edit._ui->get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const editor_theme_t&		theme	   = editor_theme_t::get();
		const f32					scale	   = ui::get_valid_scale(edit._ui->get_ui_scale());
		const u32					draw_order = edit._ui->get_tree().draw_order(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t card_rect{
			.fill_color_a	   = theme.color_subgroup_body,
			.fill_color_b	   = theme.color_subgroup_body,
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect(out.pos, out.pos + out.size, card_rect, state, draw_order);
	}

	void editor_widget_curve_edit_t::draw_preset(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const indexed_context_t&		  ctx  = *static_cast<const indexed_context_t*>(user_data);
		const editor_widget_curve_edit_t& edit = *ctx.edit;
		const ui::layout_out_t&			  out  = edit._ui->get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const editor_theme_t&		theme	   = editor_theme_t::get();
		const ui::input_router_t&	input	   = edit._ui->get_input();
		const bool					hovered	   = input.get_hovered() == id;
		const bool					pressed	   = input.is_pressed(ui::mouse_button_e::left) == id;
		const f32					scale	   = ui::get_valid_scale(edit._ui->get_ui_scale());
		const u32					draw_order = edit._ui->get_tree().draw_order(id);
		const vec4f_t				accent	   = edit.get_channel_color(edit._active_channel);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t bg_rect{
			.fill_color_a	   = pressed ? theme.color_frame_dark : (hovered ? theme.color_panel : theme.color_frame),
			.fill_color_b	   = pressed ? theme.color_frame_dark : (hovered ? theme.color_panel : theme.color_frame),
			.outline_color	   = hovered ? accent : theme.color_outline_light,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect(out.pos, out.pos + out.size, bg_rect, state, draw_order);

		const f32	  pad_x = 5.0f * scale;
		const f32	  pad_y = 5.0f * scale;
		const rectf_t inner{
			out.pos.x + pad_x,
			out.pos.y + pad_y,
			math::max(1.0f, out.size.x - pad_x * 2.0f),
			math::max(1.0f, out.size.y - pad_y * 2.0f),
		};

		if (edit.is_color_curve() && ctx.index < 3)
		{
			draw_checkerboard(canvas, inner, 4.0f * scale, state, draw_order);

			if (ctx.index == 0)
			{
				const f32 mid_x = inner.x + inner.w * 0.5f;
				canvas.add_rect({inner.x, inner.y}, {mid_x, inner.y + inner.h}, {.fill_color_a = {1.0f, 0.92f, 0.35f, 1.0f}, .fill_color_b = {1.0f, 0.28f, 0.03f, 1.0f}, .gradient = ui::vg_gradient_e::horizontal}, state, draw_order);
				canvas.add_rect({mid_x, inner.y}, {inner.x + inner.w, inner.y + inner.h}, {.fill_color_a = {1.0f, 0.28f, 0.03f, 1.0f}, .fill_color_b = {0.45f, 0.02f, 0.01f, 0.0f}, .gradient = ui::vg_gradient_e::horizontal}, state, draw_order);
			}
			else if (ctx.index == 1)
			{
				const f32 mid_x = inner.x + inner.w * 0.55f;
				canvas.add_rect({inner.x, inner.y}, {mid_x, inner.y + inner.h}, {.fill_color_a = {0.72f, 0.02f, 0.48f, 1.0f}, .fill_color_b = {0.10f, 0.52f, 1.0f, 0.9f}, .gradient = ui::vg_gradient_e::horizontal}, state, draw_order);
				canvas.add_rect({mid_x, inner.y}, {inner.x + inner.w, inner.y + inner.h}, {.fill_color_a = {0.10f, 0.52f, 1.0f, 0.9f}, .fill_color_b = {0.10f, 0.52f, 1.0f, 0.0f}, .gradient = ui::vg_gradient_e::horizontal}, state, draw_order);
			}
			else
			{
				canvas.add_rect({inner.x, inner.y}, {inner.x + inner.w, inner.y + inner.h}, {.fill_color_a = {1.0f, 1.0f, 1.0f, 1.0f}, .fill_color_b = {1.0f, 1.0f, 1.0f, 0.0f}, .gradient = ui::vg_gradient_e::horizontal}, state, draw_order);
			}

			return;
		}

		vec2f_t pts[5] = {};
		u32		count  = 0;

		switch (ctx.index)
		{
		case 0:
			pts[0] = {0.0f, 0.5f};
			pts[1] = {1.0f, 0.5f};
			count  = 2;
			break;
		case 1:
			pts[0] = {0.0f, 0.0f};
			pts[1] = {1.0f, 1.0f};
			count  = 2;
			break;
		case 2:
			pts[0] = {0.0f, 1.0f};
			pts[1] = {1.0f, 0.0f};
			count  = 2;
			break;
		case 3:
			pts[0] = {0.0f, 0.0f};
			pts[1] = {0.25f, 0.72f};
			pts[2] = {0.5f, 1.0f};
			pts[3] = {0.75f, 0.72f};
			pts[4] = {1.0f, 0.0f};
			count  = 5;
			break;
		default:
			pts[0] = {0.0f, 0.0f};
			pts[1] = {0.25f, 0.12f};
			pts[2] = {0.5f, 0.5f};
			pts[3] = {0.75f, 0.88f};
			pts[4] = {1.0f, 1.0f};
			count  = 5;
			break;
		}

		const vec4f_t			  spark_col = edit.is_color_curve() ? theme.color_highlight : accent;
		const ui::vg_line_paint_t line{.color = spark_col, .thickness = 1.5f * scale, .aa_thickness = theme.aa_thickness * scale};

		for (u32 i = 1; i < count; ++i)
		{
			const vec2f_t p0 = {inner.x + pts[i - 1].x * inner.w, inner.y + (1.0f - pts[i - 1].y) * inner.h};
			const vec2f_t p1 = {inner.x + pts[i].x * inner.w, inner.y + (1.0f - pts[i].y) * inner.h};
			canvas.add_line(p0, p1, line, state, draw_order);
		}
	}
}
