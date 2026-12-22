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

#include "editor/ui/docking/dock_widget.hpp"
#include "editor/ui/editor_action_menu_common.hpp"
#include "editor/ui/editor_main_toolbar.hpp"
#include "editor/ui/editor_modal_about.hpp"
#include "editor/ui/widgets/editor_widgets_file_menu.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/vec2i16.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class ui_context_t;
}

namespace sfg
{
	class editor_widget_project_creator_t;
	struct window_runtime_t;

	class SFG_EDITOR_API editor_primary_base_t final
	{
	public:
		editor_primary_base_t()											   = default;
		~editor_primary_base_t()										   = default;
		editor_primary_base_t(const editor_primary_base_t&)				   = delete;
		editor_primary_base_t& operator=(const editor_primary_base_t&)	   = delete;
		editor_primary_base_t(editor_primary_base_t&&) noexcept			   = default;
		editor_primary_base_t& operator=(editor_primary_base_t&&) noexcept = default;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, window_runtime_t& runtime);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_current_project_name(const char* name);
		void show_about();
		void show_project_switcher();
		bool is_window_drag_region(const vec2i16_t& pos) const;
		bool execute_panel_menu_command(u16 command);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::ui_context_t& get_ui()
		{
			return *_ui;
		}
		inline const ui::ui_context_t& get_ui() const
		{
			return *_ui;
		}
		inline dock_widget_t& get_dock_widget()
		{
			return _dock_widget;
		}
		inline const dock_widget_t& get_dock_widget() const
		{
			return _dock_widget;
		}
		inline editor_main_toolbar_t& get_main_toolbar()
		{
			return _main_toolbar;
		}
		inline const editor_main_toolbar_t& get_main_toolbar() const
		{
			return _main_toolbar;
		}

	private:
		static void on_before_open_file_menu(u32 index, void* user_data);
		static void init_project_switcher_content(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void uninit_project_switcher_content(void* user_data);
		static void on_project_switcher_selected(const char* path, void* user_data);
		static void on_project_switcher_cancel(void* user_data);
		static void on_bottom_section_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_mcp_button_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_mcp_button_hover_enter(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_mcp_button_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		void		update_mcp_status_indicator(bool force);
		void		close_project_switcher();
		void		rebuild_view_menu();

	private:
		static constexpr u32 FILE_MENU_TOP_COUNT = 6;

		vector_t<editor_action_menu_row_desc_t> _view_rows							  = {};
		vector_t<editor_action_menu_row_desc_t> _view_dropdown_rows					  = {};
		vector_t<string_t>						_view_row_labels					  = {};
		vector_t<sid_t>							_menu_panel_commands				  = {};
		editor_file_menu_item_desc_t			_file_menu_items[FILE_MENU_TOP_COUNT] = {};
		u64										_view_menu_revision					  = 0;
		ui::ui_context_t*						_ui									  = nullptr;
		ui::widget_id_t							_base								  = NULL_WIDGET;
		ui::widget_id_t							_project_label						  = NULL_WIDGET;
		ui::widget_id_t							_top_row_left						  = NULL_WIDGET;
		ui::widget_id_t							_top_row_strikes					  = NULL_WIDGET;
		ui::widget_id_t							_top_mid_file						  = NULL_WIDGET;
		ui::widget_id_t							_top_mid_util						  = NULL_WIDGET;
		ui::widget_id_t							_label_wrap							  = NULL_WIDGET;
		ui::widget_id_t							_mcp_button							  = NULL_WIDGET;
		ui::widget_id_t							_mcp_dot							  = NULL_WIDGET;
		ui::widget_id_t							_mcp_label							  = NULL_WIDGET;
		string_t								_mcp_tooltip_text					  = {};
		u64										_mcp_displayed_requests				  = UINT64_MAX;
		dock_widget_t							_dock_widget;
		editor_file_menu_t						_file_menu;
		editor_main_toolbar_t					_main_toolbar;
		editor_modal_about_t					_about				  = {};
		editor_widget_project_creator_t*		_project_switcher	  = nullptr;
		bool									_mcp_hovered		  = false;
		bool									_mcp_displayed_on	  = false;
		bool									_mcp_displayed_active = false;
	};
}
