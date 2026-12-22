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

#include "editor/blockout/editor_blockout_tool.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class ui_context_t;
}

namespace sfg
{
	class SFG_EDITOR_API editor_widget_blockout_rail_t final
	{
	public:
		editor_widget_blockout_rail_t()												   = default;
		~editor_widget_blockout_rail_t()											   = default;
		editor_widget_blockout_rail_t(const editor_widget_blockout_rail_t&)			   = delete;
		editor_widget_blockout_rail_t& operator=(const editor_widget_blockout_rail_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t viewport_parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_edit_world(editor_world_handle_t world);
		void sync();

	private:
		struct mode_button_data_t
		{
			editor_widget_blockout_rail_t* rail = nullptr;
			editor_blockout_tool_mode_e	   mode = editor_blockout_tool_mode_e::select_edit;
		};

		static void on_mode_toggled(bool toggled, void* user_data);

	private:
		static inline constexpr u32 MODE_COUNT = 7;

		editor_icon_button_t  _mode_buttons[MODE_COUNT]		= {};
		mode_button_data_t	  _mode_button_data[MODE_COUNT] = {};
		ui::ui_context_t*	  _ui							= nullptr;
		editor_world_handle_t _edit_world					= {};
		ui::widget_id_t		  _rail_frame					= NULL_WIDGET;
		ui::widget_id_t		  _buttons_col					= NULL_WIDGET;
		ui::widget_id_t		  _hint_host					= NULL_WIDGET;
		ui::widget_id_t		  _hint_frame					= NULL_WIDGET;
		ui::widget_id_t		  _hint_label					= NULL_WIDGET;
		u32					  _last_generation				= UINT32_MAX;
		bool				  _last_visible					= false;
	};
}
