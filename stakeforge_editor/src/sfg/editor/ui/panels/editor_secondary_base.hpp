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
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class ui_context_t;
}

namespace sfg
{
	struct window_runtime_t;
	struct vec2i16_t;

	class SFG_EDITOR_API editor_secondary_base_t final
	{
	public:
		editor_secondary_base_t()											   = default;
		~editor_secondary_base_t()											   = default;
		editor_secondary_base_t(const editor_secondary_base_t&)				   = delete;
		editor_secondary_base_t& operator=(const editor_secondary_base_t&)	   = delete;
		editor_secondary_base_t(editor_secondary_base_t&&) noexcept			   = default;
		editor_secondary_base_t& operator=(editor_secondary_base_t&&) noexcept = default;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, window_runtime_t& runtime);
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline dock_widget_t& get_dock_widget()
		{
			return _dock_widget;
		}

		inline const dock_widget_t& get_dock_widget() const
		{
			return _dock_widget;
		}

	private:
		ui::ui_context_t* _ui	= nullptr;
		ui::widget_id_t	  _root = NULL_WIDGET;
		dock_widget_t	  _dock_widget;
	};
}
