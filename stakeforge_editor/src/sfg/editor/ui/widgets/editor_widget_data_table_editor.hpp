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

#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>

namespace sfg
{
	class editor_checkbox_t;
	class editor_color_field_t;
	class editor_icon_button_t;
	class editor_vec2_field_t;
	class editor_vec4_field_t;
	class editor_widget_reference_t;

	class SFG_EDITOR_API editor_widget_data_table_editor_t final
	{
	public:
		editor_widget_data_table_editor_t()													   = default;
		~editor_widget_data_table_editor_t()												   = default;
		editor_widget_data_table_editor_t(const editor_widget_data_table_editor_t&)			   = delete;
		editor_widget_data_table_editor_t& operator=(const editor_widget_data_table_editor_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_data_table(sid_t data_table_id);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		struct row_widgets_t
		{
			editor_widget_data_table_editor_t* owner		  = nullptr;
			editor_input_field_t*			   key_input	  = nullptr;
			editor_dropdown_t*				   type_dropdown  = nullptr;
			editor_icon_button_t*			   remove_button  = nullptr;
			editor_input_field_t*			   value_input	  = nullptr;
			editor_checkbox_t*				   value_checkbox = nullptr;
			editor_color_field_t*			   value_color	  = nullptr;
			editor_vec2_field_t*			   value_vec2	  = nullptr;
			editor_vec4_field_t*			   value_vec4	  = nullptr;
			editor_widget_reference_t*		   value_resource = nullptr;
			ui::widget_id_t					   root			  = NULL_WIDGET;
			size_t							   entry_index	  = 0;
		};

		void init_table_header(ui::ui_context_t& ui, ui::widget_id_t parent);
		void refresh_display();
		void rebuild_rows();
		void clear_rows();
		void refresh_validation_notice();
		void sync_resource_types();
		void begin_edit();
		void submit_edit();
		void clear_edit();
		void add_entry();
		void clear_all();
		void remove_entry(size_t entry_index);
		void change_entry_type(size_t entry_index, data_table_value_type_e new_type);
		bool matches_filter(const data_table_entry_def_t& entry) const;

		static void on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_search_edited(void* user_data);
		static void on_type_filter_selected(u16 value, void* user_data);
		static u16	on_type_filter_get_selected(void* user_data);
		static void on_add_button_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_clear_button_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_entry_edit_begin(void* user_data);
		static void on_entry_edited(void* user_data);
		static void on_entry_edit_submitted(void* user_data);
		static void on_row_type_selected(u16 value, void* user_data);
		static u16	on_row_type_get_selected(void* user_data);
		static void on_row_remove_clicked(bool toggled, void* user_data);

	private:
		data_table_def_t		 _data_table		   = {};
		data_table_def_t		 _edit_previous		   = {};
		string_t				 _search_text		   = {};
		vector_t<row_widgets_t*> _rows				   = {};
		editor_widget_fold_t	 _fold				   = {};
		editor_input_field_t	 _search_input		   = {};
		editor_dropdown_t		 _type_filter_dropdown = {};
		editor_widget_button_t	 _add_button		   = {};
		editor_widget_button_t	 _clear_button		   = {};
		editor_notice_box_t		 _notice_box		   = {};
		ui::ui_context_t*		 _ui				   = nullptr;
		sid_t					 _data_table_id		   = NULL_SID;
		ui::widget_id_t			 _root				   = NULL_WIDGET;
		ui::widget_id_t			 _toolbar_row		   = NULL_WIDGET;
		ui::widget_id_t			 _table_header_row	   = NULL_WIDGET;
		ui::widget_id_t			 _entries_container	   = NULL_WIDGET;
		ui::widget_id_t			 _actions_row		   = NULL_WIDGET;
		data_table_value_type_e	 _type_filter		   = data_table_value_type_e::invalid;
		bool					 _edit_active		   = false;
		bool					 _rows_dirty		   = false;
	};
}
