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

#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/world/editor_world_handle.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/memory/pool_handle.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg::ui
{
	class input_router_t;
	enum class mouse_button_e : u8;
	class ui_context_t;
}

namespace sfg
{
	class editor_command_system_t;
	class editor_icon_button_t;
	class editor_popup_color_wheel_t;
	class world_t;
	class ecs_component_table_t;
	struct editor_command_listener_tag_t;
	struct editor_command_t;
	enum class editor_primitive_type_e : u8;

	enum class editor_outliner_item_type_e : u8
	{
		entity,
		folder,
	};

	struct editor_outliner_item_t
	{
		const char*					 name				  = nullptr;
		const char*					 type_icon			  = nullptr;
		entity_id_t					 entity				  = NULL_ENTITY_ID;
		entity_guid_t				 entity_guid		  = NULL_ENTITY_GUID;
		editor_world_folder_handle_t folder_handle		  = {};
		color_t						 color				  = {};
		u16							 depth				  = 0;
		editor_outliner_item_type_e	 type				  = editor_outliner_item_type_e::entity;
		bool						 has_children		  = false;
		bool						 disabled			  = false;
		bool						 locked				  = false;
		bool						 has_prefab_reference = false;
		bool						 mutation_allowed	  = true;
	};

	struct editor_outliner_row_t
	{
		ui::widget_id_t				 root			= NULL_WIDGET;
		ui::widget_id_t				 fold_icon		= NULL_WIDGET;
		ui::widget_id_t				 fold_icon_text = NULL_WIDGET;
		ui::widget_id_t				 type_icon		= NULL_WIDGET;
		ui::widget_id_t				 type_icon_text = NULL_WIDGET;
		ui::widget_id_t				 label			= NULL_WIDGET;
		ui::widget_id_t				 actions		= NULL_WIDGET;
		editor_icon_button_t*		 lock_button	= nullptr;
		editor_icon_button_t*		 disable_button = nullptr;
		color_t						 color			= {};
		entity_id_t					 entity			= NULL_ENTITY_ID;
		editor_world_folder_handle_t folder_handle	= {};
		u16							 depth			= 0;
		editor_outliner_item_type_e	 type			= editor_outliner_item_type_e::entity;
		bool						 has_children	= false;
		bool						 disabled		= false;
		bool						 locked			= false;
		bool						 is_alt			= false;
	};

