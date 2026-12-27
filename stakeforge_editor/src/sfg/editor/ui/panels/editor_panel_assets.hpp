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

#include "editor/assets/editor_asset_importer.hpp"
#include "editor/assets/editor_asset_operations.hpp"
#include "editor/ui/editor_action_menu_common.hpp"
#include "editor/ui/editor_modal_cook_options.hpp"
#include "editor/ui/panels/editor_panel.hpp"
#include "editor/ui/widgets/editor_split_border.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg::ui
{
	class input_router_t;
	struct key_event_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	class editor_widget_thumbnail_t;
	struct editor_entity_payload_t;
	struct editor_payload_t;
	struct vec2i16_t;

	class SFG_EDITOR_API editor_panel_assets_t final : public editor_panel_t
	{
	public:
		editor_panel_assets_t();
		~editor_panel_assets_t() override							   = default;
		editor_panel_assets_t(const editor_panel_assets_t&)			   = delete;
		editor_panel_assets_t& operator=(const editor_panel_assets_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent) override;
		void uninit() override;
		void serialize(nlohmann::json& j) const override;
		void deserialize(const nlohmann::json& j) override;

		// -----------------------------------------------------------------------------
		// queries & navigation
		// -----------------------------------------------------------------------------

		bool  is_asset_selection_empty() const;
		void  collect_selected_asset_guids(frame_vector_t<sid_t>& out_guids) const;
		sid_t get_single_selected_asset_guid() const;
		bool  show_asset(sid_t asset_guid);

	private:
		enum class item_style_e : u8
		{
			grid,
			list,
		};

		enum class grid_item_kind_e : u8
		{
			asset,
			source,
		};

		struct folder_row_t
		{
			ui::widget_id_t root			 = NULL_WIDGET;
			ui::widget_id_t icon			 = NULL_WIDGET;
			ui::widget_id_t icon_text		 = NULL_WIDGET;
			ui::widget_id_t folder_icon		 = NULL_WIDGET;
			ui::widget_id_t folder_icon_text = NULL_WIDGET;
			ui::widget_id_t label			 = NULL_WIDGET;
			ui::widget_id_t star_frame		 = NULL_WIDGET;
			sid_t			folder_guid		 = NULL_SID;
			u16				depth			 = 0;
			bool			has_children	 = false;
			bool			is_alt			 = false;
			bool			is_favourite	 = false;
		};

		struct asset_grid_item_t
		{
			editor_widget_thumbnail_t* thumbnail	   = nullptr;
			sid_t					   guid			   = NULL_SID;
			ui::widget_id_t			   root			   = NULL_WIDGET;
			ui::widget_id_t			   thumbnail_frame = NULL_WIDGET;
			ui::widget_id_t			   info_frame	   = NULL_WIDGET;
			ui::widget_id_t			   color_frame	   = NULL_WIDGET;
			ui::widget_id_t			   label		   = NULL_WIDGET;
			ui::widget_id_t			   type_label	   = NULL_WIDGET;
			ui::widget_id_t			   star_frame	   = NULL_WIDGET;
			grid_item_kind_e		   kind			   = grid_item_kind_e::asset;
			bool					   is_engine	   = false;
		};

		struct create_menu_entry_t
		{
			sid_t descriptor_type = NULL_SID;
			sid_t item_id		  = NULL_SID;
			char  title[64]		  = {};
		};

		struct pending_prefab_t
		{
			string_t			  name	   = {};
			entity_guid_t		  entity   = NULL_ENTITY_GUID;
			sid_t				  existing = NULL_SID;
			editor_world_handle_t world	   = {};
		};

		struct pending_import_option_t
		{
			void* buffer			   = nullptr;
			sid_t import_descriptor_id = NULL_SID;
			sid_t options_type_id	   = 0;
		};

		void				refresh_folder_rows();
		bool				append_folder_rows(sid_t folder_guid, const char* display_name, u16 depth);
		folder_row_t&		get_or_create_folder_row(size_t index);
		void				update_folder_row(folder_row_t& row, sid_t folder_guid, const char* name, u16 depth, bool has_children, bool is_folded, bool is_favourite);
		void				update_folder_row_background(const folder_row_t& row);
		void				set_folder_row_visible(const folder_row_t& row, bool visible);
		bool				is_folder_expanded(sid_t folder_guid) const;
		void				toggle_folder_fold(sid_t folder_guid);
		bool				is_folder_favourite(sid_t folder_guid) const;
		bool				is_asset_favourite(sid_t asset_guid) const;
		void				toggle_selected_folders_favourite();
		void				toggle_selected_assets_favourite();
		void				refresh_folder_favourite_icons();
		void				refresh_asset_favourite_icons();
		bool				is_folder_selected(sid_t folder_guid) const;
		size_t				find_visible_folder_index(sid_t folder_guid) const;
		const folder_row_t* find_folder_row_by_widget(ui::widget_id_t id) const;
		const folder_row_t* find_folder_row_by_icon(ui::widget_id_t id) const;
		const folder_row_t* find_folder_row_by_pos(const vec2f_t& pos) const;
		void				select_folder(sid_t folder_guid, bool extend_range, bool toggle);
		void				select_all_visible_folders();
		void				clear_folder_selection();
		void				update_current_directory_label();

		void					 refresh_asset_grid(bool preserve_scroll);
		void					 clear_asset_grid(bool reset_scroll);
		void					 append_asset_grid_item(ui::widget_id_t row, sid_t guid, sid_t thumbnail_guid, grid_item_kind_e kind, const char* name, const char* type_text, const vec4f_t& color, bool is_engine, const vec2f_t& item_size);
		void					 append_asset_list_item(sid_t guid, sid_t thumbnail_guid, grid_item_kind_e kind, const char* name, const char* type_text, const vec4f_t& color, bool is_engine);
		void					 update_asset_item_background(const asset_grid_item_t& item);
		void					 update_all_selection_backgrounds();
		bool					 is_item_selected(sid_t guid, grid_item_kind_e kind) const;
		size_t					 find_grid_item_index(sid_t guid, grid_item_kind_e kind) const;
		const asset_grid_item_t* find_grid_item_by_widget(ui::widget_id_t id) const;
		void					 select_grid_item(sid_t guid, grid_item_kind_e kind, bool extend_range, bool toggle);
		void					 select_all_visible_items();
		void					 clear_item_selection();
		void					 notify_asset_selection_changed();
		bool					 is_focus_in_folder_pane() const;
		bool					 is_focus_in_asset_items() const;
		void					 scroll_widget_into_view(ui::widget_id_t container, ui::widget_id_t widget, editor_scrollbar_t& scrollbar);

		void start_folder_payload(sid_t folder_guid);
		void start_asset_payload(sid_t asset_guid);
		void update_drop_target_highlight(sid_t target_folder_guid, bool root_highlight);
		bool create_prefabs_from_entity_payloads(span_t<const editor_entity_payload_t> entities, sid_t target_folder_guid);
		bool finish_prefab_drop(bool overwrite);

		void apply_pane_split();
		void open_folder_context_menu(const vec2f_t& pos, bool allow_folder_actions);
		void open_asset_context_menu(const vec2f_t& pos);
		void build_folder_context_menu(bool allow_folder_actions);
		void build_asset_context_menu();
		void open_create_asset_popup();
		void open_create_folder_popup();
		void open_rename_folder_popup();
		void open_rename_asset_popup();
		void delete_selected_folders();
		void duplicate_selected_folders();
		void open_selected_folder_in_os();
		void delete_selected_assets();
		void duplicate_selected_assets();
		void create_ragdoll_from_selected();
		void open_asset(sid_t asset_guid);
		void open_grid_item(sid_t guid, grid_item_kind_e kind);
		void open_selected_asset_in_os();

		void request_import_files();
		void request_import_assets(const vector_t<string_t>& paths);
		void collect_pending_import_options(const vector_t<string_t>& paths);
		void show_pending_import_options();
		void submit_pending_import();
		void clear_pending_import();

		static void		   on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_guids, void* user_data);
		static void		   on_body_pane_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt, void* user_data);
		static void		   on_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_search_changed(void* user_data);
		static void		   on_folder_favourites_only_pressed(bool toggled, void* user_data);
		static void		   on_import_button_pressed(bool toggled, void* user_data);
		static void		   on_asset_search_changed(void* user_data);
		static void		   on_show_file_assets_pressed(bool toggled, void* user_data);
		static void		   on_asset_favourites_only_pressed(bool toggled, void* user_data);
		static void		   on_asset_type_dropdown_open(editor_dropdown_t& dropdown, void* user_data);
		static const char* build_asset_type_title(u64 value, void* user_data);
		static u16		   get_selected_asset_type(void* user_data);
		static void		   on_asset_type_pressed(u16 value, void* user_data);
		static u16		   get_selected_item_style(void* user_data);
		static void		   on_item_style_pressed(u16 value, void* user_data);
		static void		   on_left_pane_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_body_pane_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_pane_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void		   on_pane_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void		   on_folder_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_folder_row_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_folder_row_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_folder_icon_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_grid_item_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_grid_item_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_grid_item_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void		   on_folder_row_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void		   on_grid_item_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void		   on_focus_lose(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static bool		   on_payload_drop(const editor_payload_t& payload, void* user_data);
		static void		   on_payload_tick(const editor_payload_t& payload, const vec2i16_t& abs_mouse_pos, void* user_data);
		static void		   on_payload_end(const editor_payload_t& payload, void* user_data);
		static void		   on_folder_menu_command(u16 command, void* user_data);
		static void		   on_asset_menu_command(u16 command, void* user_data);
		static void		   on_action_menu_closed(void* user_data);
		static void		   on_create_popup_submitted(const char* value, void* user_data);
		static void		   on_create_popup_cancelled(void* user_data);
		static void		   on_create_folder_popup_submitted(const char* value, void* user_data);
		static void		   on_rename_folder_popup_submitted(const char* value, void* user_data);
		static void		   on_rename_asset_popup_submitted(const char* value, void* user_data);
		static void		   on_import_options_submitted(void* user_data);
		static void		   on_import_options_cancelled(void* user_data);
		static void		   on_import_options_error_ack(void* user_data);

	private:
		editor_icon_button_t							  _folder_favourites_only_button = {};
		editor_icon_button_t							  _import_button				 = {};
		editor_icon_button_t							  _show_file_assets_button		 = {};
		editor_icon_button_t							  _asset_favourites_only_button	 = {};
		editor_input_field_t							  _search_input					 = {};
		editor_input_field_t							  _asset_search_input			 = {};
		editor_dropdown_t								  _asset_type_dropdown			 = {};
		editor_dropdown_t								  _item_style_dropdown			 = {};
		editor_split_border_t							  _split_border					 = {};
		editor_scrollbar_t								  _left_scrollbar				 = {};
		editor_scrollbar_t								  _right_scrollbar				 = {};
		editor_modal_cook_options_t						  _cook_options_modal			 = {};
		vector_t<string_t>								  _pending_import_paths			 = {};
		vector_t<pending_prefab_t>						  _pending_prefabs				 = {};
		vector_t<pending_import_option_t>				  _pending_import_options		 = {};
		vector_t<sid_t>									  _asset_type_filter_ids		 = {};
		vector_t<folder_row_t>							  _folder_rows					 = {};
		vector_t<sid_t>									  _expanded_folder_guids		 = {};
		vector_t<sid_t>									  _favourite_folder_guids		 = {};
		vector_t<sid_t>									  _favourite_asset_guids		 = {};
		vector_t<sid_t>									  _selected_folder_guids		 = {};
		vector_t<ui::widget_id_t>						  _body_pane_path_widgets		 = {};
		vector_t<ui::widget_id_t>						  _asset_grid_rows				 = {};
		vector_t<asset_grid_item_t>						  _asset_grid_items				 = {};
		vector_t<sid_t>									  _selected_asset_guids			 = {};
		vector_t<sid_t>									  _selected_source_guids		 = {};
		vector_t<sid_t>									  _payload_asset_guids			 = {};
		vector_t<sid_t>									  _payload_folder_guids			 = {};
		vector_t<editor_action_menu_row_desc_t>			  _action_menu_rows				 = {};
		vector_t<editor_action_menu_row_desc_t>			  _create_menu_rows				 = {};
		vector_t<vector_t<editor_action_menu_row_desc_t>> _create_menu_subrows			 = {};
		vector_t<create_menu_entry_t>					  _create_menu_entries			 = {};
		string_t										  _search_str					 = {};
		string_t										  _search_str_lower				 = {};
		string_t										  _asset_search_str				 = {};
		string_t										  _asset_search_str_lower		 = {};
		vec2f_t											  _context_menu_pos				 = {};
		vec2f_t											  _body_pane_size				 = {};
		editor_asset_action_listener_handle_t			  _action_listener				 = {};
		sid_t											  _selected_folder_guid			 = NULL_SID;
		sid_t											  _folder_selection_anchor		 = NULL_SID;
		sid_t											  _item_selection_anchor_guid	 = NULL_SID;
		sid_t											  _asset_type_filter			 = NULL_SID;
		sid_t											  _payload_asset_guid			 = NULL_SID;
		sid_t											  _payload_folder_guid			 = NULL_SID;
		sid_t											  _drop_target_folder_guid		 = NULL_SID;
		sid_t											  _rename_target_guid			 = NULL_SID;
		sid_t											  _prefab_folder_guid			 = NULL_SID;
		sid_t											  _pending_focus_asset_guid		 = NULL_SID;
		sid_t											  _pending_scroll_asset_guid	 = NULL_SID;
		size_t											  _visible_folder_row_count		 = 0;
		ui::widget_id_t									  _left_pane					 = NULL_WIDGET;
		ui::widget_id_t									  _left_pane_top_row			 = NULL_WIDGET;
		ui::widget_id_t									  _left_pane_body				 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane					 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_top				 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_top_divider		 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_mid				 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_divider			 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_bottom				 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_bottom_divider		 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_path				 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_item_count			 = NULL_WIDGET;
		ui::widget_id_t									  _body_pane_controls			 = NULL_WIDGET;
		i32												  _pending_create_entry			 = -1;
		u16												  _pending_import_command		 = 0;
		f32												  _pane_split					 = 0.3f;
		item_style_e									  _item_style					 = item_style_e::grid;
		grid_item_kind_e								  _item_selection_anchor_kind	 = grid_item_kind_e::asset;
		bool											  _pending_create_folder		 = false;
		bool											  _pending_rename_folder		 = false;
		bool											  _pending_rename_asset			 = false;
		bool											  _drop_target_root				 = false;
		bool											  _show_file_assets				 = false;
		bool											  _folder_favourites_only		 = false;
		bool											  _asset_favourites_only		 = false;
		bool											  _folders_dirty				 = true;
		bool											  _grid_dirty					 = true;
		bool											  _focused						 = false;
	};
}
