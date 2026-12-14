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
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	void editor_icon_button_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_icon_button_config_t& config)
	{
		const editor_theme_t& theme = editor_theme_t::get();

		_ui		  = &ui;
		_config	  = config;
		_toggled  = config.toggled;
		_disabled = false;

		if (_config.style != editor_icon_button_style_e::custom)
		{
			if (_config.size <= 0.0f)
				_config.size = theme.action_button_height;

			if (_config.icon_size <= 0.0f)
			{
				if (_config.use_regular_font)
					_config.icon_size = theme.text_default_px_size;
				else
				{
					const bool is_rail = _config.style == editor_icon_button_style_e::rail || _config.style == editor_icon_button_style_e::rail_mode || _config.style == editor_icon_button_style_e::rail_toggle;
					_config.icon_size  = is_rail && _config.size > theme.item_height ? theme.text_big_px_size : theme.icon_default_px_size;
				}
			}

			if (_config.rounding <= 0.0f)
				_config.rounding = theme.item_rounding;
		}

		ui::layout_tree_t& tree = ui.get_tree();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "icon_button");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flags			 = ui::wf_visible | ui::wf_input;
		root_in.size_mode_x		 = ui::axis_mode_e::copy_other;
		root_in.size_mode_y		 = ui::axis_mode_e::fixed;
		root_in.size_value		 = {_config.size, _config.size};
		root_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		root_in.pos_value.y		 = 0.5f;
		root_in.anchor_y		 = ui::anchor_e::center;

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_click			   = on_click;
		ui.get_input().set_listener(_root, listener);

		_icon = ui.allocate_widget();
		ui.set_widget_debug_name(_icon, "icon_button_icon");
		tree.attach(_root, _icon);
		tree.draw_order(_icon) = tree.draw_order_const(_root) + 1;

		ui::layout_in_t& icon_in = tree.in(_icon);
		icon_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		icon_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		icon_in.pos_value		 = {0.5f, 0.5f};
		icon_in.anchor_x		 = ui::anchor_e::center;
		icon_in.anchor_y		 = ui::anchor_e::center;

		if (config.tooltip != nullptr)
		{
			editor_tooltip_desc_t tooltip = {};
			tooltip.text				  = config.tooltip;
			editor_tooltip_controller_t::find(ui)->set_tooltip(_root, tooltip);
		}

		refresh();
	}

	void editor_icon_button_t::uninit()
	{
		if (_config.tooltip != nullptr)
			editor_tooltip_controller_t::find(*_ui)->clear_tooltip(_root);

		_ui->deallocate_widget(_root);

		_ui		  = nullptr;
		_root	  = NULL_WIDGET;
		_icon	  = NULL_WIDGET;
		_config	  = {};
		_toggled  = false;
		_disabled = false;
	}

	void editor_icon_button_t::set_toggled(bool toggled)
	{
		_toggled = toggled;
		refresh();
	}

	void editor_icon_button_t::set_disabled(bool disabled)
	{
		_disabled = disabled;

		ui::layout_in_t& root_in = _ui->get_tree().in(_root);

		if (_disabled)
			root_in.flags |= ui::wf_disabled;
		else
			root_in.flags &= ~ui::wf_disabled;

		refresh();
	}

	void editor_icon_button_t::set_style(editor_icon_button_style_e style)
	{
		_config.style = style;
		refresh();
	}

	void editor_icon_button_t::refresh()
	{
		const editor_theme_t& theme = editor_theme_t::get();
		ui::paint_layer_t&	  paint = _ui->get_paint();

		vec4f_t frame_color			  = _config.frame_color;
		vec4f_t outline_color		  = _config.outline_color;
		vec4f_t toggled_frame_color	  = _config.toggled_frame_color;
		vec4f_t toggled_outline_color = _config.toggled_outline_color;
		vec4f_t hover_color			  = _config.hover_color;
		vec4f_t toggled_hover_color	  = _config.toggled_hover_color;
		vec4f_t press_color			  = _config.press_color;
		vec4f_t base_icon_color		  = _config.icon_color;
		vec4f_t toggled_icon_color	  = _config.toggled_icon_color;
		vec4f_t disabled_color		  = _config.disabled_color;

		if (_config.style == editor_icon_button_style_e::toolbar)
		{
			frame_color			  = theme.color_frame_light;
			outline_color		  = theme.color_outline_light;
			toggled_frame_color	  = theme.color_panel_light;
			toggled_outline_color = theme.color_outline_light;
			hover_color			  = theme.color_panel_light;
			toggled_hover_color	  = theme.color_panel_light1;
			press_color			  = theme.color_frame;
			base_icon_color		  = theme.color_text0;
			toggled_icon_color	  = theme.color_text0;
			disabled_color		  = theme.color_text_disabled;
		}
		else if (_config.style == editor_icon_button_style_e::toolbar_accent)
		{
			frame_color			  = theme.color_icon_btn_accent_bg;
			outline_color		  = theme.color_icon_btn_accent_border;
			toggled_frame_color	  = theme.color_accent2_dim;
			toggled_outline_color = theme.color_accent2;
			hover_color			  = theme.color_icon_btn_accent_hover;
			toggled_hover_color	  = theme.color_accent2;
			press_color			  = theme.color_accent2_dark;
			base_icon_color		  = theme.color_accent2;
			toggled_icon_color	  = theme.color_text0;
			disabled_color		  = theme.color_text_disabled;
		}
		else if (_config.style == editor_icon_button_style_e::rail || _config.style == editor_icon_button_style_e::rail_mode || _config.style == editor_icon_button_style_e::rail_toggle)
		{
			frame_color		= theme.color_panel;
			outline_color	= theme.color_outline_light;
			hover_color		= theme.color_panel_light;
			press_color		= theme.color_frame;
			base_icon_color = theme.color_text_label;
			disabled_color	= theme.color_text_disabled;

			if (_config.style == editor_icon_button_style_e::rail_mode)
			{
				toggled_frame_color	  = theme.color_button_accent_hover;
				toggled_outline_color = theme.color_button_accent_outline;
				toggled_hover_color	  = theme.color_tree_selected_hover;
				toggled_icon_color	  = theme.color_button_accent_text;
			}
			else if (_config.style == editor_icon_button_style_e::rail_toggle)
			{
				toggled_frame_color	  = theme.color_accent1_subtle_bg;
				toggled_outline_color = theme.color_accent1_subtle_border;
				toggled_hover_color	  = theme.color_accent1_subtle_hover;
				toggled_icon_color	  = theme.color_accent1;
			}
			else
			{
				toggled_frame_color	  = theme.color_panel_light;
				toggled_outline_color = theme.color_outline_light;
				toggled_hover_color	  = theme.color_panel_light1;
				toggled_icon_color	  = theme.color_text0;
			}
		}

		ui::vg_rect_paint_t rect	= {};
		const bool			toggled = _config.toggle_enabled && _toggled;
		const vec4f_t		color	= toggled ? toggled_frame_color : frame_color;
		rect.fill_color_a			= color;
		rect.fill_color_b			= color;
		rect.rounding				= _config.rounding;
		rect.outline_color			= toggled ? toggled_outline_color : outline_color;
		rect.outline_thickness		= theme.outline_thickness;

		paint.set_rect(_root, rect);
		paint.set_hover_color(_root, toggled ? toggled_hover_color : hover_color);
		paint.set_press_color(_root, press_color);

		const vec4f_t icon_color = toggled && toggled_icon_color.w != 0.0f ? toggled_icon_color : base_icon_color;
		const sid_t	  icon_font	 = _config.use_regular_font ? theme.font_default : theme.font_icons;
		_ui->set_widget_text(_icon, get_icon());

		paint.set_text(_icon,
					   _ui->widget_text(_icon),
					   _ui->widget_text_len(_icon),
					   {
						   .font		 = icon_font,
						   .color		 = icon_color,
						   .point_size	 = _config.icon_size,
						   .spacing		 = 0,
						   .raster_mode	 = editor_text_rasterization_t::get_rasterization_type(),
						   .tight_bounds = !_config.use_regular_font,
					   });

		paint.set_disabled_color(_icon, disabled_color);
		paint.set_state_source(_icon, _root);
	}

	const char* editor_icon_button_t::get_icon() const
	{
		if (_config.toggle_enabled && _toggled && _config.toggled_icon != nullptr)
			return _config.toggled_icon;
		return _config.icon;
	}

	void editor_icon_button_t::on_click(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_icon_button_t& button = *static_cast<editor_icon_button_t*>(user_data);
		if (button._disabled)
			return;

		if (button._config.toggle_enabled)
		{
			button._toggled = !button._toggled;
			button.refresh();
		}
		if (button._config.on_clicked != nullptr)
			button._config.on_clicked(button._toggled, button._config.user_data);
	}
}
