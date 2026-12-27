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

#include "editor/ui/widgets/editor_widget_curve_edit.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/curve_def.hpp>

namespace sfg
{
	class SFG_EDITOR_API editor_widget_curve_editor_t final
	{
	public:
		editor_widget_curve_editor_t()												 = default;
		~editor_widget_curve_editor_t()												 = default;
		editor_widget_curve_editor_t(const editor_widget_curve_editor_t&)			 = delete;
		editor_widget_curve_editor_t& operator=(const editor_widget_curve_editor_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_curves(span_t<const sid_t> curves);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		void init_properties(ui::ui_context_t& ui);
		void refresh_properties();
		void refresh_mode_buttons();
		void refresh_fold_badge();
		void apply_interpolation(curve_interpolation_e interpolation);
		void begin_curve_edit();
		void submit_curve_edit();
		void clear_curve_edit();

		static u16	get_selected_type(void* user_data);
		static void on_type_selected(u16 value, void* user_data);
		static void on_mode_linear_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_mode_step_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_granularity_edit_begin(void* user_data);
		static void on_granularity_edited(void* user_data);
		static void on_granularity_submitted(void* user_data);
		static void on_curve_edit_begin(void* user_data);
		static void on_curve_edited(void* user_data);
		static void on_curve_edit_submitted(void* user_data);

	private:
		editor_widget_fold_t	   _fold				   = {};
		editor_dropdown_t		   _type_dropdown		   = {};
		editor_input_field_t	   _granularity_input	   = {};
		editor_widget_curve_edit_t _curve_edit			   = {};
		vector_t<curve_def_t>	   _curves				   = {};
		vector_t<sid_t>			   _curve_ids			   = {};
		vector_t<curve_def_t>	   _edit_previous_curves   = {};
		vector_t<sid_t>			   _edit_curve_ids		   = {};
		ui::ui_context_t*		   _ui					   = nullptr;
		u32						   _granularity_proxy	   = 256;
		ui::widget_id_t			   _root				   = NULL_WIDGET;
		ui::widget_id_t			   _props_container		   = NULL_WIDGET;
		ui::widget_id_t			   _mode_linear_btn		   = NULL_WIDGET;
		ui::widget_id_t			   _mode_linear_label	   = NULL_WIDGET;
		ui::widget_id_t			   _mode_step_btn		   = NULL_WIDGET;
		ui::widget_id_t			   _mode_step_label		   = NULL_WIDGET;
		bool					   _curve_edit_initialized = false;
		bool					   _edit_active			   = false;
		bool					   _syncing_properties	   = false;
	};
}
