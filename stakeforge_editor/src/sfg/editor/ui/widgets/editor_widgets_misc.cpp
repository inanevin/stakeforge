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
#include "editor_widgets_misc.hpp"
#include "editor_widgets_icons.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		void draw_property_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data, bool alternate)
		{
			const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
			const editor_theme_t&	theme = editor_theme_t::get();
			const ui::layout_out_t& out	  = ui.get_tree().out(id);

			if (out.size.x <= 0.0f || out.size.y <= 0.0f)
				return;

			const u32					draw_order = ui.get_tree().draw_order_const(id);
			const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

			if (alternate)
			{
				const ui::vg_rect_paint_t row_rect{
					.fill_color_a = theme.color_row_alt,
					.fill_color_b = theme.color_row_alt,
				};

				canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);
			}

			const ui::vg_rect_paint_t border_rect{
				.fill_color_a = theme.color_row_border,
				.fill_color_b = theme.color_row_border,
			};

			canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, border_rect, state, draw_order);
		}

		void draw_property_row_even(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_property_row(paint, id, canvas, user_data, false);
		}

		void draw_property_row_odd(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_property_row(paint, id, canvas, user_data, true);
		}

		void draw_tree_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data, editor_tree_row_style_e style)
		{
			ui::ui_context&			ui	  = *static_cast<ui::ui_context*>(user_data);
			const editor_theme_t&	theme = editor_theme_t::get();
			const ui::layout_out_t& out	  = ui.get_tree().out(id);

			if (out.size.x <= 0.0f || out.size.y <= 0.0f)
				return;

			const u32					draw_order = ui.get_tree().draw_order_const(id);
			const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
			const ui::input_router_t&	input	= ui.get_input();
			const bool					hovered = input.get_hovered() == id;
			const bool					pressed = input.is_pressed(ui::mouse_button_e::left) == id;
			const f32					scale	= ui::get_valid_scale(ui.get_ui_scale());

			if (style == editor_tree_row_style_e::selected_focused)
			{
				ui::vg_rect_paint_t row_rect = {};
				row_rect.fill_color_a		 = hovered || pressed ? theme.color_tree_selected_hover : theme.color_tree_selected_a;
				row_rect.fill_color_b		 = theme.color_tree_selected_b;
				row_rect.gradient			 = ui::vg_gradient_e::horizontal;
				canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);

				const ui::vg_rect_paint_t accent_rect{
					.fill_color_a = theme.color_accent0_light,
					.fill_color_b = theme.color_accent0_light,
				};

				canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + theme.tree_accent_width * scale, out.pos.y + out.size.y}, accent_rect, state, draw_order);
			}
			else if (style == editor_tree_row_style_e::selected_unfocused)
			{
				ui::vg_rect_paint_t row_rect = {};
				row_rect.fill_color_a		 = theme.color_tree_unfocused_a;
				row_rect.fill_color_b		 = theme.color_tree_unfocused_b;
				row_rect.gradient			 = ui::vg_gradient_e::horizontal;
				canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);

				const ui::vg_rect_paint_t accent_rect{
					.fill_color_a = theme.color_panel_light2,
					.fill_color_b = theme.color_panel_light2,
				};

				canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + theme.tree_accent_width * scale, out.pos.y + out.size.y}, accent_rect, state, draw_order);
			}
			else if (pressed || hovered || style == editor_tree_row_style_e::odd)
			{
				const vec4f_t& fill = pressed ? theme.color_light : (hovered ? theme.color_panel_light : theme.color_tree_row_alt);

				const ui::vg_rect_paint_t row_rect{
					.fill_color_a = fill,
					.fill_color_b = fill,
				};

				canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, row_rect, state, draw_order);
			}

			const ui::vg_rect_paint_t border_rect{
				.fill_color_a = theme.color_tree_row_border,
				.fill_color_b = theme.color_tree_row_border,
			};

			canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, border_rect, state, draw_order);
		}

		void draw_tree_row_even(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_tree_row(paint, id, canvas, user_data, editor_tree_row_style_e::even);
		}

		void draw_tree_row_odd(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_tree_row(paint, id, canvas, user_data, editor_tree_row_style_e::odd);
		}

		void draw_tree_row_selected_focused(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_tree_row(paint, id, canvas, user_data, editor_tree_row_style_e::selected_focused);
		}

		void draw_tree_row_selected_unfocused(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_tree_row(paint, id, canvas, user_data, editor_tree_row_style_e::selected_unfocused);
		}

		ui::widget_id_t add_window_button_frame(ui::ui_context& ui, ui::widget_id_t parent, const vec4f_t& frame_color, const vec4f_t& hover_color, const vec4f_t& press_color)
		{
			ui::layout_tree_t&	   tree			 = ui.get_tree();
			ui::paint_layer_t&	   paint		 = ui.get_paint();
			const ui::layout_in_t& parent_in	 = tree.in_const(parent);
			const bool			   parent_row	 = parent_in.flow == ui::flow_e::row;
			const bool			   parent_column = parent_in.flow == ui::flow_e::column;

			const ui::widget_id_t id = ui.allocate_widget();
			tree.attach(parent, id);

			ui::layout_in_t& in = tree.in(id);
			in.flags			= ui::wf_visible | ui::wf_input;
			in.size_mode_x		= parent_row ? ui::axis_mode_e::fill : ui::axis_mode_e::parent_relative;
			in.size_mode_y		= parent_row ? ui::axis_mode_e::parent_relative : ui::axis_mode_e::fill;
			in.size_value		= {1.0f, 1.0f};

			ui::vg_rect_paint_t rect = {};
			rect.fill_color_a		 = frame_color;
			rect.fill_color_b		 = frame_color;
			paint.set_rect(id, rect);
			paint.set_hover_color(id, hover_color);
			paint.set_press_color(id, press_color);

			return id;
		}

		void draw_status_footer(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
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

		vec4f_t get_notice_accent_color(const editor_theme_t& theme, editor_notice_severity_e severity)
		{
			switch (severity)
			{
			case editor_notice_severity_e::error:
				return theme.color_accent_err_light;
			case editor_notice_severity_e::info:
				return theme.color_accent1;
			default:
				return theme.color_accent_warn;
			}
		}

		const char* get_notice_icon(editor_notice_severity_e severity)
		{
			switch (severity)
			{
			case editor_notice_severity_e::error:
				return ICON_ERROR;
			case editor_notice_severity_e::info:
				return ICON_INFO;
			default:
				return ICON_WARN;
			}
		}

		void draw_notice_box(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data, editor_notice_severity_e severity)
		{
			const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
			const editor_theme_t&	theme = editor_theme_t::get();
			const ui::layout_out_t& out	  = ui.get_tree().out(id);

			if (out.size.x <= 0.0f || out.size.y <= 0.0f)
				return;

			const f32					scale	   = ui::get_valid_scale(ui.get_ui_scale());
			const u32					draw_order = ui.get_tree().draw_order_const(id);
			const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
			const vec4f_t				accent	   = get_notice_accent_color(theme, severity);
			const vec4f_t				fill_col   = {accent.x, accent.y, accent.z, 0.09f};
			const vec4f_t				border_col = {accent.x, accent.y, accent.z, 0.36f};

			const ui::vg_rect_paint_t bg_rect{
				.fill_color_a	   = fill_col,
				.fill_color_b	   = fill_col,
				.outline_color	   = border_col,
				.outline_thickness = theme.outline_thickness,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, bg_rect, state, draw_order);

			const ui::vg_rect_paint_t strip_rect{
				.fill_color_a = accent,
				.fill_color_b = accent,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + theme.tree_accent_width * scale, out.pos.y + out.size.y}, strip_rect, state, draw_order);
		}

		void draw_notice_box_info(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_notice_box(paint, id, canvas, user_data, editor_notice_severity_e::info);
		}

		void draw_notice_box_warning(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_notice_box(paint, id, canvas, user_data, editor_notice_severity_e::warning);
		}

		void draw_notice_box_error(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			draw_notice_box(paint, id, canvas, user_data, editor_notice_severity_e::error);
		}
	}

	f32 editor_misc_widgets_t::measure_text_width(const ui::ui_context& ui, const char* text, resource_handle_t font_handle, f32 point_size)
	{
		const u32 len = text != nullptr ? static_cast<u32>(strlen(text)) : 0;

		if (len == 0)
			return 0.0f;

		const font_runtime_t* font = resource_manager_t::get().find_runtime<font_runtime_t>(font_handle);

		if (font == nullptr || font->face == nullptr)
			return static_cast<f32>(len) * point_size * 0.6f;

		const ui::vg_text_paint_t paint{
			.font		 = font,
			.size_px	 = point_size,
			.raster_px	 = ui::get_text_raster_px(point_size * ui::get_valid_scale(ui.get_ui_scale())),
			.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
		};

		return ui::vg_canvas_t::measure_text(text, len, paint).x;
	}

	ui::widget_id_t editor_misc_widgets_t::add_edit_blocker(ui::ui_context& ui, ui::widget_id_t parent)
	{
		ui::layout_tree_t&	  tree	  = ui.get_tree();
		const ui::widget_id_t blocker = ui.allocate_widget();
		ui.set_widget_debug_name(blocker, "edit_blocker");
		tree.attach(parent, blocker);

		ui::layout_in_t& blocker_in = tree.in(blocker);
		blocker_in.flags			= ui::wf_visible | ui::wf_input;
		blocker_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		blocker_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		blocker_in.pos_value		= {0.0f, 0.0f};
		blocker_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		blocker_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		blocker_in.size_value		= {1.0f, 1.0f};
		tree.draw_order(blocker)	= tree.draw_order_const(parent) + 10;

		ui::vg_rect_paint_t rect = {};
		rect.fill_color_a		 = {0.01f, 0.01f, 0.01f, 0.65f};
		rect.fill_color_b		 = rect.fill_color_a;
		rect.filled				 = true;
		ui.get_paint().set_rect(blocker, rect);
		return blocker;
	}

	editor_status_footer_t editor_misc_widgets_t::make_status_footer(ui::ui_context& ui, ui::widget_id_t parent, const char* debug_name)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		editor_status_footer_t footer = {};

		footer.root = ui.allocate_widget();
		ui.set_widget_debug_name(footer.root, debug_name);
		tree.attach(parent, footer.root);

		ui::layout_in_t& footer_in = tree.in(footer.root);
		footer_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		footer_in.size_mode_y	   = ui::axis_mode_e::fixed;
		footer_in.size_value	   = {1.0f, theme.item_height};
		footer_in.flow			   = ui::flow_e::row;
		footer_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_custom(footer.root, draw_status_footer, &ui);

		const u32 label_order = tree.draw_order_const(footer.root) + 1;

		footer.left_label = ui.allocate_widget();
		ui.set_widget_debug_name(footer.left_label, "status_footer_left");
		tree.attach(footer.root, footer.left_label);
		tree.draw_order(footer.left_label) = label_order;

		ui::layout_in_t& left_in = tree.in(footer.left_label);
		left_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		left_in.pos_value.y		 = 0.5f;
		left_in.anchor_y		 = ui::anchor_e::center;

		footer.right_label = ui.allocate_widget();
		ui.set_widget_debug_name(footer.right_label, "status_footer_right");
		tree.attach(footer.root, footer.right_label);
		tree.draw_order(footer.right_label) = label_order;

		ui::layout_in_t& right_in = tree.in(footer.right_label);
		right_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		right_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		right_in.pos_value		  = {1.0f, 0.5f};
		right_in.anchor_x		  = ui::anchor_e::end;
		right_in.anchor_y		  = ui::anchor_e::center;

		return footer;
	}

	editor_notice_box_t editor_misc_widgets_t::make_notice_box(ui::ui_context& ui, ui::widget_id_t parent, const char* text, editor_notice_severity_e severity, const char* debug_name)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		editor_notice_box_t box = {};

		box.root = ui.allocate_widget();
		ui.set_widget_debug_name(box.root, debug_name);
		tree.attach(parent, box.root);

		ui::layout_in_t& root_in = tree.in(box.root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::fixed;
		root_in.size_value		 = {1.0f, theme.item_area_height};
		root_in.flow			 = ui::flow_e::row;
		root_in.child_spacing	 = theme.item_spacing;
		root_in.child_margins	 = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal + theme.tree_accent_width};
		root_in.child_clip_mode	 = ui::clip_mode_e::scissor_rect;

		ui::paint_custom_fn draw_fn = draw_notice_box_warning;

		if (severity == editor_notice_severity_e::error)
			draw_fn = draw_notice_box_error;
		else if (severity == editor_notice_severity_e::info)
			draw_fn = draw_notice_box_info;

		paint.set_custom(box.root, draw_fn, &ui);

		const vec4f_t accent	  = get_notice_accent_color(theme, severity);
		const u32	  child_order = tree.draw_order_const(box.root) + 1;

		box.icon = ui.allocate_widget();
		ui.set_widget_debug_name(box.icon, "notice_box_icon");
		tree.attach(box.root, box.icon);
		tree.draw_order(box.icon) = child_order;

		ui::layout_in_t& icon_in = tree.in(box.icon);
		icon_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		icon_in.pos_value.y		 = 0.5f;
		icon_in.anchor_y		 = ui::anchor_e::center;

		ui.set_widget_text(box.icon, get_notice_icon(severity));

		paint.set_text(box.icon,
					   ui.widget_text(box.icon),
					   ui.widget_text_len(box.icon),
					   {
						   .font		 = theme.font_icons,
						   .color		 = accent,
						   .point_size	 = theme.icon_default_px_size,
						   .spacing		 = 0,
						   .raster_mode	 = editor_text_rasterization_t::get_rasterization_type(),
						   .tight_bounds = true,
					   });

		box.label = ui.allocate_widget();
		ui.set_widget_debug_name(box.label, "notice_box_label");
		tree.attach(box.root, box.label);
		tree.draw_order(box.label) = child_order;

		ui::layout_in_t& label_in = tree.in(box.label);
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;

		ui.set_widget_text(box.label, text != nullptr ? text : "");

		paint.set_text(box.label,
					   ui.widget_text(box.label),
					   ui.widget_text_len(box.label),
					   {
						   .font		= theme.font_default,
						   .color		= accent,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		return box;
	}

	void editor_misc_widgets_t::set_notice_box_text(ui::ui_context& ui, const editor_notice_box_t& box, const char* text)
	{
		if (box.label == NULL_WIDGET)
			return;

		ui.set_widget_text(box.label, text != nullptr ? text : "");
		ui.get_paint().mark_text_layout_dirty(box.label);
	}

	void editor_misc_widgets_t::apply_alternating_row_backgrounds(ui::ui_context& ui, ui::widget_id_t parent)
	{
		ui::layout_tree_t& tree				 = ui.get_tree();
		ui::paint_layer_t& paint			 = ui.get_paint();
		u32				   visible_row_index = 0;

		for (ui::widget_id_t child = tree.node(parent).first_child; child != NULL_WIDGET; child = tree.node(child).next_sibling)
		{
			const ui::layout_in_t& in = tree.in_const(child);

			if ((in.flags & ui::wf_visible) == 0)
				continue;

			if (in.flow == ui::flow_e::row && (in.flags & ui::wf_input) == 0)
			{
				paint.set_custom(child, (visible_row_index & 1u) != 0 ? draw_property_row_odd : draw_property_row_even, &ui);
				++visible_row_index;
			}
			else if (in.flow == ui::flow_e::column && (in.flags & ui::wf_input) == 0)
			{
				apply_alternating_row_backgrounds(ui, child);
				visible_row_index = 0;
			}
		}
	}

	void editor_misc_widgets_t::set_tree_row_background(ui::ui_context& ui, ui::widget_id_t row, editor_tree_row_style_e style)
	{
		ui::paint_layer_t& paint = ui.get_paint();

		switch (style)
		{
		case editor_tree_row_style_e::odd:
			paint.set_custom(row, draw_tree_row_odd, &ui);
			break;
		case editor_tree_row_style_e::selected_focused:
			paint.set_custom(row, draw_tree_row_selected_focused, &ui);
			break;
		case editor_tree_row_style_e::selected_unfocused:
			paint.set_custom(row, draw_tree_row_selected_unfocused, &ui);
			break;
		default:
			paint.set_custom(row, draw_tree_row_even, &ui);
			break;
		}
	}

	void editor_misc_widgets_t::set_tree_fold_icon(ui::ui_context& ui, ui::widget_id_t icon_text, bool has_children, bool expanded, const vec4f_t& color)
	{
		const editor_theme_t& theme		= editor_theme_t::get();
		const char*			  icon		= has_children ? (expanded ? ICON_DD_DOWN : ICON_DD_RIGHT) : ICON_FILLED_CIRCLE;
		const f32			  icon_size = has_children ? theme.icon_default_px_size * 0.75f : theme.icon_default_px_size * 0.42f;

		ui.set_widget_text(icon_text, icon);

		ui.get_paint().set_text(icon_text,
								ui.widget_text(icon_text),
								ui.widget_text_len(icon_text),
								{
									.font		  = theme.font_icons,
									.color		  = color,
									.point_size	  = icon_size,
									.spacing	  = 0,
									.raster_mode  = editor_text_rasterization_t::get_rasterization_type(),
									.tight_bounds = true,
								});
	}

	editor_property_row_t editor_misc_widgets_t::make_property_row(ui::ui_context& ui, ui::widget_id_t parent, f32 indentation)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		editor_property_row_t row = {};

		row.row = ui.allocate_widget();
		ui.set_widget_debug_name(row.row, "property_row");
		tree.attach(parent, row.row);

		ui::layout_in_t& row_in = tree.in(row.row);
		row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		row_in.size_mode_y		= ui::axis_mode_e::fixed;
		row_in.size_value		= {1.0f, theme.item_area_height};
		row_in.flow				= ui::flow_e::row;

		row.left = ui.allocate_widget();
		ui.set_widget_debug_name(row.left, "property_row_left");
		tree.attach(row.row, row.left);

		ui::layout_in_t& left_in = tree.in(row.left);
		left_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		left_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		left_in.size_value		 = {0.4f, 1.0f};
		left_in.child_margins	 = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal + indentation};
		left_in.flow			 = ui::flow_e::row;

		row.right = ui.allocate_widget();
		ui.set_widget_debug_name(row.right, "property_row_right");
		tree.attach(row.row, row.right);

		ui::layout_in_t& right_in = tree.in(row.right);
		right_in.size_mode_x	  = ui::axis_mode_e::fill;
		right_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		right_in.size_value		  = {1.0f, 1.0f};
		right_in.child_spacing	  = theme.item_spacing;
		right_in.child_margins	  = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		right_in.flow			  = ui::flow_e::row;

		return row;
	}

	editor_property_row_t editor_misc_widgets_t::make_property_row_with_label(ui::ui_context& ui, ui::widget_id_t parent, const char* label, bool sub_item, bool remove_button, f32 indentation)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		editor_property_row_t row		 = make_property_row(ui, parent, indentation);
		ui::layout_in_t&	  row_layout = tree.in(row.left);
		row_layout.child_clip_mode		 = ui::clip_mode_e::cpu_rect;

		row.label = ui.allocate_widget();
		ui.set_widget_debug_name(row.label, "property_row_label");
		tree.attach(row.left, row.label);
		tree.draw_order(row.label) = tree.draw_order_const(row.left) + 1;

		ui::layout_in_t& label_in = tree.in(row.label);
		label_in.flags			  = ui::wf_visible | ui::wf_input;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;

		ui.set_widget_text(row.label, label != nullptr ? label : "");

		paint.set_text(row.label,
					   ui.widget_text(row.label),
					   ui.widget_text_len(row.label),
					   {.font = theme.font_default, .color = theme.color_text_label, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		if (remove_button)
		{
			row.remove_button = editor_icon_widgets_t::add_toolbar_icon_button(ui, row.right, ICON_MINUS, theme.item_height, theme.text_small_px_size);

			ui::layout_in_t& remove_in = tree.in(row.remove_button);
			remove_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
			remove_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			remove_in.pos_value		   = {1.0f, 0.5f};
			remove_in.anchor_x		   = ui::anchor_e::end;
			remove_in.anchor_y		   = ui::anchor_e::center;
		}

		return row;
	}

	ui::widget_id_t editor_misc_widgets_t::make_property_value_label(ui::ui_context& ui, ui::widget_id_t parent)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		const ui::widget_id_t label = ui.allocate_widget();
		ui.set_widget_debug_name(label, "property_row_value");
		tree.attach(parent, label);
		tree.draw_order(label) = tree.draw_order_const(parent) + 1;

		ui::layout_in_t& label_in = tree.in(label);
		label_in.flags			  = ui::wf_visible;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;
		label_in.size_mode_x	  = ui::axis_mode_e::fill;
		label_in.size_mode_y	  = ui::axis_mode_e::fixed;
		label_in.size_value		  = {1.0f, theme.text_default_px_size};

		ui.set_widget_text(label, "");

		ui.get_paint().set_text(
			label, ui.widget_text(label), ui.widget_text_len(label), {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		return label;
	}

	editor_vector_property_row_t editor_misc_widgets_t::make_vector_property_row_with_label(ui::ui_context& ui, ui::widget_id_t parent, const char* label, u32 item_count, bool unfolded, bool sub_item, f32 indentation)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		editor_vector_property_row_t vector_row	   = {};
		vector_row.row							   = make_property_row(ui, parent, indentation);
		tree.in(vector_row.row.left).child_spacing = theme.item_spacing * 0.5f;

		vector_row.dropdown_button = ui.allocate_widget();
		ui.set_widget_debug_name(vector_row.dropdown_button, "property_row_vector_dropdown");
		tree.attach(vector_row.row.left, vector_row.dropdown_button);

		ui::layout_in_t& icon_frame_in = tree.in(vector_row.dropdown_button);
		icon_frame_in.flags			   = ui::wf_visible | ui::wf_input;
		icon_frame_in.size_mode_x	   = ui::axis_mode_e::fixed;
		icon_frame_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		icon_frame_in.size_value	   = {theme.item_height * 0.5f, 1.0f};

		vector_row.dropdown_icon = editor_icon_widgets_t::add_icon(ui, vector_row.dropdown_button, unfolded ? ICON_DD_DOWN : ICON_DD_RIGHT, theme.icon_default_px_size, theme.color_text1);

		vector_row.label	 = ui.allocate_widget();
		vector_row.row.label = vector_row.label;
		ui.set_widget_debug_name(vector_row.label, "property_row_vector_label");
		tree.attach(vector_row.row.left, vector_row.label);
		tree.draw_order(vector_row.label) = tree.draw_order_const(vector_row.row.left) + 1;

		ui::layout_in_t& label_in = tree.in(vector_row.label);
		label_in.flags			  = ui::wf_visible | ui::wf_input;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;

		ui.set_widget_text(vector_row.label, label != nullptr ? label : "");
		label_in.size_mode_x  = ui::axis_mode_e::fixed;
		label_in.size_value.x = static_cast<f32>(ui.widget_text_len(vector_row.label)) * theme.text_default_px_size * 0.7f;

		paint.set_text(vector_row.label,
					   ui.widget_text(vector_row.label),
					   ui.widget_text_len(vector_row.label),
					   {.font = theme.font_default, .color = theme.color_text_label, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		ui::layout_in_t& right_in = tree.in(vector_row.row.right);
		right_in.child_spacing	  = theme.item_spacing;

		const ui::widget_id_t filler = ui.allocate_widget();
		ui.set_widget_debug_name(filler, "property_row_vector_controls_filler");
		tree.attach(vector_row.row.right, filler);

		ui::layout_in_t& filler_in = tree.in(filler);
		filler_in.size_mode_x	   = ui::axis_mode_e::fill;
		filler_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		filler_in.size_value	   = {1.0f, 1.0f};

		char	  count_text[32] = {};
		const int count_text_len = std::snprintf(count_text, sizeof(count_text), "%u items", item_count);

		vector_row.count_label = ui.allocate_widget();
		ui.set_widget_debug_name(vector_row.count_label, "property_row_vector_count");
		tree.attach(vector_row.row.right, vector_row.count_label);
		tree.draw_order(vector_row.count_label) = tree.draw_order_const(vector_row.row.right) + 1;

		ui::layout_in_t& count_label_in = tree.in(vector_row.count_label);
		count_label_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		count_label_in.pos_value.y		= 0.5f;
		count_label_in.anchor_y			= ui::anchor_e::center;
		count_label_in.size_mode_x		= ui::axis_mode_e::fixed;
		count_label_in.size_value.x		= static_cast<f32>(count_text_len) * theme.text_default_px_size * 0.7f;

		ui.set_widget_text(vector_row.count_label, count_text);
		paint.set_text(vector_row.count_label,
					   ui.widget_text(vector_row.count_label),
					   ui.widget_text_len(vector_row.count_label),
					   {.font = theme.font_default, .color = theme.color_text1, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		vector_row.reset_button = editor_icon_widgets_t::add_toolbar_icon_button(ui, vector_row.row.right, ICON_RESET, theme.item_height, theme.text_small_px_size);
		vector_row.add_button	= editor_icon_widgets_t::add_toolbar_icon_button(ui, vector_row.row.right, ICON_PLUS, theme.item_height, theme.text_small_px_size);

		return vector_row;
	}

	ui::widget_id_t editor_misc_widgets_t::add_spacer(ui::ui_context& ui, ui::widget_id_t parent, const vec2f_t& size)
	{
		ui::layout_tree_t& tree = ui.get_tree();

		const ui::widget_id_t id = ui.allocate_widget();
		tree.attach(parent, id);
		ui.set_widget_debug_name(id, "spacer");

		ui::layout_in_t& in = tree.in(id);
		in.size_mode_x		= ui::axis_mode_e::fixed;
		in.size_mode_y		= ui::axis_mode_e::fixed;
		in.size_value		= size;

		return id;
	}

	editor_window_buttons_t editor_misc_widgets_t::add_window_buttons(ui::ui_context&						ui,
																	  ui::widget_id_t						parent,
																	  const vec4f_t&						frame_color,
																	  const vec4f_t&						alternative_frame_color,
																	  const vec4f_t&						hover_color,
																	  const vec4f_t&						press_color,
																	  const vec4f_t&						icon_color,
																	  f32									icon_point_size,
																	  const editor_window_buttons_config_t& config)
	{
		editor_window_buttons_t buttons = {};
		if (!config.only_close)
		{
			buttons.minimize_frame = add_window_button_frame(ui, parent, frame_color, hover_color, press_color);
			buttons.minimize_icon  = editor_icon_widgets_t::add_icon(ui, buttons.minimize_frame, ICON_WINDOW_MINIMIZE, icon_point_size, icon_color);
			buttons.maximize_frame = add_window_button_frame(ui, parent, frame_color, hover_color, press_color);
			buttons.maximize_icon  = editor_icon_widgets_t::add_icon(ui, buttons.maximize_frame, ICON_WINDOW_MAXIMIZE, icon_point_size, icon_color);
		}
		buttons.close_frame = add_window_button_frame(ui, parent, alternative_frame_color, hover_color, press_color);
		buttons.close_icon	= editor_icon_widgets_t::add_icon(ui, buttons.close_frame, ICON_WINDOW_CLOSE, icon_point_size, icon_color);
		return buttons;
	}
}
