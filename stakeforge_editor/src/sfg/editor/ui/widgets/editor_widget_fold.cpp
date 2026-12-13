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
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>

namespace sfg
{
	void editor_widget_fold_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_widget_fold_config_t& config)
	{
		_ui				 = &ui;
		_folded			 = config.folded;
		_card_style		 = config.card_style;
		_card_selected	 = config.card_selected;
		_card_nested	 = config.card_nested;
		_badge_pill		 = config.badge_pill;
		_on_pressed		 = config.on_pressed;
		_on_fold_changed = config.on_fold_changed;
		_user_data		 = config.user_data;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "fold");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		root_in.pos_mode_y		 = ui::pos_mode_e::flow;
		root_in.pos_value.x		 = 0.0f;
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value.x	 = 1.0f;
		root_in.flow			 = ui::flow_e::column;

		if (_card_style)
		{
			const f32 rail_w	  = _card_nested ? theme.subgroup_rail_width : theme.fold_accent_width;
			root_in.child_margins = {theme.outline_thickness, theme.outline_thickness, theme.outline_thickness, rail_w};
			paint.set_custom(_root, draw_card_root, this);
		}
		else if (config.background_frame)
			paint.set_rect(_root, config.background);

		if (_on_pressed != nullptr)
		{
			root_in.flags |= ui::wf_input;
			ui.get_input().set_listener(_root, {.on_press = on_background_press, .user_data = this});
		}

		_header = ui.allocate_widget();
		ui.set_widget_debug_name(_header, "fold_header");
		tree.attach(_root, _header);

		if (_card_style || config.background_frame || _on_pressed != nullptr)
			tree.draw_order(_header) = tree.draw_order_const(_root) + 1;

		const bool has_header_frame = !_card_style && !config.background_frame && config.header_frame;

		ui::layout_in_t& header_in = tree.in(_header);
		header_in.flags			   = ui::wf_visible | ui::wf_input;
		header_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		header_in.pos_mode_y	   = ui::pos_mode_e::flow;
		header_in.pos_value.x	   = 0.0f;
		header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		header_in.size_mode_y	   = ui::axis_mode_e::fixed;
		header_in.size_value	   = {1.0f, theme.fold_header_height};
		header_in.flow			   = ui::flow_e::row;
		header_in.child_spacing	   = theme.item_spacing * 0.75f;
		header_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, has_header_frame ? 0.0f : (_card_style ? theme.margin_horizontal * 0.5f : theme.margin_horizontal)};

		if (has_header_frame)
		{
			paint.set_rect(_header,
						   {
							   .fill_color_a	  = theme.color_fold_header_a,
							   .fill_color_b	  = theme.color_fold_header_b,
							   .outline_color	  = theme.color_outline,
							   .outline_thickness = theme.outline_thickness,
							   .gradient		  = ui::vg_gradient_e::horizontal,
						   });

			paint.set_hover_color(_header, theme.color_fold_header_hover);
			paint.set_press_color(_header, theme.color_panel);

			const ui::widget_id_t accent_bar = ui.allocate_widget();
			ui.set_widget_debug_name(accent_bar, "fold_header_accent");
			tree.attach(_header, accent_bar);

			ui::layout_in_t& accent_in = tree.in(accent_bar);
			accent_in.size_mode_x	   = ui::axis_mode_e::fixed;
			accent_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
			accent_in.size_value	   = {theme.fold_accent_width, 1.0f};

			paint.set_rect(accent_bar,
						   {
							   .fill_color_a = theme.color_accent0,
							   .fill_color_b = theme.color_accent0,
						   });
		}

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_click			   = on_header_click;
		listener.on_press			   = on_background_press;
		ui.get_input().set_listener(_header, listener);

		const ui::widget_id_t icon_frame = ui.allocate_widget();
		ui.set_widget_debug_name(icon_frame, "fold_icon_frame");
		tree.attach(_header, icon_frame);

		ui::layout_in_t& icon_frame_in = tree.in(icon_frame);
		icon_frame_in.size_mode_x	   = ui::axis_mode_e::fixed;
		icon_frame_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		icon_frame_in.size_value	   = {theme.item_height, 1.0f};

		_icon				   = editor_icon_widgets_t::add_icon(ui, icon_frame, ICON_DD_DOWN, theme.icon_default_px_size, theme.color_text1);
		tree.draw_order(_icon) = tree.draw_order_const(_icon) + 1;

		if (config.card_accent_diamond)
		{
			_diamond = ui.allocate_widget();
			ui.set_widget_debug_name(_diamond, "fold_card_diamond");
			tree.attach(_header, _diamond);
			tree.draw_order(_diamond) = tree.draw_order_const(_header) + 1;

			ui::layout_in_t& diamond_in = tree.in(_diamond);
			diamond_in.size_mode_x		= ui::axis_mode_e::fixed;
			diamond_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			diamond_in.size_value		= {theme.item_height * 0.6f, 1.0f};
			paint.set_custom(_diamond, draw_card_diamond, this);
		}

		if (config.icon != nullptr)
		{
			const ui::widget_id_t custom_icon_frame = ui.allocate_widget();
			ui.set_widget_debug_name(custom_icon_frame, "fold_custom_icon_frame");
			tree.attach(_header, custom_icon_frame);

			ui::layout_in_t& custom_icon_in = tree.in(custom_icon_frame);
			custom_icon_in.size_mode_x		= ui::axis_mode_e::fixed;
			custom_icon_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			custom_icon_in.size_value		= {theme.item_height, 1.0f};

			const ui::widget_id_t custom_icon = editor_icon_widgets_t::add_icon(ui, custom_icon_frame, config.icon, theme.icon_default_px_size, theme.color_fold_icon);
			tree.draw_order(custom_icon)	  = tree.draw_order_const(_header) + 1;
		}

		const ui::widget_id_t label_frame = ui.allocate_widget();
		ui.set_widget_debug_name(label_frame, "fold_label_frame");
		tree.attach(_header, label_frame);

		ui::layout_in_t& label_frame_in = tree.in(label_frame);
		label_frame_in.size_mode_x		= ui::axis_mode_e::fill;
		label_frame_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		label_frame_in.size_value		= {1.0f, 1.0f};
		label_frame_in.child_clip_mode	= ui::clip_mode_e::scissor_rect;

		_label = ui.allocate_widget();
		ui.set_widget_debug_name(_label, "fold_label");
		tree.attach(label_frame, _label);
		tree.draw_order(_label) = tree.draw_order_const(_header) + 1;

		ui::layout_in_t& label_in = tree.in(_label);
		label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value		  = {0.0f, 0.5f};
		label_in.anchor_x		  = ui::anchor_e::start;
		label_in.anchor_y		  = ui::anchor_e::center;

		set_text(config.label != nullptr ? config.label : "");

		if (config.badge != nullptr)
		{
			_badge_frame = ui.allocate_widget();
			ui.set_widget_debug_name(_badge_frame, "fold_badge");
			tree.attach(_header, _badge_frame);
			tree.draw_order(_badge_frame) = tree.draw_order_const(_header) + 1;

			ui::layout_in_t& badge_in = tree.in(_badge_frame);
			badge_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			badge_in.pos_value.y	  = 0.5f;
			badge_in.anchor_y		  = ui::anchor_e::center;
			badge_in.size_mode_x	  = ui::axis_mode_e::sum_children;
			badge_in.size_mode_y	  = ui::axis_mode_e::fixed;
			badge_in.size_value		  = {1.0f, theme.item_height - 3.0f};
			badge_in.flow			  = ui::flow_e::row;
			badge_in.child_margins	  = _badge_pill ? vec4f_t{0.0f, 6.0f, 0.0f, 6.0f} : vec4f_t{0.0f, 2.0f, 0.0f, 2.0f};

			_badge_label = ui.allocate_widget();
			ui.set_widget_debug_name(_badge_label, "fold_badge_label");
			tree.attach(_badge_frame, _badge_label);
			tree.draw_order(_badge_label) = tree.draw_order_const(_badge_frame) + 1;

			ui::layout_in_t& badge_label_in = tree.in(_badge_label);
			badge_label_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			badge_label_in.pos_value.y		= 0.5f;
			badge_label_in.anchor_y			= ui::anchor_e::center;

			set_badge_text(config.badge);
		}

		if (config.settings_button)
		{
			_settings_button					= editor_icon_widgets_t::add_naked_icon_button(ui, _header, ICON_SETTINGS, theme.item_height * 0.75f, theme.color_text1, theme.color_accent1, theme.color_accent1_dim, theme.color_text_disabled);
			tree.draw_order(_settings_button)	= tree.draw_order_const(_header) + 1;
			const ui::widget_id_t settings_icon = tree.node(_settings_button).first_child;

			tree.draw_order(settings_icon) = tree.draw_order_const(_settings_button);
		}

		if (config.remove_button)
		{
			_remove_button										   = editor_icon_widgets_t::add_naked_icon_button(ui, _header, ICON_CROSS, theme.item_height * 0.75f, theme.color_text1, theme.color_accent1, theme.color_accent1_dim, theme.color_text_disabled);
			tree.draw_order(_remove_button)						   = tree.draw_order_const(_header) + 1;
			tree.draw_order(tree.node(_remove_button).first_child) = tree.draw_order_const(_remove_button);
		}

		_body = ui.allocate_widget();
		ui.set_widget_debug_name(_body, "fold_body");
		tree.attach(_root, _body);
		tree.draw_order(_body) = tree.draw_order_const(_header);

		ui::layout_in_t& body_in = tree.in(_body);
		body_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		body_in.size_value.x	 = 1.0f;
		body_in.flow			 = ui::flow_e::column;
		body_in.child_spacing	 = theme.item_spacing;

		if (_card_style)
			refresh_card_style();

		refresh();
	}

	void editor_widget_fold_t::uninit()
	{
		_ui->deallocate_widget(_root);

		_ui				 = nullptr;
		_on_pressed		 = nullptr;
		_on_fold_changed = nullptr;
		_user_data		 = nullptr;
		_root			 = NULL_WIDGET;
		_header			 = NULL_WIDGET;
		_icon			 = NULL_WIDGET;
		_diamond		 = NULL_WIDGET;
		_label			 = NULL_WIDGET;
		_badge_frame	 = NULL_WIDGET;
		_badge_label	 = NULL_WIDGET;
		_body			 = NULL_WIDGET;
		_settings_button = NULL_WIDGET;
		_remove_button	 = NULL_WIDGET;
		_folded			 = false;
		_card_style		 = false;
		_card_selected	 = false;
		_card_nested	 = false;
		_badge_pill		 = true;
	}

	void editor_widget_fold_t::set_fold(bool folded)
	{
		_folded = folded;
		refresh();

		if (_on_fold_changed != nullptr)
			_on_fold_changed(_folded, _user_data);
	}

	void editor_widget_fold_t::set_badge_text(const char* text)
	{
		if (_badge_frame == NULL_WIDGET || _badge_label == NULL_WIDGET)
			return;

		const bool has_text = text != nullptr && text[0] != '\0';
		_ui->get_tree().set_visible(_badge_frame, has_text, false);

		if (!has_text)
			return;

		_ui->set_widget_text(_badge_label, text);
		refresh_badge_style();
	}

	void editor_widget_fold_t::set_card_selected(bool selected)
	{
		if (!_card_style)
			return;

		_card_selected = selected;
		refresh_card_style();
		refresh_badge_style();
	}

	void editor_widget_fold_t::refresh_card_style()
	{
		const editor_theme_t& theme = editor_theme_t::get();
		ui::paint_layer_t&	  paint = _ui->get_paint();

		if (_card_selected)
		{
			const vec4f_t& selected_a = _card_nested ? theme.color_picker_selected_bg : theme.color_tree_selected_a;

			paint.set_rect(_header,
						   {
							   .fill_color_a = selected_a,
							   .fill_color_b = theme.color_subgroup_header,
							   .gradient	 = ui::vg_gradient_e::horizontal,
						   });

			paint.set_hover_color(_header, _card_nested ? theme.color_panel_light : theme.color_fold_header_hover);
		}
		else
		{
			const vec4f_t& idle_bg = _card_nested ? theme.color_frame_light : theme.color_subgroup_header;

			paint.set_rect(_header,
						   {
							   .fill_color_a = idle_bg,
							   .fill_color_b = idle_bg,
						   });

			paint.set_hover_color(_header, theme.color_panel_light);
		}

		paint.set_press_color(_header, theme.color_panel);
		refresh();
	}

	void editor_widget_fold_t::refresh_badge_style()
	{
		if (_badge_frame == NULL_WIDGET || _badge_label == NULL_WIDGET)
			return;

		const editor_theme_t& theme = editor_theme_t::get();
		ui::paint_layer_t&	  paint = _ui->get_paint();

		if (_badge_pill)
		{
			const vec4f_t& bg	  = _card_selected ? theme.color_badge_accent_bg : theme.color_frame;
			const vec4f_t& border = _card_selected ? theme.color_badge_accent_border : theme.color_outline_light;

			paint.set_rect(_badge_frame,
						   {
							   .fill_color_a	  = bg,
							   .fill_color_b	  = bg,
							   .outline_color	  = border,
							   .rounding		  = theme.item_rounding,
							   .outline_thickness = theme.outline_thickness,
							   .rounding_segs	  = 4,
						   });
		}

		const vec4f_t& text_color = _card_selected && _badge_pill ? theme.color_accent1 : theme.color_text1;

		paint.set_text(_badge_label,
					   _ui->widget_text(_badge_label),
					   _ui->widget_text_len(_badge_label),
					   {
						   .font		= theme.font_default_mono,
						   .color		= text_color,
						   .point_size	= theme.text_small_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });
	}

	void editor_widget_fold_t::draw_card_root(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_fold_t& fold  = *static_cast<const editor_widget_fold_t*>(user_data);
		const ui::layout_tree_t&	tree  = fold._ui->get_tree();
		const ui::layout_out_t&		out	  = tree.out(id);
		const editor_theme_t&		theme = editor_theme_t::get();

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const f32					scale	   = ui::get_valid_scale(fold._ui->get_ui_scale());
		const u32					draw_order = tree.draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const vec4f_t& fill_color	 = fold._card_nested ? theme.color_frame_light : theme.color_subgroup_body;
		const vec4f_t& outline_color = fold._card_selected ? (fold._card_nested ? theme.color_picker_selected_border : theme.color_accent0_dim) : theme.color_outline_light;

		const ui::vg_rect_paint_t card_rect{
			.fill_color_a	   = fill_color,
			.fill_color_b	   = fill_color,
			.outline_color	   = outline_color,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect(out.pos, out.pos + out.size, card_rect, state, draw_order);

		const f32	   rail_w	  = (fold._card_nested ? theme.subgroup_rail_width : theme.fold_accent_width) * scale;
		const vec4f_t& rail_color = fold._card_selected ? (fold._card_nested ? theme.color_accent1 : theme.color_accent0_light) : (fold._card_nested ? theme.color_panel_light1 : theme.color_subgroup_rail);

		const ui::vg_rect_paint_t rail_rect{
			.fill_color_a = rail_color,
			.fill_color_b = rail_color,
		};

		canvas.add_rect(out.pos, {out.pos.x + rail_w, out.pos.y + out.size.y}, rail_rect, state, draw_order);
	}

	void editor_widget_fold_t::draw_card_diamond(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_fold_t& fold  = *static_cast<const editor_widget_fold_t*>(user_data);
		const ui::layout_tree_t&	tree  = fold._ui->get_tree();
		const ui::layout_out_t&		out	  = tree.out(id);
		const editor_theme_t&		theme = editor_theme_t::get();

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const f32					scale	   = ui::get_valid_scale(fold._ui->get_ui_scale());
		const u32					draw_order = tree.draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
		const f32					cx		= out.pos.x + out.size.x * 0.5f;
		const f32					cy		= out.pos.y + out.size.y * 0.5f;
		const f32					half	= 3.5f * scale;
		const vec4f_t&				color	= fold._card_nested ? (fold._card_selected ? theme.color_accent1 : theme.color_text1) : (fold._card_selected ? theme.color_accent0_light : theme.color_accent0);
		const vec2f_t				path[4] = {
			{cx, cy - half},
			{cx + half, cy},
			{cx, cy + half},
			{cx - half, cy},
		};

		canvas.add_convex({path, 4}, {.fill_color_a = color, .fill_color_b = color, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
	}

	void editor_widget_fold_t::refresh()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		ui::layout_in_t& body_in = tree.in(_body);
		body_in.flags			 = _folded ? 0 : ui::wf_visible;
		body_in.size_mode_y		 = _folded ? ui::axis_mode_e::fixed : ui::axis_mode_e::sum_children;
		body_in.size_value.y	 = _folded ? 0.0f : 1.0f;

		_ui->set_widget_text(_icon, _folded ? ICON_DD_RIGHT : ICON_DD_DOWN);
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		const vec4f_t& icon_color = _card_style && _card_selected ? (_card_nested ? theme.color_accent1 : theme.color_fold_icon) : theme.color_text1;

		paint.set_text(_icon, _ui->widget_text(_icon), _ui->widget_text_len(_icon), {.font = theme.font_icons, .color = icon_color, .point_size = theme.icon_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_widget_fold_t::set_text(const char* text)
	{
		const editor_theme_t& theme = editor_theme_t::get();

		_ui->set_widget_text(_label, text);

		_ui->get_paint().set_text(_label,
								  _ui->widget_text(_label),
								  _ui->widget_text_len(_label),
								  {
									  .font		   = _card_style ? theme.font_default : theme.font_title_bold,
									  .color	   = theme.color_text0,
									  .point_size  = theme.text_default_px_size,
									  .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
								  });
	}

	void editor_widget_fold_t::on_background_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_fold_t& fold = *static_cast<editor_widget_fold_t*>(user_data);

		if (fold._on_pressed != nullptr)
			fold._on_pressed(fold._user_data);
	}

	void editor_widget_fold_t::on_header_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_fold_t& fold = *static_cast<editor_widget_fold_t*>(user_data);
		fold.set_fold(!fold._folded);
	}
}
