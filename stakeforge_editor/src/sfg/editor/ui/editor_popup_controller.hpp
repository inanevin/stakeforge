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
#include <sfg/core/data/string.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class input_router_t;
	class ui_context_t;
	struct key_event_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	using editor_popup_item_pressed_fn	   = void (*)(u16 id, void* user_data);
	using editor_popup_input_submitted_fn  = void (*)(const char* value, void* user_data);
	using editor_popup_closed_fn		   = void (*)(void* user_data);
	using editor_custom_popup_install_fn   = void (*)(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
	using editor_custom_popup_uninstall_fn = void (*)(ui::ui_context_t& ui, void* user_data);

	struct editor_popup_item_desc_t
	{
		const char* text	 = nullptr;
		u16			id		 = 0;
		bool		selected = false;
	};

	struct editor_popup_desc_t
	{
		const editor_popup_item_desc_t* items			 = nullptr;
		editor_popup_item_pressed_fn	pressed			 = nullptr;
		editor_popup_closed_fn			closed			 = nullptr;
		void*							user_data		 = nullptr;
		vec2f_t							pos				 = {};
		f32								width			 = 0.0f;
		u16								item_count		 = 0;
		bool							close_on_pressed = true;
	};

	struct editor_input_popup_desc_t
	{
		editor_popup_input_submitted_fn submitted	= nullptr;
		editor_popup_closed_fn			cancelled	= nullptr;
		void*							user_data	= nullptr;
		const char*						text		= nullptr;
		const char*						placeholder = nullptr;
		vec2f_t							pos			= {};
		f32								width		= 0.0f;
	};

	struct editor_custom_popup_desc_t
	{
		editor_custom_popup_install_fn	 install   = nullptr;
		editor_custom_popup_uninstall_fn uninstall = nullptr;
		void*							 user_data = nullptr;
		vec2f_t							 pos	   = {};
	};

	class SFG_EDITOR_API editor_popup_controller_t final
	{
	public:
		static constexpr u32 MAX_CONTROLLERS = 16;
		static constexpr u32 MAX_ITEMS		 = 256;

		editor_popup_controller_t()												   = default;
		~editor_popup_controller_t()											   = default;
		editor_popup_controller_t(const editor_popup_controller_t&)				   = delete;
		editor_popup_controller_t& operator=(const editor_popup_controller_t&)	   = delete;
		editor_popup_controller_t(editor_popup_controller_t&&) noexcept			   = default;
		editor_popup_controller_t& operator=(editor_popup_controller_t&&) noexcept = default;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void request_popup(const editor_popup_desc_t& desc);
		void request_input_popup(const editor_input_popup_desc_t& desc);
		void request_custom_popup(const editor_custom_popup_desc_t& desc);
		void update_popup_items(const editor_popup_item_desc_t* items, u16 item_count);
		void close_popup(bool notify_input = false);

		static vec2f_t					  calculate_list_size(ui::ui_context_t& ui, u32 item_count, f32 desired_width, f32 header_height);
		static editor_popup_controller_t* find(ui::ui_context_t& ui);

	private:
		enum class popup_mode_e : u8
		{
			none,
			items,
			input,
			custom,
		};

		enum class input_close_reason_e : u8
		{
			silent,
			submitted,
			cancelled,
		};

		void set_visible(bool visible);
		void refresh_rows();
		void refresh_layout();
		void begin_list_scroll_to_selected();
		u32	 find_row(ui::widget_id_t id) const;
		void activate_row(u32 row);
		void close_popup_internal(input_close_reason_e input_close_reason);

		static void on_row_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void on_popup_outside(ui::input_router_t& router, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_input_submitted(void* user_data);
		static void on_input_cancelled(void* user_data);
		static void on_post_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_list_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);

	private:
		ui::ui_context_t*		   _ui							 = nullptr;
		ui::widget_id_t			   _foreground					 = NULL_WIDGET;
		ui::widget_id_t			   _frame						 = NULL_WIDGET;
		ui::widget_id_t			   _row_frames[MAX_ITEMS]		 = {};
		ui::widget_id_t			   _row_inner_frames[MAX_ITEMS]	 = {};
		ui::widget_id_t			   _row_markers[MAX_ITEMS]		 = {};
		ui::widget_id_t			   _row_marker_labels[MAX_ITEMS] = {};
		ui::widget_id_t			   _row_labels[MAX_ITEMS]		 = {};
		ui::widget_id_t			   _list_frame					 = NULL_WIDGET;
		editor_popup_desc_t		   _desc						 = {};
		editor_input_popup_desc_t  _input_desc					 = {};
		editor_custom_popup_desc_t _custom_desc					 = {};
		editor_input_field_t	   _input						 = {};
		editor_scrollbar_t		   _list_scrollbar				 = {};
		editor_popup_item_desc_t   _items[MAX_ITEMS]			 = {};
		string_t				   _input_text					 = {};
		popup_mode_e			   _mode						 = popup_mode_e::none;
		u32						   _list_scroll_target			 = 0;
		u8						   _list_scroll_pending_frames	 = 0;
		bool					   _visible						 = false;
	};
}
