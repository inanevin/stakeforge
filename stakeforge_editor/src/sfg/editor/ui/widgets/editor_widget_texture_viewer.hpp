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

#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widget_slider.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/sprite_cook.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg
{
	namespace ui
	{
		class ui_context;
	}

	enum class editor_widget_texture_viewer_resource_e : u8
	{
		texture,
		sprite,
	};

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

		void init(ui::ui_context& ui, ui::widget_id_t parent, editor_widget_texture_viewer_resource_e resource_type = editor_widget_texture_viewer_resource_e::texture);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_texture(sid_t texture_guid);
		void clear_texture();
		void set_resource(sid_t resource_guid);
		void clear_resource();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		void			load_texture();
		void			unload_texture();
		void			rebuild_mip_dropdown();
		void			refresh_info();
		void			refresh_cook_options();
		void			refresh_texture_state();
		void			begin_cook_options_edit();
		void			submit_cook_options_edit();
		void			update_zoom_focus(const vec2f_t& pos);
		void			append_property_row(ui::widget_id_t row);
		ui::widget_id_t append_property_value_row(const char* label);
		ui::widget_id_t append_property_control_row(const char* label);
		ui::widget_id_t make_section_label(const char* text);
		ui::widget_id_t make_value_label(ui::widget_id_t parent);

		static void on_cook_options_edit_begin(void* user_data);
		static void on_cook_options_edit_submitted(void* user_data);
		static void on_texture_display_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_preview_hover(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_preview_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static u16	get_selected_mip(void* user_data);
		static void on_mip_selected(u16 value, void* user_data);

	private:
		editor_widget_reflection_t				_cook_reflection			  = {};
		texture_cook_config_t					_texture_cook_config		  = {};
		texture_cook_config_t					_previous_texture_cook_config = {};
		sprite_cook_config_t					_sprite_cook_config			  = {};
		sprite_cook_config_t					_previous_sprite_cook_config  = {};
		editor_slider_t							_zoom_slider				  = {};
		editor_dropdown_t						_mip_dropdown				  = {};
		vector_t<editor_dropdown_item_t>		_mip_dropdown_items			  = {};
		vector_t<ui::widget_id_t>				_rows						  = {};
		vector_t<ui::widget_id_t>				_dividers					  = {};
		vector_t<ui::widget_id_t>				_labels						  = {};
		string_t								_texture_size_text			  = {};
		string_t								_is_linear_text				  = {};
		string_t								_payload_format_text		  = {};
		string_t								_runtime_format_text		  = {};
		string_t								_mip_count_text				  = {};
		string_t								_mip_label_storage[16]		  = {};
		ui::ui_context*							_ui							  = nullptr;
		f32*									_zoom_field					  = nullptr;
		sid_t									_texture_guid				  = 0;
		vec2f_t									_relative_focus				  = {0.5f, 0.5f};
		vec2f_t									_zoom_offset				  = vec2f_t::zero;
		f32										_zoom_percent				  = 100.0f;
		f32										_applied_zoom				  = 1.0f;
		ui::widget_id_t							_root						  = NULL_WIDGET;
		ui::widget_id_t							_top_pane					  = NULL_WIDGET;
		ui::widget_id_t							_bottom_pane				  = NULL_WIDGET;
		ui::widget_id_t							_texture_display			  = NULL_WIDGET;
		ui::widget_id_t							_texture_size_value			  = NULL_WIDGET;
		ui::widget_id_t							_is_linear_value			  = NULL_WIDGET;
		ui::widget_id_t							_mip_dropdown_row			  = NULL_WIDGET;
		ui::widget_id_t							_payload_format_value		  = NULL_WIDGET;
		ui::widget_id_t							_runtime_format_value		  = NULL_WIDGET;
		ui::widget_id_t							_runtime_size_value			  = NULL_WIDGET;
		ui::widget_id_t							_mip_count_value			  = NULL_WIDGET;
		u16										_selected_mip				  = 0;
		u8										_loaded_mip_count			  = 0;
		editor_widget_texture_viewer_resource_e _resource_type				  = editor_widget_texture_viewer_resource_e::texture;
		bool									_texture_loaded				  = false;
		bool									_texture_failed				  = false;
		bool									_mip_dropdown_inited		  = false;
	};
}
