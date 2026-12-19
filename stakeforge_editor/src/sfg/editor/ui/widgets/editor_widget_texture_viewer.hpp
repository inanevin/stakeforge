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

#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widget_slider.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg
{
	namespace ui
	{
		class ui_context_t;
	}

	class SFG_EDITOR_API editor_widget_texture_viewer_t final
	{
	public:
		editor_widget_texture_viewer_t()												 = default;
		~editor_widget_texture_viewer_t()												 = default;
		editor_widget_texture_viewer_t(const editor_widget_texture_viewer_t&)			 = delete;
		editor_widget_texture_viewer_t& operator=(const editor_widget_texture_viewer_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_textures(span_t<const sid_t> textures);
		void clear_textures();
		void refresh_preview();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		struct channel_button_context_t
		{
			editor_widget_texture_viewer_t* viewer		= nullptr;
			u8								channel_bit = 0;
		};

		void			load_texture();
		void			unload_texture();
		void			rebuild_mip_dropdown();
		void			refresh_info();
		void			refresh_cook_options();
		void			refresh_texture_state();
		void			begin_cook_options_edit();
		void			submit_cook_options_edit();
		void			clear_edit();
		void			update_zoom_focus(const vec2f_t& pos);
		ui::widget_id_t append_property_value_row(const char* label);
		ui::widget_id_t append_property_control_row(const char* label);

		static void on_cook_options_edit_begin(void* user_data);
		static void on_cook_options_edit_submitted(void* user_data);
		static void on_texture_display_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_preview_hover(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_preview_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void on_channel_toggled(bool toggled, void* user_data);
		static u16	get_selected_mip(void* user_data);
		static void on_mip_selected(u16 value, void* user_data);

	private:
		editor_widget_fold_t							_texture_fold				= {};
		editor_widget_fold_t							_cook_fold					= {};
		editor_widget_reflection_t						_cook_reflection			= {};
		editor_slider_t									_zoom_slider				= {};
		editor_dropdown_t								_mip_dropdown				= {};
		editor_icon_button_t							_channel_buttons[4]			= {};
		channel_button_context_t						_channel_button_contexts[4] = {};
		vector_t<texture_cook_config_t>					_configs					= {};
		vector_t<texture_cook_config_t>					_edit_previous_configs		= {};
		vector_t<sid_t>									_texture_ids				= {};
		vector_t<sid_t>									_edit_ids					= {};
		vector_t<editor_widget_reflection_fold_state_t> _field_states				= {};
		vector_t<editor_dropdown_item_t>				_mip_dropdown_items			= {};
		string_t										_texture_size_text			= {};
		string_t										_is_linear_text				= {};
		string_t										_payload_format_text		= {};
		string_t										_runtime_format_text		= {};
		string_t										_mip_count_text				= {};
		string_t										_mip_label_storage[16]		= {};
		ui::ui_context_t*								_ui							= nullptr;
		f32*											_zoom_field					= nullptr;
		sid_t											_preview_guid				= NULL_SID;
		vec2f_t											_relative_focus				= {0.5f, 0.5f};
		vec2f_t											_zoom_offset				= vec2f_t::zero;
		f32												_zoom_percent				= 100.0f;
		f32												_applied_zoom				= 1.0f;
		ui::widget_id_t									_root						= NULL_WIDGET;
		ui::widget_id_t									_channel_row				= NULL_WIDGET;
		ui::widget_id_t									_bottom_pane				= NULL_WIDGET;
		ui::widget_id_t									_texture_display			= NULL_WIDGET;
		ui::widget_id_t									_texture_size_value			= NULL_WIDGET;
		ui::widget_id_t									_is_linear_value			= NULL_WIDGET;
		ui::widget_id_t									_mip_dropdown_row			= NULL_WIDGET;
		ui::widget_id_t									_payload_format_value		= NULL_WIDGET;
		ui::widget_id_t									_runtime_format_value		= NULL_WIDGET;
		ui::widget_id_t									_runtime_size_value			= NULL_WIDGET;
		ui::widget_id_t									_mip_count_value			= NULL_WIDGET;
		u16												_selected_mip				= 0;
		u8												_loaded_mip_count			= 0;
		bool											_texture_loaded				= false;
		bool											_texture_failed				= false;
		bool											_mip_dropdown_inited		= false;
		bool											_block_edits				= false;
		bool											_edit_active				= false;
	};
}
