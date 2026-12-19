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

#include "editor/assets/editor_asset_operations.hpp"
#include "editor/ui/panels/editor_panel.hpp"
#include "editor/ui/widgets/editor_split_border.hpp"
#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec2u16.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	class editor_asset_manager_t;
	class editor_checkbox_t;
	class editor_color_field_t;
	class editor_vec2_field_t;
	class editor_vec4_field_t;
	class editor_widget_fold_t;
	class editor_widget_reference_t;
	struct editor_payload_t;

	enum class widget_stage_aspect_e : u8
	{
		hd_1080p,
		hd_720p,
		widescreen_16_10,
		standard_4_3,
		ultrawide_21_9,
		portrait_9_16,
		square_1024,
	};

	enum class widget_stage_backdrop_e : u8
	{
		checkerboard,
		dark,
		mid_gray,
		light,
	};

	enum class widget_stage_drag_mode_e : u8
	{
		none,
		pan,
		move,
		resize_nw,
		resize_n,
		resize_ne,
		resize_e,
		resize_se,
		resize_s,
		resize_sw,
		resize_w,
	};

	class SFG_EDITOR_API editor_panel_widget_editor_t final : public editor_panel_t
	{
	public:
		editor_panel_widget_editor_t();
		~editor_panel_widget_editor_t() override;
		editor_panel_widget_editor_t(const editor_panel_widget_editor_t&)			 = delete;
		editor_panel_widget_editor_t& operator=(const editor_panel_widget_editor_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void serialize(nlohmann::json& j) const override;
		void deserialize(const nlohmann::json& j) override;
		void init(ui::ui_context_t& ui, ui::widget_id_t parent) override;
		void uninit() override;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_widget(sid_t widget_guid, const char* asset_name);
		void apply_external_edit(const widget_def_t& def, sid_t selected_node_guid);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline sid_t get_widget_guid() const
		{
			return _widget_guid;
		}

		inline const widget_def_t& get_widget_def() const
		{
			return _widget_def;
		}

	private:
		struct tracked_resource_t
		{
			resource_handle_t handle = NULL_RESOURCE_HANDLE;
			resource_type_e	  type	 = resource_type_e::invalid;
		};

		struct hierarchy_item_t
		{
			sid_t			   node_guid	= NULL_SID;
			u32				   depth		= 0;
			widget_node_type_e type			= widget_node_type_e::container;
			bool			   has_children = false;
			bool			   expanded		= true;
			bool			   visible		= true;
		};

		struct hierarchy_row_t
		{
			editor_panel_widget_editor_t* owner			= nullptr;
			editor_icon_button_t*		  vis_button	= nullptr;
			sid_t						  node_guid		= NULL_SID;
			ui::widget_id_t				  root			= NULL_WIDGET;
			ui::widget_id_t				  fold_button	= NULL_WIDGET;
			ui::widget_id_t				  fold_icon		= NULL_WIDGET;
			ui::widget_id_t				  label			= NULL_WIDGET;
			u32							  visible_index = 0;
		};

		struct anchor_cell_context_t
		{
			editor_panel_widget_editor_t* owner = nullptr;
			ui::widget_id_t				  cell	= NULL_WIDGET;
			u8							  col	= 0;
			u8							  row	= 0;
		};

		void init_hierarchy_pane(ui::ui_context_t& ui);
		void init_stage_pane(ui::ui_context_t& ui);
		void init_inspector_pane(ui::ui_context_t& ui);
		void apply_pane_splits();

		void			sync_required_resources();
		void			unload_all_required_resources();
		void			clear_preview_widgets();
		void			build_preview_subtree(ui::widget_id_t parent_wid, sid_t first_child_guid);
		void			rebuild_preview();
		void			tick_preview(f32 dt_seconds);
		ui::widget_id_t find_preview_widget(sid_t node_guid) const;
		sid_t			find_preview_node_guid(ui::widget_id_t wid) const;

		void commit_edit(const widget_def_t& previous, sid_t previous_selected, sid_t post_selected);
		void begin_property_edit();
		void submit_property_edit();
		void clear_property_edit();

		bool is_node_selected(sid_t node_guid) const;
		void select_node(sid_t node_guid, bool focus_hierarchy = false);
		void toggle_node_selection(sid_t node_guid, bool focus_hierarchy = true);
		void select_node_range(sid_t target_node_guid, bool focus_hierarchy = true);
		void select_all_nodes();
		void create_node(widget_node_type_e type, sid_t parent_node_guid);
		void duplicate_node(sid_t node_guid);
		void duplicate_selected_nodes();
		void delete_node(sid_t node_guid);
		void delete_selected_nodes();
		void move_node_sibling(sid_t node_guid, i32 delta);
		void reparent_node(sid_t node_guid, sid_t new_parent_guid);
		void reparent_selected_nodes(sid_t dragged_node_guid, sid_t new_parent_guid);
		void toggle_node_visibility(sid_t node_guid);
		void toggle_selected_visibility(sid_t fallback_node_guid);
		void request_rename_node(sid_t node_guid);
		void rename_node(sid_t node_guid, const char* new_name);

		void rebuild_hierarchy();
		void refresh_hierarchy_selection_visuals();
		void clear_hierarchy_rows();
		void collect_hierarchy_items(sid_t first_sibling_guid, u32 depth);
		void open_hierarchy_context_menu(const vec2f_t& pos, sid_t target_node_guid);
		void handle_hierarchy_context_command(u16 command);

		vec2u16_t				 get_stage_resolution() const;
		vec4f_t					 compute_stage_rect() const;
		vec2f_t					 screen_to_stage(const vec2f_t& screen_pos) const;
		vec2f_t					 stage_to_screen(const vec2f_t& stage_pos) const;
		sid_t					 hit_test_stage_node(const vec2f_t& stage_pos) const;
		widget_stage_drag_mode_e hit_test_selection_handles(const vec2f_t& screen_pos) const;
		void					 refresh_stage_toolbar();
		void					 apply_aspect_preset(widget_stage_aspect_e preset);
		void					 set_preview_mode(bool preview_mode);
		void					 handle_stage_press(const vec2f_t& pos, ui::mouse_button_e btn);
		void					 handle_stage_release(const vec2f_t& pos, ui::mouse_button_e btn);
		void					 handle_stage_move(const vec2f_t& pos);
		void					 handle_stage_drag_begin(const vec2f_t& pos);
		void					 handle_stage_drag(const vec2f_t& pos, const vec2f_t& delta);
		void					 handle_stage_drag_end();
		void					 handle_stage_wheel(f32 delta);
		void					 handle_stage_key(const ui::key_event_t& ev);
		void					 draw_stage_canvas(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas);

		void rebuild_inspector();
		void clear_inspector();
		void apply_anchor_preset(u8 col, u8 row, bool snap_position);

		static void on_panel_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_assets_action(editor_asset_manager_t& manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data);

		static void on_hierarchy_search_edited(void* user_data);
		static void on_hierarchy_row_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_hierarchy_row_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_hierarchy_fold_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_hierarchy_vis_click(bool toggled, void* user_data);
		static void on_hierarchy_empty_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_hierarchy_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void on_hierarchy_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void on_hierarchy_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void on_hierarchy_context_command(u16 command, void* user_data);
		static void on_rename_submitted(const char* value, void* user_data);
		static void on_hierarchy_row_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static bool on_payload_drop(const editor_payload_t& payload, void* user_data);

		static void on_aspect_selected(u16 value, void* user_data);
		static u16	on_aspect_get_selected(void* user_data);
		static void on_zoom_selected(u16 value, void* user_data);
		static u16	on_zoom_get_selected(void* user_data);
		static void on_backdrop_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_guides_toggled(bool toggled, void* user_data);
		static void on_snap_toggled(bool toggled, void* user_data);
		static void on_design_mode_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_preview_mode_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);

		static void on_stage_draw(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void on_stage_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_stage_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_stage_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_stage_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_stage_drag_begin(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_stage_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_stage_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void on_stage_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void on_stage_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);

		static void on_prop_edit_begin(void* user_data);
		static void on_prop_edited(void* user_data);
		static void on_prop_edit_submitted(void* user_data);
		static void on_prop_structural_submitted(void* user_data);
		static void on_anchor_cell_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_flag_checkbox_submitted(void* user_data);

	private:
		widget_def_t						 _widget_def			 = {};
		widget_def_t						 _edit_previous			 = {};
		string_t							 _asset_name			 = {};
		string_t							 _hierarchy_search_text	 = {};
		vector_t<tracked_resource_t>		 _loaded_resources		 = {};
		vector_t<hierarchy_item_t>			 _hierarchy_items		 = {};
		vector_t<hierarchy_row_t*>			 _hierarchy_rows		 = {};
		vector_t<sid_t>						 _selected_node_guids	 = {};
		hash_map_t<sid_t, bool>				 _expanded_nodes		 = {};
		vector_t<ui::widget_id_t>			 _preview_root_widgets	 = {};
		hash_map_t<sid_t, ui::widget_id_t>	 _preview_guid_to_widget = {};
		hash_map_t<ui::widget_id_t, sid_t>	 _preview_widget_to_guid = {};
		vector_t<editor_widget_fold_t*>		 _inspector_folds		 = {};
		vector_t<editor_input_field_t*>		 _inspector_inputs		 = {};
		vector_t<editor_checkbox_t*>		 _inspector_checkboxes	 = {};
		vector_t<editor_dropdown_t*>		 _inspector_dropdowns	 = {};
		vector_t<editor_color_field_t*>		 _inspector_colors		 = {};
		vector_t<editor_vec2_field_t*>		 _inspector_vec2s		 = {};
		vector_t<editor_vec4_field_t*>		 _inspector_vec4s		 = {};
		vector_t<editor_widget_reference_t*> _inspector_references	 = {};
		vector_t<anchor_cell_context_t*>	 _inspector_anchor_cells = {};
		vector_t<ui::widget_id_t>			 _inspector_misc_widgets = {};

		ui::ui_context_t	   _preview_ui		   = {};
		editor_split_border_t  _left_split_border  = {};
		editor_split_border_t  _right_split_border = {};
		editor_scrollbar_t	   _left_scrollbar	   = {};
		editor_scrollbar_t	   _right_scrollbar	   = {};
		editor_input_field_t   _hierarchy_search   = {};
		editor_status_footer_t _hierarchy_footer   = {};
		editor_dropdown_t	   _aspect_dropdown	   = {};
		editor_dropdown_t	   _zoom_dropdown	   = {};
		editor_widget_button_t _backdrop_button	   = {};
		editor_icon_button_t   _guides_button	   = {};
		editor_icon_button_t   _snap_button		   = {};
		editor_widget_button_t _design_button	   = {};
		editor_widget_button_t _preview_button	   = {};

		editor_asset_action_listener_handle_t _asset_action_listener	 = {};
		sid_t								  _widget_guid				 = NULL_SID;
		sid_t								  _selected_node_guid		 = NULL_SID;
		sid_t								  _selection_anchor_guid	 = NULL_SID;
		sid_t								  _hovered_node_guid		 = NULL_SID;
		sid_t								  _context_node_guid		 = NULL_SID;
		sid_t								  _rename_node_guid			 = NULL_SID;
		sid_t								  _drag_payload_node_guid	 = NULL_SID;
		sid_t								  _edit_previous_selected	 = NULL_SID;
		u32									  _preview_target_id		 = 0;
		ui::widget_id_t						  _left_pane				 = NULL_WIDGET;
		ui::widget_id_t						  _mid_pane					 = NULL_WIDGET;
		ui::widget_id_t						  _right_pane				 = NULL_WIDGET;
		ui::widget_id_t						  _hierarchy_scroll			 = NULL_WIDGET;
		ui::widget_id_t						  _hierarchy_list			 = NULL_WIDGET;
		ui::widget_id_t						  _stage_toolbar			 = NULL_WIDGET;
		ui::widget_id_t						  _stage_canvas				 = NULL_WIDGET;
		ui::widget_id_t						  _inspector_header			 = NULL_WIDGET;
		ui::widget_id_t						  _inspector_header_name	 = NULL_WIDGET;
		ui::widget_id_t						  _inspector_header_badge	 = NULL_WIDGET;
		ui::widget_id_t						  _inspector_header_badge_tx = NULL_WIDGET;
		ui::widget_id_t						  _inspector_scroll			 = NULL_WIDGET;
		ui::widget_id_t						  _inspector_content		 = NULL_WIDGET;

		vec2f_t					 _stage_pan				   = vec2f_t::zero;
		vec2f_t					 _drag_start_stage_pos	   = vec2f_t::zero;
		vec2f_t					 _drag_start_node_pos	   = vec2f_t::zero;
		vec2f_t					 _drag_start_node_size	   = vec2f_t::zero;
		vec4f_t					 _drag_start_parent_bounds = vec4f_t::zero;
		f32						 _left_split			   = 0.20f;
		f32						 _right_split			   = 0.72f;
		f32						 _stage_zoom			   = 1.0f;
		widget_stage_aspect_e	 _aspect_preset			   = widget_stage_aspect_e::hd_1080p;
		widget_stage_backdrop_e	 _backdrop_mode			   = widget_stage_backdrop_e::checkerboard;
		widget_stage_drag_mode_e _drag_mode				   = widget_stage_drag_mode_e::none;
		u8						 _flag_visible_proxy	   = 0;
		u8						 _flag_enabled_proxy	   = 0;
		u8						 _flag_input_proxy		   = 0;
		u8						 _flag_focusable_proxy	   = 0;
		u8						 _flag_overlay_proxy	   = 0;
		u8						 _state_hover_proxy		   = 0;
		u8						 _state_press_proxy		   = 0;
		u8						 _state_focus_proxy		   = 0;
		u8						 _state_disabled_proxy	   = 0;
		bool					 _zoom_fit				   = true;
		bool					 _show_guides			   = true;
		bool					 _snap_enabled			   = true;
		bool					 _preview_mode			   = false;
		bool					 _preview_ui_initialized   = false;
		bool					 _edit_active			   = false;
		bool					 _hierarchy_focused		   = false;
		bool					 _hierarchy_dirty		   = false;
		bool					 _inspector_dirty		   = false;
		bool					 _preview_dirty			   = false;
	};
}
