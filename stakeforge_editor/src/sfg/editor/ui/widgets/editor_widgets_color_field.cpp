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
#include "editor/ui/widgets/editor_widgets_color_field.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/popups/editor_popup_color_wheel.hpp"

#include <sfg/core/io/assert.hpp>
#include <sfg/core/math/color_utils.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	void editor_color_field_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_color_field_config_t& config)
	{
		_ui		= &ui;
		_config = config;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "color_field");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flags			 = ui::wf_visible;
		apply_editor_widget_width(root_in, config.width);
		root_in.size_mode_y	  = ui::axis_mode_e::fixed;
		root_in.size_value.y  = theme.item_height;
		root_in.flow		  = ui::flow_e::row;
		root_in.child_spacing = theme.item_spacing;

		_swatch = ui.allocate_widget();
		ui.set_widget_debug_name(_swatch, "color_field_swatch");
		tree.attach(_root, _swatch);

		ui::layout_in_t& swatch_in = tree.in(_swatch);
		swatch_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_focusable;
		swatch_in.size_mode_x	   = ui::axis_mode_e::fill;
		swatch_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		swatch_in.size_value	   = {1.0f, 1.0f};
		paint.set_focus_color(_swatch, theme.color_accent0);

		ui::listener_bundle_t listener = {};
		listener.user_data			   = this;
		listener.on_press			   = on_press;
		ui.get_input().set_listener(_swatch, listener);

		_label = ui.allocate_widget();
		ui.set_widget_debug_name(_label, "color_field_label");
		tree.attach(_swatch, _label);
		tree.draw_order(_label) = tree.draw_order_const(_swatch) + 1;

		ui::layout_in_t& label_in = tree.in(_label);
		label_in.flags			  = 0;
		label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value		  = {0.5f, 0.5f};
		label_in.anchor_x		  = ui::anchor_e::center;
		label_in.anchor_y		  = ui::anchor_e::center;
		ui.set_widget_text(_label, "Mixed");

		u8* hex_field = reinterpret_cast<u8*>(_hex_value);

		_hex_input.init(ui,
						_root,
						{
							.field =
								{
									.fields		= {.data = &hex_field, .size = 1},
									.field_size = sizeof(_hex_value),
									.type		= editor_input_field_field_type_e::char_array,
								},
							.callbacks =
								{
									.edit_begin		= on_hex_edit_begin,
									.edited			= on_hex_changed,
									.edit_submitted = on_hex_submitted,
									.user_data		= this,
								},
							.placeholder   = "#RRGGBB",
							.use_monospace = true,
						});

		ui::layout_in_t& hex_in = tree.in(_hex_input.get_root());
		hex_in.size_mode_x		= ui::axis_mode_e::fixed;
		hex_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		hex_in.size_value		= {theme.item_height * 4.0f, 1.0f};

		update_field_data(config.field);
	}

	void editor_color_field_t::uninit()
	{
		if (_color_wheel_popup != nullptr)
			editor_popup_controller_t::find(*_ui)->close_popup(false);

		_hex_input.uninit();
		_ui->deallocate_widget(_root);

		_ui		= nullptr;
		_root	= NULL_WIDGET;
		_swatch = NULL_WIDGET;
		_label	= NULL_WIDGET;
		_fields.resize(0);
		_float4_fields.resize(0);
		_config		  = {};
		_color		  = {};
		_hex_value[0] = '\0';
		_mixed		  = false;
		_edit_active  = false;
		_edit_dirty	  = false;
	}

	void editor_color_field_t::set_color(const color_t& color)
	{
		_color = color;
		_mixed = false;
		modify_field();
		refresh_color();
	}

	void editor_color_field_t::update_field_data(editor_color_field_field_t field)
	{
		if (field.fields.size > 0)
		{
			if (field.fields.data != _fields.data())
				_fields.assign(field.fields.data, field.fields.data + field.fields.size);

			_float4_fields.resize(0);
			field.fields		= {.data = _fields.data(), .size = _fields.size()};
			field.float4_fields = {};
			_color				= *field.fields.data[0];
		}
		else
		{
			if (field.float4_fields.data != _float4_fields.data())
				_float4_fields.assign(field.float4_fields.data, field.float4_fields.data + field.float4_fields.size);

			_fields.resize(0);
			field.fields		= {};
			field.float4_fields = {.data = _float4_fields.data(), .size = _float4_fields.size()};
			const f32* value	= field.float4_fields.data[0];
			_color				= {value[0], value[1], value[2], value[3]};
		}

		_config.field = field;
		_mixed		  = false;

		if (field.fields.size > 0)
		{
			for (size_t i = 1; i < field.fields.size; ++i)
			{
				if (*field.fields.data[i] != _color)
				{
					_mixed = true;
					break;
				}
			}
		}
		else
		{
			for (size_t i = 1; i < field.float4_fields.size; ++i)
			{
				const f32* value = field.float4_fields.data[i];

				if (color_t(value[0], value[1], value[2], value[3]) != _color)
				{
					_mixed = true;
					break;
				}
			}
		}

		refresh_color();
	}

	void editor_color_field_t::refresh_field_data()
	{
		update_field_data(_config.field);
	}

	void editor_color_field_t::refresh_color()
	{
		const editor_theme_t& theme = editor_theme_t::get();
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		ui::vg_rect_paint_t	  rect	= {};
		rect.fill_color_a			= _mixed ? theme.color_frame : _color.to_vector();
		rect.fill_color_b			= rect.fill_color_a;
		rect.outline_color			= theme.color_outline_light;
		rect.outline_thickness		= theme.outline_thickness;
		rect.rounding				= theme.item_rounding;
		rect.rounding_segs			= 4;
		rect.aa_thickness			= theme.aa_thickness;
		paint.set_rect(_swatch, rect);
		tree.in(_swatch).flags = ui::wf_visible | ui::wf_input | ui::wf_focusable;
		tree.in(_label).flags  = _mixed ? ui::wf_visible : 0;

		if (_mixed)
		{
			paint.set_text(_label,
						   _ui->widget_text(_label),
						   _ui->widget_text_len(_label),
						   {.font = theme.font_default, .color = theme.color_accent_warn, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}
		else
			paint.clear(_label);

		refresh_hex();
	}

	void editor_color_field_t::refresh_hex()
	{
		if (_hex_input.is_editing())
			return;

		if (_mixed)
		{
			_hex_value[0] = '\0';
		}
		else
		{
			color_t display_linear = _color;

			if (_config.hdr)
			{
				const f32 max_channel = math::max(display_linear.x, math::max(display_linear.y, display_linear.z));

				if (max_channel > 1.0f)
				{
					display_linear.x /= max_channel;
					display_linear.y /= max_channel;
					display_linear.z /= max_channel;
				}
			}

			color_t display_srgb = color_utils_t::linear_to_srgb(display_linear);
			display_srgb.w		 = _color.w;
			color_utils_t::to_hex(display_srgb, _hex_value, sizeof(_hex_value));
		}

		_hex_input.refresh_field_data();
	}

	void editor_color_field_t::modify_field()
	{
		if (_config.field.fields.size > 0)
		{
			for (size_t i = 0; i < _config.field.fields.size; ++i)
				*_config.field.fields.data[i] = _color;
		}
		else
		{
			for (size_t i = 0; i < _config.field.float4_fields.size; ++i)
			{
				f32* value = _config.field.float4_fields.data[i];

				value[0] = _color.x;
				value[1] = _color.y;
				value[2] = _color.z;
				value[3] = _color.w;
			}
		}

		if (_config.callbacks.edited != nullptr)
			_config.callbacks.edited(_config.callbacks.user_data);
	}

	void editor_color_field_t::begin_edit()
	{
		if (_edit_active)
			return;
		_edit_active = true;
		if (_config.callbacks.edit_begin != nullptr)
			_config.callbacks.edit_begin(_config.callbacks.user_data);
	}

	void editor_color_field_t::submit_edit()
	{
		if (!_edit_dirty)
		{
			_edit_active = false;
			return;
		}

		const editor_widget_callback_fn edit_submitted	   = _config.callbacks.edit_submitted;
		void* const						callback_user_data = _config.callbacks.user_data;
		_edit_active									   = false;
		_edit_dirty										   = false;

		if (edit_submitted != nullptr)
			edit_submitted(callback_user_data);
	}

	void editor_color_field_t::on_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_color_field_t&	   field = *static_cast<editor_color_field_t*>(user_data);
		editor_popup_controller_t* popup = editor_popup_controller_t::find(*field._ui);

		popup->request_custom_popup({
			.install   = on_color_wheel_popup_install,
			.uninstall = on_color_wheel_popup_uninstall,
			.user_data = &field,
			.pos	   = editor_popup_color_wheel_t::calculate_position(*field._ui, pos, field._config.hdr),
		});
	}

	void editor_color_field_t::on_hex_edit_begin(void* user_data)
	{
		static_cast<editor_color_field_t*>(user_data)->begin_edit();
	}

	void editor_color_field_t::on_hex_changed(void* user_data)
	{
		editor_color_field_t& field	 = *static_cast<editor_color_field_t*>(user_data);
		const char*			  digits = field._hex_value[0] == '#' ? field._hex_value + 1 : field._hex_value;
		size_t				  len	 = 0;

		while (digits[len] != '\0')
		{
			const char c	 = digits[len];
			const bool valid = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');

			if (!valid || len >= 6)
				return;

			++len;
		}

		if (len != 6)
			return;

		char normalized[8] = {};
		normalized[0]	   = '#';
		SFG_MEMCPY(normalized + 1, digits, 6);
		normalized[7] = '\0';

		const color_t parsed_srgb = color_utils_t::from_hex(normalized);
		color_t		  next_linear = color_utils_t::srgb_to_linear(parsed_srgb);

		if (field._config.hdr)
		{
			const f32 max_channel = math::max(field._color.x, math::max(field._color.y, field._color.z));

			if (max_channel > 1.0f)
			{
				next_linear.x *= max_channel;
				next_linear.y *= max_channel;
				next_linear.z *= max_channel;
			}
		}

		next_linear.w = field._color.w;

		if (!field._mixed && next_linear == field._color)
			return;

		field._color	  = next_linear;
		field._mixed	  = false;
		field._edit_dirty = true;
		field.modify_field();
		field.refresh_color();
	}

	void editor_color_field_t::on_hex_submitted(void* user_data)
	{
		editor_color_field_t& field = *static_cast<editor_color_field_t*>(user_data);
		field.submit_edit();
		field.refresh_hex();
	}

	void editor_color_field_t::on_color_wheel_popup_install(ui::ui_context& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_color_field_t& field = *static_cast<editor_color_field_t*>(user_data);
		color_t*			  color = &field._color;
		field._color_wheel_popup	= new editor_popup_color_wheel_t();
		field._color_wheel_popup->init(ui,
									   parent,
									   {
										   .fields			= {.data = &color, .size = 1},
										   .edit_begin		= on_color_wheel_edit_begin,
										   .on_data_changed = on_color_wheel_data_changed,
										   .user_data		= &field,
										   .hdr				= field._config.hdr,
									   });
	}

	void editor_color_field_t::on_color_wheel_popup_uninstall(ui::ui_context& ui, void* user_data)
	{
		editor_color_field_t& field = *static_cast<editor_color_field_t*>(user_data);
		field._color_wheel_popup->uninit();
		delete field._color_wheel_popup;
		field._color_wheel_popup = nullptr;
		field.submit_edit();
	}

	void editor_color_field_t::on_color_wheel_edit_begin(void* user_data)
	{
		static_cast<editor_color_field_t*>(user_data)->begin_edit();
	}

	void editor_color_field_t::on_color_wheel_data_changed(void* user_data)
	{
		editor_color_field_t& field	  = *static_cast<editor_color_field_t*>(user_data);
		bool				  changed = field._mixed;

		if (field._config.field.fields.size > 0)
		{
			for (size_t i = 0; i < field._config.field.fields.size; ++i)
				changed |= *field._config.field.fields.data[i] != field._color;
		}
		else
		{
			for (size_t i = 0; i < field._config.field.float4_fields.size; ++i)
			{
				const f32* value = field._config.field.float4_fields.data[i];
				changed |= color_t(value[0], value[1], value[2], value[3]) != field._color;
			}
		}

		if (!changed)
			return;

		field._mixed = false;
		field.modify_field();
		field.refresh_color();
		field._edit_dirty = true;
	}

}
