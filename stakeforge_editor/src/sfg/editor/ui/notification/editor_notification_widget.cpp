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

#include "editor/ui/notification/editor_notification_widget.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"

#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		constexpr f32 CARD_HEIGHT_MULTIPLIER		  = 2.4f;
		constexpr f32 CARD_PROGRESS_HEIGHT_MULTIPLIER = 4.2f;
		constexpr f32 CARD_ROUNDING					  = 4.0f;
		constexpr u16 CARD_ROUNDING_SEGS			  = 6u;
		constexpr f32 CARD_ACCENT_WIDTH				  = 3.0f;
		constexpr f32 ACTION_TEXT_WIDTH_FACTOR		  = 0.65f;

		vec4f_t get_severity_color(editor_notification_severity_e severity)
		{
			const editor_theme_t& theme = editor_theme_t::get();

			switch (severity)
			{
			case editor_notification_severity_e::success:
				return theme.color_accent_green;
			case editor_notification_severity_e::warning:
				return theme.color_accent_warn;
			case editor_notification_severity_e::error:
				return theme.color_accent_err;
			default:
				return theme.color_accent1;
			}
		}

		const char* get_severity_icon(editor_notification_severity_e severity)
		{
			switch (severity)
			{
			case editor_notification_severity_e::success:
				return ICON_CHECK;
			case editor_notification_severity_e::warning:
				return ICON_WARN;
			case editor_notification_severity_e::error:
				return ICON_ERROR;
			default:
				return ICON_INFO;
			}
		}

		ui::widget_id_t make_card_root(ui::ui_context_t& ui, ui::widget_id_t parent, const char* debug_name, const vec4f_t& accent_color, ui::widget_id_t& out_row, f32 height_multiplier = CARD_HEIGHT_MULTIPLIER)
		{
			const editor_theme_t& theme = editor_theme_t::get();
			ui::layout_tree_t&	  tree	= ui.get_tree();
			ui::paint_layer_t&	  paint = ui.get_paint();

			const ui::widget_id_t root = ui.allocate_widget();
			ui.set_widget_debug_name(root, debug_name);
			tree.attach(parent, root);

			ui::layout_in_t& root_in = tree.in(root);
			root_in.flags			 = ui::wf_visible | ui::wf_input;
			root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
			root_in.size_mode_y		 = ui::axis_mode_e::fixed;
			root_in.size_value		 = {1.0f, theme.item_height * height_multiplier};
			root_in.flow			 = ui::flow_e::row;
			root_in.child_spacing	 = 0.0f;
			root_in.child_margins	 = {0.0f, 0.0f, 0.0f, theme.margin_horizontal * 0.5f};
			root_in.child_clip_mode	 = ui::clip_mode_e::scissor_rect;

			ui::vg_rect_paint_t card_rect = {};
			card_rect.fill_color_a		  = theme.color_frame_light;
			card_rect.fill_color_b		  = theme.color_frame;
			card_rect.gradient			  = ui::vg_gradient_e::vertical;
			card_rect.outline_color		  = theme.color_outline_light;
			card_rect.outline_thickness	  = theme.outline_thickness;
			card_rect.rounding			  = CARD_ROUNDING;
			card_rect.rounding_segs		  = CARD_ROUNDING_SEGS;
			card_rect.aa_thickness		  = theme.aa_thickness;
			paint.set_rect(root, card_rect);

			const u32 content_draw_order = tree.draw_order(root) + 1;

			const ui::widget_id_t accent = ui.allocate_widget();
			ui.set_widget_debug_name(accent, "notification_accent");
			tree.attach(root, accent);
			tree.draw_order(accent) = content_draw_order;

			ui::layout_in_t& accent_in = tree.in(accent);
			accent_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			accent_in.pos_value.y	   = 0.5f;
			accent_in.anchor_y		   = ui::anchor_e::center;
			accent_in.size_mode_x	   = ui::axis_mode_e::fixed;
			accent_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
			accent_in.size_value	   = {CARD_ACCENT_WIDTH, 0.65f};

			ui::vg_rect_paint_t accent_rect = {};
			accent_rect.fill_color_a		= accent_color;
			accent_rect.fill_color_b		= accent_color;
			accent_rect.rounding			= 1.5f;
			accent_rect.rounding_segs		= 4;
			paint.set_rect(accent, accent_rect);

			out_row = ui.allocate_widget();
			ui.set_widget_debug_name(out_row, "notification_row");
			tree.attach(root, out_row);
			tree.draw_order(out_row) = content_draw_order;

			ui::layout_in_t& row_in = tree.in(out_row);
			row_in.size_mode_x		= ui::axis_mode_e::fill;
			row_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			row_in.size_value		= {1.0f, 1.0f};
			row_in.flow				= ui::flow_e::row;
			row_in.child_spacing	= theme.item_spacing;
			row_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

			return root;
		}

		ui::widget_id_t make_card_label(ui::ui_context_t& ui, ui::widget_id_t row, const char* debug_name, const char* text)
		{
			const editor_theme_t& theme = editor_theme_t::get();
			ui::layout_tree_t&	  tree	= ui.get_tree();
			ui::paint_layer_t&	  paint = ui.get_paint();

			const ui::widget_id_t label_clip = ui.allocate_widget();
			ui.set_widget_debug_name(label_clip, "notification_label_clip");
			tree.attach(row, label_clip);

			ui::layout_in_t& clip_in = tree.in(label_clip);
			clip_in.size_mode_x		 = ui::axis_mode_e::fill;
			clip_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
			clip_in.size_value		 = {1.0f, 1.0f};
			clip_in.child_clip_mode	 = ui::clip_mode_e::scissor_rect;

			const ui::widget_id_t label = ui.allocate_widget();
			ui.set_widget_debug_name(label, debug_name);
			tree.attach(label_clip, label);

			ui::layout_in_t& label_in = tree.in(label);
			label_in.pos_mode_x		  = ui::pos_mode_e::offset_in_parent;
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value		  = {0.0f, 0.5f};
			label_in.anchor_x		  = ui::anchor_e::start;
			label_in.anchor_y		  = ui::anchor_e::center;

			ui.set_widget_text(label, text != nullptr ? text : "");
			paint.set_text(
				label, ui.widget_text(label), ui.widget_text_len(label), {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

			return label;
		}

		void update_card_label_text(ui::ui_context_t& ui, ui::widget_id_t label, const char* text)
		{
			const editor_theme_t& theme = editor_theme_t::get();

			ui.set_widget_text(label, text != nullptr ? text : "");
			ui.get_paint().set_text(
				label, ui.widget_text(label), ui.widget_text_len(label), {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}
	}

	// -----------------------------------------------------------------------------
	// editor_notification_log_widget_t
	// -----------------------------------------------------------------------------

	editor_notification_log_widget_t::editor_notification_log_widget_t(const editor_notification_log_desc_t& desc)
	{
		_message			= desc.message != nullptr ? desc.message : "";
		_action_button_text = desc.action_button_text != nullptr ? desc.action_button_text : "View";
		_on_action			= desc.on_action;
		_action_user_data	= desc.action_user_data;
		_severity			= desc.severity;
		_show_action_button = desc.show_action_button;
		_dismiss_on_action	= desc.dismiss_on_action;
		_show_close_button	= desc.show_close_button;
	}

	void editor_notification_log_widget_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, editor_notification_handle_t handle)
	{
		_ui		= &ui;
		_handle = handle;

		const editor_theme_t& theme			 = editor_theme_t::get();
		ui::layout_tree_t&	  tree			 = ui.get_tree();
		const vec4f_t		  severity_color = get_severity_color(_severity);
		ui::widget_id_t		  row			 = NULL_WIDGET;

		_root = make_card_root(ui, parent, "notification_log_card", severity_color, row);

		const ui::widget_id_t icon_wrapper = ui.allocate_widget();
		ui.set_widget_debug_name(icon_wrapper, "notification_log_icon_wrapper");
		tree.attach(row, icon_wrapper);

		ui::layout_in_t& icon_wrapper_in = tree.in(icon_wrapper);
		icon_wrapper_in.size_mode_x		 = ui::axis_mode_e::fixed;
		icon_wrapper_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		icon_wrapper_in.size_value		 = {theme.item_height, 1.0f};

		editor_icon_widgets_t::add_icon(ui, icon_wrapper, get_severity_icon(_severity), theme.icon_default_px_size * 1.15f, severity_color);

		_label = make_card_label(ui, row, "notification_log_label", _message.c_str());

		if (_show_action_button)
		{
			const f32 button_width = math::max(theme.item_height * 2.5f, static_cast<f32>(_action_button_text.size()) * theme.text_default_px_size * ACTION_TEXT_WIDTH_FACTOR + theme.margin_horizontal * 2.0f);

			_action_button.init(ui, row, {.text = _action_button_text.c_str(), .width = {.mode = editor_widget_width_e::fixed, .value = button_width}});
			_action_button_initialized = true;

			ui::layout_in_t& btn_in = tree.in(_action_button.get_root());
			btn_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			btn_in.pos_value.y		= 0.5f;
			btn_in.anchor_y			= ui::anchor_e::center;

			ui::listener_bundle_t action_listener = {};
			action_listener.user_data			  = this;
			action_listener.on_click			  = on_action_click;
			ui.get_input().set_listener(_action_button.get_root(), action_listener);
		}

		if (_show_close_button)
		{
			_close_button = editor_icon_widgets_t::add_naked_icon_button(ui, row, ICON_CROSS, theme.icon_default_px_size, theme.color_text2, theme.color_text0, theme.color_text1, theme.color_text_disabled);

			ui::listener_bundle_t close_listener = {};
			close_listener.user_data			 = this;
			close_listener.on_click				 = on_close_click;
			ui.get_input().set_listener(_close_button, close_listener);
		}
	}

	void editor_notification_log_widget_t::uninit()
	{
		if (_ui == nullptr || _root == NULL_WIDGET)
			return;

		if (_action_button_initialized)
		{
			_action_button.uninit();
			_action_button_initialized = false;
		}

		_ui->deallocate_widget(_root);
		_ui			  = nullptr;
		_handle		  = {};
		_root		  = NULL_WIDGET;
		_label		  = NULL_WIDGET;
		_close_button = NULL_WIDGET;
	}

	ui::widget_id_t editor_notification_log_widget_t::get_root() const
	{
		return _root;
	}

	void editor_notification_log_widget_t::set_message(const char* message)
	{
		_message = message != nullptr ? message : "";

		if (_ui != nullptr && _label != NULL_WIDGET)
			update_card_label_text(*_ui, _label, _message.c_str());
	}

	void editor_notification_log_widget_t::on_action_click(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_notification_log_widget_t&	self			  = *static_cast<editor_notification_log_widget_t*>(user_data);
		const editor_notification_action_fn action_cb		  = self._on_action;
		void*								action_ud		  = self._action_user_data;
		const editor_notification_handle_t	handle			  = self._handle;
		const bool							dismiss_on_action = self._dismiss_on_action;

		if (action_cb != nullptr)
			action_cb(handle, action_ud);

		if (dismiss_on_action)
			editor_notification_controller_t::get().dismiss_notification(handle);
	}

	void editor_notification_log_widget_t::on_close_click(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const editor_notification_log_widget_t& self = *static_cast<editor_notification_log_widget_t*>(user_data);
		editor_notification_controller_t::get().dismiss_notification(self._handle);
	}

	// -----------------------------------------------------------------------------
	// editor_notification_work_widget_t
	// -----------------------------------------------------------------------------

	editor_notification_work_widget_t::editor_notification_work_widget_t(const editor_notification_work_desc_t& desc)
	{
		_title			   = desc.title != nullptr ? desc.title : "";
		_subtitle		   = desc.subtitle != nullptr ? desc.subtitle : "";
		_spinner_outer	   = desc.spinner_outer;
		_spinner_inner	   = desc.spinner_inner;
		_progress		   = math::clamp(desc.progress, 0.0f, 1.0f);
		_show_progress_bar = desc.show_progress_bar;
		_show_close_button = desc.show_close_button;
	}

	void editor_notification_work_widget_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, editor_notification_handle_t handle)
	{
		_ui		= &ui;
		_handle = handle;

		const editor_theme_t& theme = editor_theme_t::get();
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::widget_id_t		  row	= NULL_WIDGET;

		const vec4f_t outer_color = _spinner_outer.w > 0.0f ? _spinner_outer : theme.color_accent1;
		const vec4f_t inner_color = _spinner_inner.w > 0.0f ? _spinner_inner : theme.color_accent0;
		const f32	  height_mult = _show_progress_bar ? CARD_PROGRESS_HEIGHT_MULTIPLIER : CARD_HEIGHT_MULTIPLIER;

		_root = make_card_root(ui, parent, "notification_work_card", outer_color, row, height_mult);

		ui::widget_id_t header_row = row;

		if (_show_progress_bar)
		{
			ui::layout_in_t& row_in = tree.in(row);
			row_in.flow				= ui::flow_e::column;
			row_in.child_spacing	= theme.item_spacing;

			header_row = ui.allocate_widget();
			ui.set_widget_debug_name(header_row, "notification_work_header_row");
			tree.attach(row, header_row);

			ui::layout_in_t& header_in = tree.in(header_row);
			header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
			header_in.size_mode_y	   = ui::axis_mode_e::fixed;
			header_in.size_value	   = {1.0f, theme.item_height};
			header_in.flow			   = ui::flow_e::row;
			header_in.child_spacing	   = theme.item_spacing;
		}

		const ui::widget_id_t spinner_wrapper = ui.allocate_widget();
		ui.set_widget_debug_name(spinner_wrapper, "notification_work_spinner_wrapper");
		tree.attach(header_row, spinner_wrapper);

		ui::layout_in_t& spinner_wrapper_in = tree.in(spinner_wrapper);
		spinner_wrapper_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		spinner_wrapper_in.pos_value.y		= 0.5f;
		spinner_wrapper_in.anchor_y			= ui::anchor_e::center;
		spinner_wrapper_in.size_mode_x		= ui::axis_mode_e::fixed;
		spinner_wrapper_in.size_mode_y		= ui::axis_mode_e::fixed;
		spinner_wrapper_in.size_value		= {theme.item_height, theme.item_height};

		_spinner.init(ui, spinner_wrapper, {.outer_color = outer_color, .inner_color = inner_color});
		_spinner_initialized = true;

		_label = make_card_label(ui, header_row, "notification_work_label", _title.c_str());

		if (_show_close_button)
		{
			_close_button = editor_icon_widgets_t::add_naked_icon_button(ui, header_row, ICON_CROSS, theme.icon_default_px_size, theme.color_text2, theme.color_text0, theme.color_text1, theme.color_text_disabled);

			ui::listener_bundle_t close_listener = {};
			close_listener.user_data			 = this;
			close_listener.on_click				 = on_close_click;
			ui.get_input().set_listener(_close_button, close_listener);
		}

		if (_show_progress_bar)
		{
			const editor_widget_progress_bar_config_t progress_config = {
				.progress_text	 = _subtitle.c_str(),
				.progress_amount = _progress,
				.frame_height	 = theme.item_height * 0.85f,
			};
			_progress_bar.init(ui, row, progress_config);
			_progress_bar_initialized = true;
		}
	}

	void editor_notification_work_widget_t::uninit()
	{
		if (_ui == nullptr || _root == NULL_WIDGET)
			return;

		if (_progress_bar_initialized)
		{
			_progress_bar.uninit();
			_progress_bar_initialized = false;
		}

		if (_spinner_initialized)
		{
			_spinner.uninit();
			_spinner_initialized = false;
		}

		_ui->deallocate_widget(_root);
		_ui			  = nullptr;
		_handle		  = {};
		_root		  = NULL_WIDGET;
		_label		  = NULL_WIDGET;
		_close_button = NULL_WIDGET;
	}

	ui::widget_id_t editor_notification_work_widget_t::get_root() const
	{
		return _root;
	}

	void editor_notification_work_widget_t::set_title(const char* title)
	{
		_title = title != nullptr ? title : "";

		if (_ui != nullptr && _label != NULL_WIDGET)
			update_card_label_text(*_ui, _label, _title.c_str());
	}

	void editor_notification_work_widget_t::set_subtitle(const char* subtitle)
	{
		_subtitle = subtitle != nullptr ? subtitle : "";

		if (_progress_bar_initialized)
			_progress_bar.update_progress_text(_subtitle.c_str());
	}

	void editor_notification_work_widget_t::set_progress(f32 progress)
	{
		_progress = math::clamp(progress, 0.0f, 1.0f);

		if (_progress_bar_initialized)
			_progress_bar.update_progress(_progress);
	}

	void editor_notification_work_widget_t::on_close_click(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const editor_notification_work_widget_t& self = *static_cast<editor_notification_work_widget_t*>(user_data);
		editor_notification_controller_t::get().dismiss_notification(self._handle);
	}
}
