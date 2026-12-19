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
#include "editor/ui/widgets/editor_widgets_common.hpp"
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/directional_shadow_settings.hpp>

namespace sfg::ui
{
	class ui_context_t;
}

namespace sfg
{
	class editor_input_field_t;
	class editor_checkbox_t;
	class editor_dropdown_t;
	class editor_widget_fold_label_t;
	class editor_widget_cascade_preview_t;
	struct editor_widget_reflection_field_context_t;

	class SFG_EDITOR_API editor_widget_directional_shadows_t final
	{
	public:
		editor_widget_directional_shadows_t()													   = default;
		~editor_widget_directional_shadows_t()													   = default;
		editor_widget_directional_shadows_t(const editor_widget_directional_shadows_t&)			   = delete;
		editor_widget_directional_shadows_t& operator=(const editor_widget_directional_shadows_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_reflection_field_context_t& context);
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		ui::widget_id_t get_root() const
		{
			return _root;
		}

		editor_widget_fold_label_t* get_fold() const
		{
			return _fold;
		}

	private:
		void		refresh_visibility();
		static void on_edit_begin(void* user_data);
		static void on_edited(void* user_data);
		static void on_edit_submitted(void* user_data);

	private:
		editor_widget_callbacks_t				 _callbacks												  = {};
		vector_t<directional_shadow_settings_t*> _settings												  = {};
		editor_input_field_t*					 _inputs[directional_shadow_settings_t::MAX_CASCADES + 3] = {};
		ui::ui_context_t*						 _ui													  = nullptr;
		editor_widget_fold_label_t*				 _fold													  = nullptr;
		editor_checkbox_t*						 _distribution											  = nullptr;
		editor_dropdown_t*						 _filter												  = nullptr;
		editor_widget_cascade_preview_t*		 _preview												  = nullptr;
		ui::widget_id_t							 _rows[directional_shadow_settings_t::MAX_CASCADES + 3]	  = {};
		ui::widget_id_t							 _labels[directional_shadow_settings_t::MAX_CASCADES + 3] = {};
		ui::widget_id_t							 _filter_label											  = NULL_WIDGET;
		ui::widget_id_t							 _distribution_label									  = NULL_WIDGET;
		ui::widget_id_t							 _root													  = NULL_WIDGET;
	};
}
