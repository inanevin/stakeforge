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
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/directional_shadow_settings.hpp>

namespace sfg::ui
{
	class ui_context_t;
}

namespace sfg
{
	class SFG_EDITOR_API editor_widget_cascade_preview_t final
	{
	public:
		editor_widget_cascade_preview_t()												   = default;
		~editor_widget_cascade_preview_t()												   = default;
		editor_widget_cascade_preview_t(const editor_widget_cascade_preview_t&)			   = delete;
		editor_widget_cascade_preview_t& operator=(const editor_widget_cascade_preview_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, span_t<directional_shadow_settings_t*> settings, editor_world_handle_t world, f32 indentation);
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		struct segment_t
		{
			char			tooltip[128] = {};
			ui::widget_id_t widget		 = NULL_WIDGET;
		};

		void		refresh();
		void		show_message(const char* text);
		static void on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);

	private:
		vector_t<directional_shadow_settings_t*> _settings														= {};
		ui::ui_context_t*						 _ui															= nullptr;
		segment_t								 _segments[directional_shadow_settings_t::MAX_CASCADES]			= {};
		f32										 _split_depths[directional_shadow_settings_t::MAX_CASCADES + 1] = {};
		editor_world_handle_t					 _world															= {};
		ui::widget_id_t							 _root															= NULL_WIDGET;
		ui::widget_id_t							 _bar															= NULL_WIDGET;
		ui::widget_id_t							 _label															= NULL_WIDGET;
		u8										 _cascade_count													= 0;
	};
}
