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
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widget_world_view.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include "editor/world/editor_world_handle.hpp"

#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/memory/chunk_handle.hpp>
#include <sfg/core/memory/pool_handle.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class editor_asset_manager_t;
	class editor_command_ragdoll_edit_t;
	class world_t;

	class SFG_EDITOR_API editor_panel_ragdoll_viewer_t final : public editor_panel_t
	{
	public:
		editor_panel_ragdoll_viewer_t();
		~editor_panel_ragdoll_viewer_t() override									   = default;
		editor_panel_ragdoll_viewer_t(const editor_panel_ragdoll_viewer_t&)			   = delete;
		editor_panel_ragdoll_viewer_t& operator=(const editor_panel_ragdoll_viewer_t&) = delete;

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

		void set_ragdoll(sid_t ragdoll_guid, const char* asset_name);
		void apply_ragdoll_def(ragdoll_def_t&& ragdoll);

		inline ragdoll_def_t& get_ragdoll_def()
		{
			return _ragdoll;
		}

		inline sid_t get_ragdoll_guid() const
		{
			return _ragdoll_guid;
		}

	private:
		friend class editor_command_ragdoll_edit_t;

		struct part_row_t
		{
			ui::widget_id_t root		   = NULL_WIDGET;
			ui::widget_id_t fold_icon	   = NULL_WIDGET;
			ui::widget_id_t fold_icon_text = NULL_WIDGET;
			ui::widget_id_t label		   = NULL_WIDGET;
			u32				first_child	   = RAGDOLL_PART_NO_PARENT;
			u32				next_sibling   = RAGDOLL_PART_NO_PARENT;
			u32				depth		   = 0;
			bool			expanded	   = true;
			bool			is_alt		   = false;
		};

		void create_preview_world();
		void refresh_scene();
		bool start_simulation();
		void reset_simulation();
		void refresh_actions();
		void set_status_text(const char* text, const vec4f_t& color);
		void refresh_footer_count();
		void finish_edit();
		void destroy_preview_world();
		void reload_skeleton();
		void rebuild_preview();
		void refresh_reflection();
		void refresh_part_hierarchy();
		void create_part_row(u32 part_index);
		void refresh_part_visibility();
		void refresh_part_backgrounds();
		void update_part_row_background(u32 part_index);
		void toggle_part_fold(u32 part_index);
		void remove_selected_part();
		void apply_pane_split();
		void draw_ragdoll(world_t& world) const;

		static void on_action(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_remove_pressed(bool toggled, void* user_data);
		static void on_simulate_pressed(void* user_data);
		static void on_reset_pressed(void* user_data);
		static void on_mesh_toggled(bool enabled, void* user_data);
		static void on_skeleton_toggled(bool enabled, void* user_data);
		static void on_capsules_toggled(bool enabled, void* user_data);
		static void on_limits_toggled(bool enabled, void* user_data);
		static void on_part_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_part_row_double_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data);
		static void on_part_row_focus_gain(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static void on_part_row_focus_lose(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data);
		static bool on_preview_drag_begin(const vec2f_t& relative_position, void* user_data);
		static void on_preview_drag_update(const vec2f_t& relative_position, void* user_data);
		static void on_preview_drag_end(void* user_data);

		static span_t<const editor_widget_reflection_dropdown_item_t> resolve_dropdown_items(sid_t field_id, sid_t owner_field_id, u32 element_index, void* user_data);
		static void													  on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data);
		static void													  on_edit_begin(void* user_data);
		static void													  on_edited(void* user_data);
		static void													  on_edit_submitted(void* user_data);
		static void													  on_world_tick(world_t& world, f32 delta_time, void* user_data);
		static void													  on_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data);

	private:
		editor_widget_fold_t							   _ragdoll_fold		  = {};
		editor_widget_fold_t							   _parts_fold			  = {};
		editor_widget_fold_t							   _selected_part_fold	  = {};
		editor_widget_button_t							   _generate_button		  = {};
		editor_widget_button_t							   _add_button			  = {};
		editor_icon_button_t							   _remove_button		  = {};
		editor_widget_reflection_t						   _part_reflection		  = {};
		editor_widget_world_view_t						   _world_view			  = {};
		editor_widget_reflection_t						   _reflection			  = {};
		editor_split_border_t							   _split_border		  = {};
		editor_scrollbar_t								   _right_scrollbar		  = {};
		ragdoll_def_t									   _ragdoll				  = {};
		skeleton_def_t									   _skeleton			  = {};
		vector_t<part_row_t>							   _part_rows			  = {};
		vector_t<u32>									   _part_visual_order	  = {};
		vector_t<mat4x3_t>								   _joint_globals		  = {};
		vector_t<editor_widget_reflection_dropdown_item_t> _joint_dropdown_items  = {};
		vector_t<editor_widget_reflection_dropdown_item_t> _part_dropdown_items	  = {};
		vector_t<string_t>								   _part_dropdown_names	  = {};
		vector_t<editor_widget_reflection_fold_state_t>	   _fold_states			  = {};
		string_t										   _asset_name			  = {};
		editor_world_handle_t							   _world				  = {};
		editor_asset_action_listener_handle_t			   _asset_action_listener = {};
		chunk_handle32_t								   _edit_previous_stream  = {};
		resource_handle_t								   _preview_skeleton	  = NULL_RESOURCE_HANDLE;
		resource_handle_t								   _simulation_material	  = NULL_RESOURCE_HANDLE;
		sid_t											   _ragdoll_guid		  = NULL_SID;
		ui::widget_id_t									   _left_pane			  = NULL_WIDGET;
		ui::widget_id_t									   _right_pane			  = NULL_WIDGET;
		ui::widget_id_t									   _right_scroll_area	  = NULL_WIDGET;
		ui::widget_id_t									   _right_content		  = NULL_WIDGET;
		ui::widget_id_t									   _part_list			  = NULL_WIDGET;
		ui::widget_id_t									   _footer				  = NULL_WIDGET;
		ui::widget_id_t									   _footer_status_label	  = NULL_WIDGET;
		ui::widget_id_t									   _footer_count_label	  = NULL_WIDGET;
		vec3f_t											   _drag_plane_point	  = vec3f_t::zero;
		vec3f_t											   _drag_plane_normal	  = vec3f_t::zero;
		entity_id_t										   _display_entity		  = NULL_ENTITY_ID;
		u32												   _selected_part		  = UINT32_MAX;
		f32												   _pane_split			  = 0.68f;
		bool											   _refresh_pending		  = false;
		bool											   _simulating			  = false;
		bool											   _show_mesh			  = true;
		bool											   _show_skeleton		  = false;
		bool											   _show_capsules		  = true;
		bool											   _show_limits			  = true;
		bool											   _hierarchy_focused	  = false;
		bool											   _edit_active			  = false;
	};
}
