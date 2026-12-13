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

#include "editor/ui/widgets/editor_widget_width.hpp"
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class ui_context;
}

namespace sfg
{
	enum class editor_widget_button_style_e : u8
	{
		normal,
		accent_subtle,
		accent_warm,
		primary,
	};

	struct editor_widget_button_config_t
	{
		const char*					 text				= nullptr;
		editor_widget_width_config_t width				= {};
		f32							 height				= 0.0f;
		editor_widget_button_style_e style				= editor_widget_button_style_e::normal;
		bool						 elevate_draw_order = false;
	};

	class SFG_EDITOR_API editor_widget_button_t final
	{
	public:
		editor_widget_button_t()										 = default;
		~editor_widget_button_t()										 = default;
		editor_widget_button_t(const editor_widget_button_t&)			 = delete;
		editor_widget_button_t& operator=(const editor_widget_button_t&) = delete;

		void init(ui::ui_context& ui, ui::widget_id_t parent, const editor_widget_button_config_t& config);
		void uninit();
		void set_text(const char* text, const vec4f_t& color = vec4f_t::zero);
		void set_style(editor_widget_button_style_e style);

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		editor_widget_button_config_t _config = {};
		ui::ui_context*				  _ui	  = nullptr;
		ui::widget_id_t				  _root	  = NULL_WIDGET;
		ui::widget_id_t				  _label  = NULL_WIDGET;
	};
}
