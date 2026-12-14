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
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include <sfg/core/data/frame_string.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		constexpr u32 POPUP_FG_DRAW_ORDER = 61000u;
		constexpr u32 POPUP_DRAW_ORDER	  = 61001u;
		constexpr u32 POPUP_VISIBLE_ROWS  = 8u;

		editor_popup_controller_t* s_controllers[editor_popup_controller_t::MAX_CONTROLLERS] = {};
		u32						   s_controller_count										 = 0;

		void set_focusable_widget_visible(ui::layout_tree_t& tree, ui::widget_id_t id, bool visible, bool input)
		{
			ui::layout_in_t& in = tree.in(id);
			in.flags			= visible ? static_cast<u16>(ui::wf_visible | (input ? ui::wf_input : 0) | ui::wf_focusable) : 0;
		}
	}

	void editor_popup_controller_t::init(ui::ui_context& ui)
	{
		SFG_ASSERT(s_controller_count < MAX_CONTROLLERS);

		_ui							= &ui;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_foreground = ui.allocate_widget();
		ui.set_widget_debug_name(_foreground, "popup_foreground");
		tree.attach(ui.get_root(), _foreground);
		tree.draw_order(_foreground) = POPUP_FG_DRAW_ORDER;

		ui::layout_in_t& foreground_in = tree.in(_foreground);
		foreground_in.flags			   = 0;
		foreground_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		foreground_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		foreground_in.size_value	   = {1.0f, 1.0f};

		_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_frame, "popup_frame");
		tree.attach(_foreground, _frame);
		tree.draw_order(_frame) = POPUP_DRAW_ORDER;
		ui.set_post_layout_tick(_foreground, on_post_layout_tick, this);

		ui::layout_in_t& frame_in = tree.in(_frame);
		frame_in.flags			  = 0;
		frame_in.pos_mode_x		  = ui::pos_mode_e::absolute_screen;
		frame_in.pos_mode_y		  = ui::pos_mode_e::absolute_screen;
		frame_in.size_mode_x	  = ui::axis_mode_e::fixed;
		frame_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		frame_in.flow			  = ui::flow_e::column;
		frame_in.child_spacing	  = 0.0f;
		frame_in.child_margins	  = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};

		ui::vg_rect_paint_t frame_rect = {};
		frame_rect.fill_color_a		   = theme.color_frame_light;
		frame_rect.fill_color_b		   = theme.color_frame_light;
		frame_rect.outline_color	   = theme.color_outline_light;
		frame_rect.outline_thickness   = theme.outline_thickness;
		paint.set_rect(_frame, frame_rect);

		_list_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_list_frame, "popup_list_frame");
		tree.draw_order(_list_frame) = tree.draw_order_const(_frame);

		ui::layout_in_t& list_frame_in = tree.in(_list_frame);
		list_frame_in.flags			   = 0;
		list_frame_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		list_frame_in.size_mode_y	   = ui::axis_mode_e::fixed;
		list_frame_in.size_value	   = {1.0f, theme.item_height};
		list_frame_in.flow			   = ui::flow_e::column;
		list_frame_in.child_spacing	   = 0.0f;
		list_frame_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;

		ui::listener_bundle_t row_listener = {};
		row_listener.user_data			   = this;
		row_listener.on_click			   = on_row_click;
		row_listener.on_key				   = on_row_key;

		for (u32 i = 0; i < MAX_ITEMS; ++i)
		{
			const f32 row_margin = theme.outline_thickness;

			_row_frames[i] = ui.allocate_widget();
			ui.set_widget_debug_name(_row_frames[i], "popup_item");
			tree.attach(_list_frame, _row_frames[i]);
			tree.draw_order(_row_frames[i]) = tree.draw_order_const(_list_frame) + 1;

			ui::layout_in_t& row_in = tree.in(_row_frames[i]);
			row_in.flags			= 0;
			row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			row_in.size_mode_y		= ui::axis_mode_e::fixed;
			row_in.size_value		= {1.0f, theme.item_height + row_margin * 2.0f};
			row_in.flow				= ui::flow_e::none;
			row_in.child_spacing	= 0.0f;
			row_in.child_margins	= {row_margin, row_margin, row_margin, row_margin};

			ui::vg_rect_paint_t row_rect = {};
			row_rect.fill_color_a		 = {0.0f, 0.0f, 0.0f, 0.0f};
			row_rect.fill_color_b		 = {0.0f, 0.0f, 0.0f, 0.0f};
			paint.set_rect(_row_frames[i], row_rect);
			ui.get_input().set_listener(_row_frames[i], row_listener);

			_row_inner_frames[i] = ui.allocate_widget();
			ui.set_widget_debug_name(_row_inner_frames[i], "popup_item_inner");
			tree.attach(_row_frames[i], _row_inner_frames[i]);

			ui::layout_in_t& inner_in = tree.in(_row_inner_frames[i]);
			inner_in.flags			  = ui::wf_visible;
			inner_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
			inner_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
			inner_in.size_value		  = {1.0f, 1.0f};
			inner_in.flow			  = ui::flow_e::row;
			inner_in.child_spacing	  = 0.0f;
			inner_in.child_margins	  = {0.0f, theme.margin_horizontal, 0.0f, 0.0f};

			paint.set_rect(_row_inner_frames[i], row_rect);
			paint.set_hover_color(_row_inner_frames[i], theme.color_panel);
			paint.set_press_color(_row_inner_frames[i], theme.color_frame_light);
			paint.set_focus_color(_row_inner_frames[i], theme.color_accent0);
			paint.set_state_source(_row_inner_frames[i], _row_frames[i]);

			_row_markers[i] = ui.allocate_widget();
			ui.set_widget_debug_name(_row_markers[i], "popup_selected_marker");
			tree.attach(_row_inner_frames[i], _row_markers[i]);

			ui::layout_in_t& marker_in = tree.in(_row_markers[i]);
			marker_in.flags			   = ui::wf_visible;
			marker_in.size_mode_x	   = ui::axis_mode_e::fixed;
			marker_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
			marker_in.size_value	   = {theme.item_height, 1.0f};

			_row_marker_labels[i] = ui.allocate_widget();
			ui.set_widget_debug_name(_row_marker_labels[i], "popup_selected_marker_icon");
			tree.attach(_row_markers[i], _row_marker_labels[i]);

			ui::layout_in_t& marker_label_in = tree.in(_row_marker_labels[i]);
			marker_label_in.flags			 = 0;
			marker_label_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
			marker_label_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			marker_label_in.pos_value		 = {0.5f, 0.5f};
			marker_label_in.anchor_x		 = ui::anchor_e::center;
			marker_label_in.anchor_y		 = ui::anchor_e::center;
			ui.set_widget_text(_row_marker_labels[i], ICON_FILLED_CIRCLE);

			paint.set_text(_row_marker_labels[i],
						   ui.widget_text(_row_marker_labels[i]),
						   ui.widget_text_len(_row_marker_labels[i]),
						   {.font = theme.font_icons, .color = theme.color_accent0, .point_size = theme.icon_default_px_size * 0.75f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});

			_row_labels[i] = ui.allocate_widget();
			ui.set_widget_debug_name(_row_labels[i], "popup_item_label");
			tree.attach(_row_inner_frames[i], _row_labels[i]);

			ui::layout_in_t& label_in = tree.in(_row_labels[i]);
			label_in.flags			  = ui::wf_visible;
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;
			paint.set_text(_row_labels[i], nullptr, 0, {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		tree.attach(_frame, _list_frame);
		ui.set_pre_layout_tick(_list_frame, on_list_tick, this);

		editor_scrollbar_config_t scrollbar_config = {};
		scrollbar_config.target					   = _list_frame;
		scrollbar_config.axes					   = editor_scrollbar_axis_y;
		_list_scrollbar.init(ui, scrollbar_config);

		u8*							input_text_field = reinterpret_cast<u8*>(&_input_text);
		editor_input_field_config_t input_config	 = {};

		input_config.field = {
			.fields = {.data = &input_text_field, .size = 1},
			.type	= editor_input_field_field_type_e::string,
		};

		input_config.callbacks.user_data = this;
		input_config.return_pressed		 = on_input_submitted;
		input_config.escape_pressed		 = on_input_cancelled;
		_input.init(ui, _foreground, input_config);
		s_controllers[s_controller_count++] = this;
		set_visible(false);
	}

	void editor_popup_controller_t::uninit()
	{
		close_popup(false);
		_list_scrollbar.uninit();
		_input.uninit();
		_ui->deallocate_widget(_foreground);

		for (u32 i = 0; i < s_controller_count; ++i)
		{
			if (s_controllers[i] == this)
			{
				s_controllers[i]					  = s_controllers[s_controller_count - 1];
				s_controllers[s_controller_count - 1] = nullptr;
				s_controller_count--;
				break;
			}
		}

		_ui			 = nullptr;
		_foreground	 = NULL_WIDGET;
		_frame		 = NULL_WIDGET;
		_list_frame	 = NULL_WIDGET;
		_desc		 = {};
		_input_desc	 = {};
		_custom_desc = {};
		_mode		 = popup_mode_e::none;
		_visible	 = false;

		for (u32 i = 0; i < MAX_ITEMS; ++i)
		{
			_row_frames[i]		  = NULL_WIDGET;
			_row_inner_frames[i]  = NULL_WIDGET;
			_row_markers[i]		  = NULL_WIDGET;
			_row_marker_labels[i] = NULL_WIDGET;
			_row_labels[i]		  = NULL_WIDGET;
			_items[i]			  = {};
		}

		_input_text.resize(0);
	}

	void editor_popup_controller_t::request_popup(const editor_popup_desc_t& desc)
	{
		SFG_ASSERT(desc.item_count <= MAX_ITEMS);

		close_popup(false);
		_desc = desc;
		_mode = popup_mode_e::items;

		for (u32 i = 0; i < MAX_ITEMS; ++i)
			_items[i] = i < desc.item_count ? desc.items[i] : editor_popup_item_desc_t{};

		refresh_rows();
		refresh_layout();
		begin_list_scroll_to_selected();
		set_visible(true);

		ui::widget_id_t popup_roots[] = {_frame, _list_scrollbar.get_root()};
		_ui->get_input().set_popup_scope(_frame, popup_roots, 2, on_popup_outside, this);
	}

	void editor_popup_controller_t::request_input_popup(const editor_input_popup_desc_t& desc)
	{
		close_popup(false);
		_input_desc = desc;
		_mode		= popup_mode_e::input;
		_input_text = desc.text != nullptr ? desc.text : "";
		_input.refresh_field_data();

		refresh_layout();
		set_visible(true);
		_ui->get_input().set_focus(_input.get_root(), false);
		_input.select_all();

		ui::widget_id_t popup_roots[] = {_input.get_root()};
		_ui->get_input().set_popup_scope(_input.get_root(), popup_roots, 1, on_popup_outside, this);
	}

	void editor_popup_controller_t::request_custom_popup(const editor_custom_popup_desc_t& desc)
	{
		SFG_ASSERT(desc.install != nullptr);
		SFG_ASSERT(desc.uninstall != nullptr);

		close_popup(false);
		_custom_desc = desc;
		_mode		 = popup_mode_e::custom;
		refresh_layout();
		_custom_desc.install(*_ui, _frame, _custom_desc.user_data);
		set_visible(true);

		ui::widget_id_t popup_roots[] = {_frame};
		_ui->get_input().set_popup_scope(_frame, popup_roots, 1, on_popup_outside, this);
	}

	void editor_popup_controller_t::update_popup_items(const editor_popup_item_desc_t* items, u16 item_count)
	{
		SFG_ASSERT(_visible && _mode == popup_mode_e::items && item_count == _desc.item_count);
		for (u32 i = 0; i < item_count; ++i)
			_items[i] = items[i];
		refresh_rows();
	}

	void editor_popup_controller_t::close_popup(bool notify_input)
	{
		close_popup_internal(notify_input ? input_close_reason_e::submitted : input_close_reason_e::silent);
	}

	void editor_popup_controller_t::close_popup_internal(input_close_reason_e input_close_reason)
	{
		if (_ui == nullptr || !_visible)
			return;

		const bool							   notify_input_submitted	= input_close_reason == input_close_reason_e::submitted && _mode == popup_mode_e::input && _input_desc.submitted != nullptr;
		const bool							   notify_input_cancelled	= input_close_reason == input_close_reason_e::cancelled && _mode == popup_mode_e::input && _input_desc.cancelled != nullptr;
		const editor_popup_input_submitted_fn  input_submitted			= _input_desc.submitted;
		const editor_popup_closed_fn		   input_cancelled			= _input_desc.cancelled;
		void*								   input_callback_user_data = _input_desc.user_data;
		const frame_string_t<char>			   input_value				= _input_text.c_str();
		editor_popup_closed_fn				   popup_closed				= nullptr;
		void*								   popup_closed_user_data	= nullptr;
		const editor_custom_popup_uninstall_fn custom_uninstall			= _mode == popup_mode_e::custom ? _custom_desc.uninstall : nullptr;
		void*								   custom_user_data			= _custom_desc.user_data;

		switch (_mode)
		{
		case popup_mode_e::items:
			popup_closed		   = _desc.closed;
			popup_closed_user_data = _desc.user_data;
			break;
		default:
			break;
		}

		set_visible(false);
		_ui->get_input().clear_popup_scope();

		if (custom_uninstall != nullptr)
			custom_uninstall(*_ui, custom_user_data);

		_desc						= {};
		_input_desc					= {};
		_custom_desc				= {};
		_mode						= popup_mode_e::none;
		_list_scroll_pending_frames = 0;

		for (editor_popup_item_desc_t& item : _items)
			item = {};

		if (notify_input_submitted)
			input_submitted(input_value.c_str(), input_callback_user_data);

		if (notify_input_cancelled)
			input_cancelled(input_callback_user_data);

		if (popup_closed != nullptr)
			popup_closed(popup_closed_user_data);
	}

	editor_popup_controller_t* editor_popup_controller_t::find(ui::ui_context& ui)
	{
		for (u32 i = 0; i < s_controller_count; ++i)
		{
			if (s_controllers[i]->_ui == &ui)
				return s_controllers[i];
		}
		return nullptr;
	}

	void editor_popup_controller_t::set_visible(bool visible)
	{
		_visible				= visible;
		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_foreground, visible, false);
		tree.set_visible(_frame, visible && (_mode == popup_mode_e::items || _mode == popup_mode_e::custom), false);

		for (u32 i = 0; i < MAX_ITEMS; ++i)
		{
			const bool item_visible = visible && _mode == popup_mode_e::items && i < _desc.item_count;
			set_focusable_widget_visible(tree, _row_frames[i], item_visible, item_visible);
		}

		const bool		 list_popup_visible = visible && _mode == popup_mode_e::items;
		ui::layout_in_t& list_frame_in		= tree.in(_list_frame);
		list_frame_in.flags					= list_popup_visible ? static_cast<u16>(ui::wf_visible | ui::wf_input | ui::wf_scroll_y) : 0;

		const bool input_visible = visible && _mode == popup_mode_e::input;
		set_focusable_widget_visible(tree, _input.get_root(), input_visible, input_visible);
	}

	void editor_popup_controller_t::refresh_rows()
	{
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();
		for (u32 i = 0; i < _desc.item_count; ++i)
		{
			_ui->set_widget_text(_row_labels[i], _items[i].text);
			paint.set_text(_row_labels[i],
						   _ui->widget_text(_row_labels[i]),
						   _ui->widget_text_len(_row_labels[i]),
						   {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
			paint.def(_row_marker_labels[i]).text.color = theme.color_accent0;
			_ui->get_tree().set_visible(_row_marker_labels[i], _items[i].selected, false);
		}
	}

	vec2f_t editor_popup_controller_t::calculate_list_size(ui::ui_context& ui, u32 item_count, f32 desired_width, f32 header_height)
	{
		const editor_theme_t&	theme			 = editor_theme_t::get();
		const ui::layout_out_t& screen			 = ui.get_tree().out(ui.get_tree().get_root());
		const f32				scale			 = ui::get_valid_scale(ui.get_ui_scale());
		const f32				row_height		 = theme.item_height + theme.outline_thickness * 2.0f;
		const f32				available_width	 = math::max(0.0f, screen.clip.z / scale - theme.margin_horizontal * 2.0f);
		const f32				available_height = math::max(0.0f, screen.clip.w / scale - header_height - theme.margin_vertical * 2.0f);
		const u32				visible_rows	 = math::min(POPUP_VISIBLE_ROWS, math::max(1u, item_count));
		return {math::min(desired_width, available_width), math::min(static_cast<f32>(visible_rows) * row_height, available_height)};
	}

	void editor_popup_controller_t::refresh_layout()
	{
		ui::layout_tree_t&	  tree	   = _ui->get_tree();
		const editor_theme_t& theme	   = editor_theme_t::get();
		ui::layout_in_t&	  frame_in = tree.in(_frame);

		if (_mode == popup_mode_e::custom)
		{
			frame_in.pos_value	   = _custom_desc.pos;
			frame_in.size_mode_x   = ui::axis_mode_e::max_children;
			frame_in.size_mode_y   = ui::axis_mode_e::sum_children;
			frame_in.size_value	   = vec2f_t::zero;
			frame_in.child_margins = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};
			return;
		}

		if (_mode == popup_mode_e::input)
		{
			const f32		 width	  = math::max(_input_desc.width, theme.item_width);
			const vec2f_t	 size	  = calculate_list_size(*_ui, 1, width, 0.0f);
			ui::layout_in_t& input_in = tree.in(_input.get_root());
			input_in.pos_mode_x		  = ui::pos_mode_e::absolute_screen;
			input_in.pos_mode_y		  = ui::pos_mode_e::absolute_screen;
			input_in.pos_value		  = _input_desc.pos;
			input_in.size_mode_x	  = ui::axis_mode_e::fixed;
			input_in.size_mode_y	  = ui::axis_mode_e::fixed;
			input_in.size_value		  = {size.x, theme.item_height};
			return;
		}

		f32 width = _desc.width;

		for (u32 i = 0; i < _desc.item_count; ++i)
			width = math::max(width, theme.item_height + static_cast<f32>(_ui->widget_text_len(_row_labels[i])) * theme.text_default_px_size * 0.7f + theme.margin_horizontal * 2.0f + theme.outline_thickness * 2.0f);

		const vec2f_t size				  = calculate_list_size(*_ui, _desc.item_count, width, 0.0f);
		frame_in.pos_value				  = _desc.pos;
		frame_in.size_mode_x			  = ui::axis_mode_e::fixed;
		frame_in.size_mode_y			  = ui::axis_mode_e::sum_children;
		frame_in.size_value				  = {size.x, 0.0f};
		frame_in.child_margins			  = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};
		tree.in(_list_frame).size_value.y = size.y;
	}

	void editor_popup_controller_t::on_post_layout_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_popup_controller_t& popup = *static_cast<editor_popup_controller_t*>(user_data);

		if (!popup._visible)
			return;

		ui::layout_tree_t&	  tree		= ui.get_tree();
		const ui::widget_id_t root		= popup._mode == popup_mode_e::input ? popup._input.get_root() : popup._frame;
		const vec4f_t		  screen	= tree.out(tree.get_root()).clip;
		const vec2f_t		  size		= tree.out(root).size;
		const vec2f_t		  requested = popup._mode == popup_mode_e::input ? popup._input_desc.pos : popup._mode == popup_mode_e::custom ? popup._custom_desc.pos : popup._desc.pos;
		vec2f_t				  position	= requested;

		if (position.y + size.y > screen.y + screen.w)
			position.y -= size.y;

		position.x = math::clamp(position.x, screen.x, math::max(screen.x, screen.x + screen.z - size.x));
		position.y = math::clamp(position.y, screen.y, math::max(screen.y, screen.y + screen.w - size.y));

		if (tree.in_const(root).pos_value == position)
			return;

		tree.in(root).pos_value = position;
		tree.solve(screen, ui.get_ui_scale());
	}

	void editor_popup_controller_t::begin_list_scroll_to_selected()
	{
		_list_scroll_pending_frames = 0;
		_list_scroll_target			= 0;
		_list_scrollbar.set_scroll_y_immediate(0.0f);

		for (u32 i = 0; i < _desc.item_count; ++i)
		{
			if (_items[i].selected)
			{
				_list_scroll_target			= i;
				_list_scroll_pending_frames = 2;
				return;
			}
		}
	}

	u32 editor_popup_controller_t::find_row(ui::widget_id_t id) const
	{
		for (u32 i = 0; i < _desc.item_count; ++i)
		{
			if (_row_frames[i] == id)
				return i;
		}
		SFG_ASSERT(false);
		return 0;
	}

	void editor_popup_controller_t::activate_row(u32 row)
	{
		const u16						   value			 = _items[row].id;
		const editor_popup_item_pressed_fn pressed			 = _desc.pressed;
		void*							   pressed_user_data = _desc.user_data;
		const bool						   close_on_pressed	 = _desc.close_on_pressed;
		if (close_on_pressed)
			close_popup();
		if (pressed != nullptr)
			pressed(value, pressed_user_data);
	}

	void editor_popup_controller_t::on_row_click(ui::input_router_t&, ui::widget_id_t id, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_popup_controller_t& popup = *static_cast<editor_popup_controller_t*>(user_data);
		popup.activate_row(popup.find_row(id));
	}

	void editor_popup_controller_t::on_row_key(ui::input_router_t&, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action != ui::key_action_e::press || ev.key != static_cast<u16>(input_code::key_return))
			return;

		editor_popup_controller_t& popup = *static_cast<editor_popup_controller_t*>(user_data);
		popup.activate_row(popup.find_row(id));
	}

	void editor_popup_controller_t::on_popup_outside(ui::input_router_t&, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		editor_popup_controller_t& popup = *static_cast<editor_popup_controller_t*>(user_data);
		popup.close_popup_internal(input_close_reason_e::cancelled);
	}

	void editor_popup_controller_t::on_input_submitted(void* user_data)
	{
		static_cast<editor_popup_controller_t*>(user_data)->close_popup_internal(input_close_reason_e::submitted);
	}

	void editor_popup_controller_t::on_input_cancelled(void* user_data)
	{
		static_cast<editor_popup_controller_t*>(user_data)->close_popup_internal(input_close_reason_e::cancelled);
	}

	void editor_popup_controller_t::on_list_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_popup_controller_t& popup = *static_cast<editor_popup_controller_t*>(user_data);

		if (popup._list_scroll_pending_frames == 0)
			return;

		if (!popup._visible || popup._mode != popup_mode_e::items)
		{
			popup._list_scroll_pending_frames = 0;
			return;
		}

		if (popup._list_scroll_pending_frames > 1)
		{
			popup._list_scroll_pending_frames--;
			return;
		}

		const editor_theme_t&	 theme		= editor_theme_t::get();
		const ui::layout_tree_t& tree		= ui.get_tree();
		const ui::layout_out_t&	 list_out	= tree.out(popup._list_frame);
		const f32				 ui_scale	= ui.get_ui_scale() > 0.0f ? ui.get_ui_scale() : 1.0f;
		const f32				 viewport	= list_out.size.y / ui_scale;
		const f32				 row_height = theme.item_height + theme.outline_thickness * 2.0f;
		const f32				 row_center = (static_cast<f32>(popup._list_scroll_target) + 0.5f) * row_height;
		const f32				 target		= math::clamp(row_center - viewport * 0.5f, 0.0f, list_out.max_scroll.y);
		popup._list_scrollbar.set_scroll_y_immediate(-target);
		popup._list_scroll_pending_frames = 0;
	}

}
