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

#pragma once

#include "editor/editor_exports.hpp"

#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_color_field.hpp"
#include "editor/ui/widgets/editor_widgets_common.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/runtime/resources/curve_def.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class input_router_t;
	class paint_layer_t;
	class ui_context_t;
	class vg_canvas_t;
	struct key_event_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	struct rectf_t;

	class SFG_EDITOR_API editor_widget_curve_edit_t final
	{
	public:
		editor_widget_curve_edit_t()											 = default;
		~editor_widget_curve_edit_t()											 = default;
		editor_widget_curve_edit_t(const editor_widget_curve_edit_t&)			 = delete;
		editor_widget_curve_edit_t& operator=(const editor_widget_curve_edit_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, span_t<curve_def_t> curves, const editor_widget_callbacks_t& callbacks);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_curves(span_t<curve_def_t> curves, bool reset_view = false);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		static constexpr u32 MAX_CHANNELS = 4;
		static constexpr u32 PRESET_COUNT = 5;

		struct indexed_context_t
		{
			editor_widget_curve_edit_t* edit  = nullptr;
			u32							index = 0;
		};

		struct drag_key_snapshot_t
		{
			u32 key_index = UINT32_MAX;
			f32 time	  = 0.0f;
			f32 value	  = 0.0f;
		};

		void	init_toolbar(ui::ui_context_t& ui);
		void	init_canvas(ui::ui_context_t& ui);
		void	init_gradient_bar(ui::ui_context_t& ui);
		void	init_key_card(ui::ui_context_t& ui);
		void	init_presets(ui::ui_context_t& ui);
		void	refresh_layout_for_type();
		void	refresh_channel_cards();
		void	refresh_range_buttons();
		void	sync_key_inspector();
		void	copy_primary_keys();
		void	keep_selected_key_sorted();
		void	sort_and_remap_selection();
		void	clear_selection();
		void	select_key(u32 key_index, u32 channel);
		void	select_all_keys();
		void	update_marquee_selection();
		void	add_key_at(f32 time, f32 active_channel_value, bool override_active_channel);
		void	delete_key(u32 key_index);
		void	delete_selected_keys();
		void	apply_preset(u32 preset_index);
		void	reset_curve();
		void	apply_canvas_position(const vec2f_t& position);
		void	apply_gradient_position(const vec2f_t& position);
		bool	is_key_selected(u32 key_index) const;
		u32		get_channel_count() const;
		bool	is_color_curve() const;
		f32		get_min_value() const;
		f32		get_max_value() const;
		bool	is_snap_active() const;
		vec4f_t get_channel_color(u32 channel) const;
		rectf_t get_plot_rect() const;
		rectf_t get_gradient_strip_rect() const;
		f32		value_to_screen_y(const rectf_t& plot, f32 value) const;
		f32		screen_y_to_value(const rectf_t& plot, f32 y) const;
		bool	find_key(const vec2f_t& position, f32 radius, u32& out_key, u32& out_channel) const;
		bool	find_gradient_stop(const vec2f_t& position, f32 radius, u32& out_key) const;

		static void on_channel_clicked(bool toggled, void* user_data);
		static void on_range_bipolar_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_range_unipolar_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_snap_toggled(bool toggled, void* user_data);
		static void on_reset_clicked(bool toggled, void* user_data);
		static void on_prev_key_clicked(bool toggled, void* user_data);
		static void on_next_key_clicked(bool toggled, void* user_data);
		static void on_add_key_clicked(bool toggled, void* user_data);
		static void on_delete_key_clicked(bool toggled, void* user_data);
		static void on_preset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);

		static void on_canvas_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_canvas_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_canvas_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_canvas_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_canvas_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_canvas_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_canvas_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_canvas_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);

		static void on_gradient_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_gradient_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_gradient_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_gradient_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_gradient_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);

		static void on_key_field_edit_begin(void* user_data);
		static void on_key_time_edited(void* user_data);
		static void on_key_value_edited(void* user_data);
		static void on_key_color_edited(void* user_data);
		static void on_key_alpha_edited(void* user_data);
		static void on_key_field_edit_submitted(void* user_data);

		static void draw_toolbar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_canvas(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_gradient_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_key_card(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_preset(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);

	private:
		editor_icon_button_t		  _channel_buttons[MAX_CHANNELS]  = {};
		editor_icon_button_t		  _snap_button					  = {};
		editor_icon_button_t		  _reset_button					  = {};
		editor_icon_button_t		  _prev_key_btn					  = {};
		editor_icon_button_t		  _next_key_btn					  = {};
		editor_icon_button_t		  _add_key_btn					  = {};
		editor_icon_button_t		  _delete_key_btn				  = {};
		editor_input_field_t		  _time_input					  = {};
		editor_input_field_t		  _value_inputs[MAX_CHANNELS]	  = {};
		editor_color_field_t		  _color_field					  = {};
		editor_input_field_t		  _alpha_input					  = {};
		indexed_context_t			  _channel_contexts[MAX_CHANNELS] = {};
		indexed_context_t			  _preset_contexts[PRESET_COUNT]  = {};
		vector_t<u32>				  _selected_keys				  = {};
		vector_t<u32>				  _marquee_base_selection		  = {};
		vector_t<drag_key_snapshot_t> _drag_initial_keys			  = {};
		span_t<curve_def_t>			  _curves						  = {};
		editor_widget_callbacks_t	  _callbacks					  = {};
		ui::ui_context_t*			  _ui							  = nullptr;
		vec4f_t						  _key_value_proxy				  = vec4f_t::zero;
		color_t						  _key_color_proxy				  = color_t::white;
		vec2f_t						  _hover_pos					  = vec2f_t::zero;
		vec2f_t						  _marquee_start				  = vec2f_t::zero;
		vec2f_t						  _marquee_curr					  = vec2f_t::zero;
		vec2f_t						  _drag_start_pos				  = vec2f_t::zero;
		f32							  _key_time_proxy				  = 0.0f;
		f32							  _drag_last_dt					  = 0.0f;
		f32							  _drag_last_dv					  = 0.0f;
		u32							  _selected_key					  = UINT32_MAX;
		u32							  _active_channel				  = 0;
		u32							  _hovered_key					  = UINT32_MAX;
		u32							  _hovered_channel				  = 0;
		u32							  _drag_anchor_index			  = 0;
		ui::widget_id_t				  _root							  = NULL_WIDGET;
		ui::widget_id_t				  _toolbar						  = NULL_WIDGET;
		ui::widget_id_t				  _range_group					  = NULL_WIDGET;
		ui::widget_id_t				  _range_bipolar_btn			  = NULL_WIDGET;
		ui::widget_id_t				  _range_bipolar_label			  = NULL_WIDGET;
		ui::widget_id_t				  _range_unipolar_btn			  = NULL_WIDGET;
		ui::widget_id_t				  _range_unipolar_label			  = NULL_WIDGET;
		ui::widget_id_t				  _canvas						  = NULL_WIDGET;
		ui::widget_id_t				  _gradient_bar					  = NULL_WIDGET;
		ui::widget_id_t				  _key_card						  = NULL_WIDGET;
		ui::widget_id_t				  _key_header_label				  = NULL_WIDGET;
		ui::widget_id_t				  _value_row					  = NULL_WIDGET;
		ui::widget_id_t				  _color_row					  = NULL_WIDGET;
		ui::widget_id_t				  _alpha_row					  = NULL_WIDGET;
		ui::widget_id_t				  _preset_row					  = NULL_WIDGET;
		ui::widget_id_t				  _preset_buttons[PRESET_COUNT]	  = {NULL_WIDGET, NULL_WIDGET, NULL_WIDGET, NULL_WIDGET, NULL_WIDGET};
		bool						  _dragging						  = false;
		bool						  _dragging_gradient			  = false;
		bool						  _marquee_selecting			  = false;
		bool						  _hovering_canvas				  = false;
		bool						  _snap_enabled					  = false;
		bool						  _unipolar_range				  = false;
		bool						  _syncing_key_inputs			  = false;
	};
}
