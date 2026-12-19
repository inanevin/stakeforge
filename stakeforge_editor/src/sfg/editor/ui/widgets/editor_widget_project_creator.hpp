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
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg
{
	namespace ui
	{
		struct input_router_t;
		class paint_layer_t;
		class vg_canvas_t;
		enum class mouse_button_e : u8;
	}

	using editor_widget_project_selected_fn = void (*)(const char* path, void* user_data);
	using editor_widget_project_cancel_fn	= void (*)(void* user_data);

	struct editor_widget_project_creator_config_t
	{
		editor_widget_project_selected_fn on_project_selected = nullptr;
		editor_widget_project_cancel_fn	  on_cancel			  = nullptr;
		void*							  user_data			  = nullptr;
		vec2f_t							  fixed_size		  = vec2f_t::zero;
	};

	struct editor_starter_asset_pack_t
	{
		const char* id			= nullptr;
		const char* name		= nullptr;
		const char* description = nullptr;
		const char* icon		= nullptr;
	};

	class SFG_EDITOR_API editor_widget_project_creator_t final
	{
	public:
		static constexpr u32 STARTER_PACK_COUNT = 4;

		editor_widget_project_creator_t()												   = default;
		~editor_widget_project_creator_t()												   = default;
		editor_widget_project_creator_t(const editor_widget_project_creator_t&)			   = delete;
		editor_widget_project_creator_t& operator=(const editor_widget_project_creator_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_project_creator_config_t& config);
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		enum class view_mode_e : u8
		{
			recent_projects,
			create_project,
		};

		struct recent_row_t
		{
			editor_widget_project_creator_t* owner		   = nullptr;
			editor_icon_button_t*			 reveal_button = nullptr;
			editor_icon_button_t*			 remove_button = nullptr;
			string_t						 path		   = {};
			ui::widget_id_t					 root		   = NULL_WIDGET;
			ui::widget_id_t					 badge		   = NULL_WIDGET;
			ui::widget_id_t					 badge_label   = NULL_WIDGET;
			ui::widget_id_t					 path_label	   = NULL_WIDGET;
			bool							 exists		   = false;
			bool							 is_alt		   = false;
		};

		struct pack_card_t
		{
			editor_widget_project_creator_t* owner		 = nullptr;
			ui::widget_id_t					 root		 = NULL_WIDGET;
			ui::widget_id_t					 icon_box	 = NULL_WIDGET;
			ui::widget_id_t					 icon_label	 = NULL_WIDGET;
			ui::widget_id_t					 check_box	 = NULL_WIDGET;
			ui::widget_id_t					 check_label = NULL_WIDGET;
			u32								 pack_index	 = 0;
		};

		void set_view_mode(view_mode_e mode);
		void clear_recent_rows();
		void refresh_recent_list();
		void refresh_recent_selection();
		void refresh_create_preview();
		void refresh_pack_card(u32 index);
		void init_default_create_directory();
		void show_recent_error(const char* text);
		void show_create_error(const char* text);
		void clear_create_error();
		void notify_project_selected(const char* path);
		void try_load_path(const char* path);
		void try_create();

		static void on_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_open_existing_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_new_project_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_back_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_cancel_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_open_selected_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_create_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_browse_directory_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_search_changed(void* user_data);
		static void on_create_field_changed(void* user_data);
		static void on_recent_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_recent_row_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_recent_reveal_pressed(bool toggled, void* user_data);
		static void on_recent_remove_pressed(bool toggled, void* user_data);
		static void on_pack_card_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void draw_header_strikes(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_footer_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_output_strip(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);

	private:
		editor_widget_project_creator_config_t _creator_config					  = {};
		editor_widget_button_t				   _open_existing_button			  = {};
		editor_widget_button_t				   _new_project_button				  = {};
		editor_widget_button_t				   _back_button						  = {};
		editor_widget_button_t				   _cancel_recent_button			  = {};
		editor_widget_button_t				   _open_selected_button			  = {};
		editor_widget_button_t				   _cancel_create_button			  = {};
		editor_widget_button_t				   _create_button					  = {};
		editor_input_field_t				   _search_input					  = {};
		editor_input_field_t				   _name_input						  = {};
		editor_input_field_t				   _directory_input					  = {};
		editor_checkbox_t					   _subfolder_checkbox				  = {};
		editor_widget_fold_t				   _setup_fold						  = {};
		editor_widget_fold_t				   _packs_fold						  = {};
		editor_scrollbar_t					   _recent_scrollbar				  = {};
		editor_scrollbar_t					   _create_scrollbar				  = {};
		vector_t<recent_row_t>				   _recent_rows						  = {};
		pack_card_t							   _pack_cards[STARTER_PACK_COUNT]	  = {};
		string_t							   _search_text						  = {};
		string_t							   _project_name					  = {};
		string_t							   _project_directory				  = {};
		string_t							   _selected_recent_path			  = {};
		ui::ui_context_t*					   _ui								  = nullptr;
		ui::widget_id_t						   _root							  = NULL_WIDGET;
		ui::widget_id_t						   _inner_root						  = NULL_WIDGET;
		ui::widget_id_t						   _header_bar						  = NULL_WIDGET;
		ui::widget_id_t						   _recent_view						  = NULL_WIDGET;
		ui::widget_id_t						   _recent_scroll_area				  = NULL_WIDGET;
		ui::widget_id_t						   _recent_list						  = NULL_WIDGET;
		ui::widget_id_t						   _recent_empty_label				  = NULL_WIDGET;
		ui::widget_id_t						   _recent_footer					  = NULL_WIDGET;
		ui::widget_id_t						   _recent_footer_label				  = NULL_WIDGET;
		ui::widget_id_t						   _create_view						  = NULL_WIDGET;
		ui::widget_id_t						   _create_scroll_area				  = NULL_WIDGET;
		ui::widget_id_t						   _create_content					  = NULL_WIDGET;
		ui::widget_id_t						   _browse_directory_button			  = NULL_WIDGET;
		ui::widget_id_t						   _output_strip					  = NULL_WIDGET;
		ui::widget_id_t						   _output_path_label				  = NULL_WIDGET;
		ui::widget_id_t						   _create_footer					  = NULL_WIDGET;
		ui::widget_id_t						   _create_error_label				  = NULL_WIDGET;
		view_mode_e							   _view_mode						  = view_mode_e::recent_projects;
		bool								   _pack_selected[STARTER_PACK_COUNT] = {};
		u8									   _create_subfolder				  = 1;
		bool								   _recent_refresh_pending			  = false;
	};
}
