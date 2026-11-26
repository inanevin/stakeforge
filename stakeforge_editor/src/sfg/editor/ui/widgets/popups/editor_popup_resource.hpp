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
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include "editor/assets/editor_asset_type.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>

namespace sfg
{
	class editor_widget_thumbnail_t;

	struct editor_popup_resource_config_t
	{
		void (*pressed)(sid_t guid, void* user_data) = nullptr;
		void*				user_data				 = nullptr;
		sid_t				selected				 = NULL_SID;
		editor_asset_type_e asset_type				 = editor_asset_type_e::invalid;
		bool				allow_any_resource_type	 = false;
	};

	class SFG_EDITOR_API editor_popup_resource_t final
	{
	public:
		editor_popup_resource_t()										   = default;
		~editor_popup_resource_t()										   = default;
		editor_popup_resource_t(const editor_popup_resource_t&)			   = delete;
		editor_popup_resource_t& operator=(const editor_popup_resource_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context& ui, ui::widget_id_t parent, const editor_popup_resource_config_t& config);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void focus_search();

	private:
		struct item_t
		{
			string_t name	   = {};
			sid_t	 guid	   = NULL_SID;
			sid_t	 thumbnail = NULL_SID;
		};

		struct row_t
		{
			editor_widget_thumbnail_t* thumbnail	   = nullptr;
			sid_t					   guid			   = NULL_SID;
			ui::widget_id_t			   thumbnail_frame = NULL_WIDGET;
			ui::widget_id_t			   root			   = NULL_WIDGET;
			ui::widget_id_t			   inner		   = NULL_WIDGET;
			ui::widget_id_t			   marker		   = NULL_WIDGET;
			ui::widget_id_t			   marker_icon	   = NULL_WIDGET;
			ui::widget_id_t			   label		   = NULL_WIDGET;
		};

		void collect_items();
		void filter_items();
		void refresh_rows();
		void refresh_layout();
		void begin_scroll_to_selected();
		void activate_row(ui::widget_id_t id);

		static void on_row_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void on_search_changed(void* user_data);
		static void on_search_cancelled(void* user_data);
		static void on_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);

	private:
		editor_input_field_t		   _search_input		  = {};
		editor_scrollbar_t			   _scrollbar			  = {};
		vector_t<item_t>			   _items				  = {};
		vector_t<u32>				   _filtered_items		  = {};
		vector_t<row_t>				   _rows				  = {};
		string_t					   _search_text			  = {};
		editor_popup_resource_config_t _config				  = {};
		ui::ui_context*				   _ui					  = nullptr;
		f32							   _desired_width		  = 0.0f;
		u32							   _scroll_target		  = 0;
		ui::widget_id_t				   _root				  = NULL_WIDGET;
		ui::widget_id_t				   _label				  = NULL_WIDGET;
		ui::widget_id_t				   _list				  = NULL_WIDGET;
		u8							   _scroll_pending_frames = 0;
	};
}
