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
#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		void style_button(ui::paint_layer_t& paint, ui::widget_id_t id, editor_widget_button_style_e style)
		{
			const editor_theme_t& theme = editor_theme_t::get();
			ui::vg_rect_paint_t	  rect	= {};
			rect.outline_thickness		= theme.outline_thickness;

			switch (style)
			{
			case editor_widget_button_style_e::accent_subtle:
				rect.fill_color_a  = theme.color_button_accent_bg;
				rect.fill_color_b  = theme.color_button_accent_bg;
				rect.outline_color = theme.color_button_accent_outline;
				paint.set_rect(id, rect);
				paint.set_hover_color(id, theme.color_button_accent_hover);
				paint.set_press_color(id, theme.color_button_accent_press);
				paint.set_focus_color(id, theme.color_accent0_light);
				break;
			case editor_widget_button_style_e::accent_warm:
				rect.fill_color_a  = theme.color_icon_btn_accent_bg;
				rect.fill_color_b  = theme.color_icon_btn_accent_bg;
				rect.outline_color = theme.color_icon_btn_accent_border;
				paint.set_rect(id, rect);
				paint.set_hover_color(id, theme.color_icon_btn_accent_hover);
				paint.set_press_color(id, theme.color_accent2_dark);
				paint.set_focus_color(id, theme.color_accent2);
				break;
			case editor_widget_button_style_e::primary:
				rect.fill_color_a  = theme.color_button_primary_a;
				rect.fill_color_b  = theme.color_button_primary_b;
				rect.outline_color = theme.color_button_primary_outline;
				rect.gradient	   = ui::vg_gradient_e::vertical;
				paint.set_rect(id, rect);
				paint.set_hover_color(id, theme.color_button_primary_hover);
				paint.set_press_color(id, theme.color_button_primary_press);
				paint.set_focus_color(id, theme.color_accent1);
				break;
			default:
				rect.fill_color_a  = theme.color_panel_light1;
				rect.fill_color_b  = theme.color_panel_light;
				rect.outline_color = theme.color_outline_light;
				paint.set_rect(id, rect);
				paint.set_hover_color(id, theme.color_panel_light2);
				paint.set_press_color(id, theme.color_panel);
				paint.set_focus_color(id, theme.color_accent0);
				break;
			}
		}

		void style_label(ui::ui_context& ui, ui::widget_id_t id, const vec4f_t& color, editor_widget_button_style_e style)
		{
			const editor_theme_t& theme		  = editor_theme_t::get();
			const sid_t			  font		  = style == editor_widget_button_style_e::normal ? theme.font_default : theme.font_title_bold;
			const vec4f_t&		  default_col = style == editor_widget_button_style_e::accent_subtle ? theme.color_button_accent_text : (style == editor_widget_button_style_e::accent_warm ? theme.color_button_warm_text : theme.color_text0);

			ui.get_paint().set_text(
				id, ui.widget_text(id), ui.widget_text_len(id), {.font = font, .color = color.w == 0.0f ? default_col : color, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		void set_label_text(ui::ui_context& ui, ui::widget_id_t id, const char* text, const vec4f_t& color, editor_widget_button_style_e style)
		{
			ui.set_widget_text(id, text != nullptr ? text : "");
			style_label(ui, id, color, style);
		}
	}

	void editor_widget_button_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_widget_button_config_t& config)
	{
		_ui		= &ui;
		_config = config;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "button");
		tree.attach(parent, _root);

		if (config.elevate_draw_order)
			tree.draw_order(_root) = tree.draw_order_const(parent) + 1;

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flags			 = ui::wf_visible | ui::wf_input | ui::wf_focusable | ui::wf_key_click;
		apply_editor_widget_width(root_in, config.width);

		const f32 default_height = config.style == editor_widget_button_style_e::accent_subtle ? theme.action_button_height : theme.item_height;
		root_in.size_mode_y		 = ui::axis_mode_e::fixed;
		root_in.size_value.y	 = config.height > 0.0f ? config.height : default_height;

		style_button(paint, _root, config.style);
		paint.set_disabled_color(_root, theme.color_frame_dark);

		_label = ui.allocate_widget();
		ui.set_widget_debug_name(_label, "button_label");
		tree.attach(_root, _label);
		tree.draw_order(_label) = tree.draw_order_const(_root) + 1;

		ui::layout_in_t& label_in = tree.in(_label);
		label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value		  = {0.5f, 0.5f};
		label_in.anchor_x		  = ui::anchor_e::center;
		label_in.anchor_y		  = ui::anchor_e::center;

		set_label_text(ui, _label, config.text, vec4f_t::zero, config.style);
		paint.set_disabled_color(_label, theme.color_text_disabled);
		paint.set_state_source(_label, _root);
	}

	void editor_widget_button_t::uninit()
	{
		_ui->deallocate_widget(_root);

		_ui		= nullptr;
		_root	= NULL_WIDGET;
		_label	= NULL_WIDGET;
		_config = {};
	}

	void editor_widget_button_t::set_text(const char* text, const vec4f_t& color)
	{
		_config.text = text;

		set_label_text(*_ui, _label, text, color, _config.style);
	}

	void editor_widget_button_t::set_style(editor_widget_button_style_e style)
	{
		_config.style = style;

		style_button(_ui->get_paint(), _root, style);
		style_label(*_ui, _label, vec4f_t::zero, style);
	}
}