	class SFG_EDITOR_API editor_widget_outliner_t final
	{
	public:
		editor_widget_outliner_t()											 = default;
		~editor_widget_outliner_t()											 = default;
		editor_widget_outliner_t(const editor_widget_outliner_t&)			 = delete;
		editor_widget_outliner_t& operator=(const editor_widget_outliner_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void refresh_entities();
		void refresh_entity_name(entity_id_t entity);
		void set_edit_world(editor_world_handle_t world);
		void show_entity(entity_guid_t guid);

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		struct outliner_component_tables_t
		{
			const ecs_component_table_t* hierarchy = nullptr;
			const ecs_component_table_t* name	   = nullptr;
			const ecs_component_table_t* disabled  = nullptr;
			const ecs_component_table_t* prefab	   = nullptr;
		};

		void				   collect_entities(const world_t& world, const editor_world_edit_context_t& context);
		void				   append_folder_items(const world_t& world, const editor_world_edit_context_t& context, const outliner_component_tables_t& tables, editor_world_folder_handle_t handle, u16 depth);
		void				   append_entity_items(const world_t& world, const editor_world_edit_context_t& context, const outliner_component_tables_t& tables, entity_id_t id, u16 depth);
		editor_outliner_row_t& get_or_create_outliner_row(size_t index);
		void				   update_outliner_row(editor_outliner_row_t& row, const editor_outliner_item_t& item, bool is_folded);
		void				   update_outliner_row_background(const editor_outliner_row_t& row);
		void				   set_outliner_row_visible(const editor_outliner_row_t& row, bool visible);
		void				   refresh_footer();
		void				   set_focus_state(bool focused);
		void				   select_row(editor_outliner_item_type_e type, entity_id_t entity, editor_world_folder_handle_t folder, bool range_select, bool incremental_select);
		void				   clear_selection();
		void				   select_all_visible_items();
		void				   append_selected_root_entities(frame_vector_t<entity_id_t>& out_entities) const;
		void				   append_selected_root_folders(frame_vector_t<editor_world_folder_handle_t>& out_folders) const;
		void				   collect_payload_entities(entity_id_t entity);
		void				   prune_selection();
		bool				   reveal_entity(entity_id_t entity);
		void				   toggle_entity_fold(entity_id_t entity);
		void				   start_entity_payload(entity_id_t entity);
		void				   start_folder_payload(editor_world_folder_handle_t folder);
		bool				   reparent_payload_entities(const vector_t<editor_entity_payload_t>& entities, entity_id_t parent);
		void				   duplicate_selected_entities();
		void				   destroy_selected_items();
		void				   unassign_selected_folders();
		void				   open_empty_action_menu(const vec2f_t& pos);
		void				   open_entity_action_menu(const vec2f_t& pos, entity_id_t entity);
		void				   open_entity_rename_popup(entity_id_t entity);
		void				   open_folder_action_menu(const vec2f_t& pos, editor_world_folder_handle_t folder);
		void				   open_folder_rename_popup(editor_world_folder_handle_t folder);
		void				   open_folder_color_popup(const vec2f_t& pos, editor_world_folder_handle_t folder);
		bool				   assign_payload_entities_to_folder(const vector_t<editor_entity_payload_t>& entities, editor_world_folder_handle_t folder);
		bool				   deassign_payload_entities_from_folder(const vector_t<editor_entity_payload_t>& entities);
		bool				   assign_payload_folder_to_folder(editor_world_folder_handle_t folder, editor_world_folder_handle_t parent);
		void				   toggle_entity_disabled(entity_id_t entity);
		void				   toggle_folder_disabled(editor_world_folder_handle_t folder);
		void				   toggle_entity_locked(entity_id_t entity);
		void				   toggle_folder_locked(editor_world_folder_handle_t folder);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		bool						  is_entity_expanded(entity_id_t entity) const;
		bool						  is_entity_selected(entity_id_t entity) const;
		bool						  is_folder_selected(editor_world_folder_handle_t folder) const;
		bool						  is_create_enabled() const;
		bool						  can_reparent_entities(const vector_t<editor_entity_payload_t>& entities, entity_id_t parent) const;
		size_t						  find_visible_entity_index(entity_id_t entity) const;
		size_t						  find_visible_folder_index(editor_world_folder_handle_t folder) const;
		size_t						  find_visible_anchor_index() const;
		const editor_outliner_item_t* find_outliner_item(entity_id_t entity) const;
		const editor_outliner_row_t*  find_row_by_widget(ui::widget_id_t id, bool match_fold_icon) const;
		const editor_outliner_row_t*  find_row_by_pos(const vec2f_t& pos) const;
		const editor_outliner_row_t*  find_row_by_entity(entity_id_t entity) const;
		const editor_outliner_row_t*  find_row_by_folder(editor_world_folder_handle_t folder) const;

		// -----------------------------------------------------------------------------
		// handlers
		// -----------------------------------------------------------------------------

		static void on_search_changed(void* user_data);
		static void on_empty_action_menu_command(u16 command, void* user_data);
		static void on_entity_action_menu_command(u16 command, void* user_data);
		static void on_folder_action_menu_command(u16 command, void* user_data);
		static void on_entity_rename_popup_submitted(const char* value, void* user_data);
		static void on_entity_rename_popup_cancelled(void* user_data);
		static void on_folder_rename_popup_submitted(const char* value, void* user_data);
		static void on_folder_rename_popup_cancelled(void* user_data);
		static void draw_outliner_folder_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void on_folder_color_wheel_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void on_folder_color_wheel_popup_uninstall(ui::ui_context_t& ui, void* user_data);
		static void on_folder_color_wheel_edit_begin(void* user_data);
		static void on_folder_color_wheel_data_changed(void* user_data);
		static void on_entities_body_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_entities_body_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void on_entities_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void on_entities_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void on_entities_focus_lost(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void on_entity_row_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void on_entity_row_focus_lost(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void on_entity_tree_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_entity_icon_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_entity_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_entity_disable_clicked(bool toggled, void* user_data);
		static void on_entity_lock_clicked(bool toggled, void* user_data);
		static void on_entity_row_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_entity_row_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static bool on_payload_drop(const editor_payload_t& payload, void* user_data);
		static void on_command_system_event(editor_command_system_t& system, const editor_command_t& command, void* user_data);
		static void on_selection_changed(editor_world_edit_context_t& controller, void* user_data);

	private:
		editor_input_field_t							  _search_input				  = {};
		editor_scrollbar_t								  _scrollbar				  = {};
		string_t										  _search_str				  = {};
		string_t										  _search_str_lower			  = {};
		vector_t<editor_outliner_item_t>				  _outliner_items			  = {};
		vector_t<editor_outliner_row_t>					  _outliner_rows			  = {};
		vector_t<editor_world_folder_handle_t>			  _selected_folders			  = {};
		pool_handle_t<u32, editor_command_listener_tag_t> _command_listener			  = {};
		editor_selection_listener_handle_t				  _selection_listener		  = {};
		editor_world_handle_t							  _edit_world				  = {};
		vector_t<editor_entity_payload_t>				  _payload_entities			  = {};
		editor_entity_payload_t							  _payload_entity			  = {};
		editor_world_folder_handle_t					  _payload_folder			  = {};
		ui::ui_context_t*								  _ui						  = nullptr;
		editor_popup_color_wheel_t*						  _folder_color_popup		  = nullptr;
		color_t											  _folder_edit_color		  = {};
		color_t											  _folder_edit_original_color = {};
		editor_world_folder_handle_t					  _action_menu_folder		  = {};
		editor_world_folder_handle_t					  _selection_anchor_folder	  = {};
		editor_world_folder_handle_t					  _edit_folder				  = {};
		ui::widget_id_t									  _root						  = NULL_WIDGET;
		ui::widget_id_t									  _entity_top_row			  = NULL_WIDGET;
		ui::widget_id_t									  _entity_list_area			  = NULL_WIDGET;
		ui::widget_id_t									  _footer					  = NULL_WIDGET;
		ui::widget_id_t									  _footer_count_label		  = NULL_WIDGET;
		ui::widget_id_t									  _footer_selected_label	  = NULL_WIDGET;
		entity_id_t										  _action_menu_entity		  = NULL_ENTITY_ID;
		entity_id_t										  _selection_anchor_entity	  = NULL_ENTITY_ID;
		entity_id_t										  _edit_entity				  = NULL_ENTITY_ID;
		u32												  _entity_generation		  = 0;
		u32												  _visibility_generation	  = 0;
		u32												  _visible_entity_count		  = 0;
		editor_outliner_item_type_e						  _selection_anchor_type	  = editor_outliner_item_type_e::entity;
		bool											  _focused					  = false;
		bool											  _updating_selection		  = false;
	};
}
