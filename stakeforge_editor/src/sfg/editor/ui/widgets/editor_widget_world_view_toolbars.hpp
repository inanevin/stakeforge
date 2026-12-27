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

#include "editor/ui/widgets/popups/editor_popup_transform_tools.hpp"
#include "editor/ui/widgets/popups/editor_popup_world_view_settings.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/world/editor_world_handle.hpp"

namespace sfg
{
	class editor_world_t;
	enum class editor_transform_control_type_e : u8;
	enum class editor_world_view_e : u8;

	struct editor_world_view_ragdoll_callbacks_t
	{
		void (*on_simulate)(void* user_data)					   = nullptr;
		void (*on_reset)(void* user_data)						   = nullptr;
		void (*on_mesh_toggled)(bool enabled, void* user_data)	   = nullptr;
		void (*on_skeleton_toggled)(bool enabled, void* user_data) = nullptr;
		void (*on_capsules_toggled)(bool enabled, void* user_data) = nullptr;
		void (*on_limits_toggled)(bool enabled, void* user_data)   = nullptr;
		void* user_data											   = nullptr;
	};

	struct editor_world_view_ragdoll_state_t
	{
		bool simulate_enabled = false;
		bool reset_enabled	  = false;
		bool show_mesh		  = true;
		bool show_skeleton	  = false;
		bool show_capsules	  = true;
		bool show_limits	  = true;
	};

	class SFG_EDITOR_API editor_widget_world_view_toolbars_t final
	{
	public:
		editor_widget_world_view_toolbars_t()													   = default;
		~editor_widget_world_view_toolbars_t()													   = default;
		editor_widget_world_view_toolbars_t(const editor_widget_world_view_toolbars_t&)			   = delete;
		editor_widget_world_view_toolbars_t& operator=(const editor_widget_world_view_toolbars_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_edit_world(editor_world_handle_t world, editor_world_edit_type_e edit_type);
		void set_ragdoll_callbacks(const editor_world_view_ragdoll_callbacks_t& callbacks);
		void set_ragdoll_state(const editor_world_view_ragdoll_state_t& state);
		void set_sequencer_callback(void (*on_toggled)(bool enabled, void* user_data), void* user_data);
		void set_sequencer_toggled(bool enabled);
		void set_transform_control_type(editor_transform_control_type_e type);
		void toggle_transform_locality();
		void toggle_transform_pivot();
		void toggle_transform_snapping();
		void toggle_wireframe();
		void toggle_game_view();
		void refresh();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		struct transform_button_data_t
		{
			editor_widget_world_view_toolbars_t* toolbar = nullptr;
			editor_transform_control_type_e		 type	 = {};
		};

		struct shading_button_data_t
		{
			editor_widget_world_view_toolbars_t* toolbar = nullptr;
			editor_world_view_e					 view	 = {};
		};

		void save_editor_settings();
		void refresh_particle_controls(const editor_world_t* editor_world);
		void reset_selected_emitters(bool play);

		static void		   on_transform_control_toggled(bool toggled, void* user_data);
		static void		   on_shading_toggled(bool toggled, void* user_data);
		static u16		   on_ambient_selected(void* user_data);
		static void		   on_ambient_pressed(u16 value, void* user_data);
		static const char* on_ambient_build_title(u64 value, void* user_data);
		static void		   on_wireframe_toggled(bool toggled, void* user_data);
		static u16		   on_debug_view_selected(void* user_data);
		static void		   on_debug_view_pressed(u16 value, void* user_data);
		static const char* on_debug_view_build_title(u64 value, void* user_data);
		static void		   on_game_view_toggled(bool toggled, void* user_data);
		static void		   on_reset_camera_pressed(bool toggled, void* user_data);
		static void		   on_shading_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void		   on_settings_pressed(bool toggled, void* user_data);
		static void		   on_settings_edit_submitted(void* user_data);
		static void		   on_settings_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void		   on_settings_popup_uninstall(ui::ui_context_t& ui, void* user_data);
		static void		   on_transform_tools_pressed(bool toggled, void* user_data);
		static void		   on_blockout_toggled(bool toggled, void* user_data);
		static void		   on_transform_tools_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void		   on_transform_tools_popup_uninstall(ui::ui_context_t& ui, void* user_data);
		static void		   on_locality_toggled(bool toggled, void* user_data);
		static void		   on_pivot_toggled(bool toggled, void* user_data);
		static void		   on_snapping_toggled(bool toggled, void* user_data);
		static void		   on_grid_toggled(bool toggled, void* user_data);
		static void		   on_bounding_boxes_toggled(bool toggled, void* user_data);
		static void		   on_physics_debug_toggled(bool toggled, void* user_data);
		static void		   on_perf_metrics_toggled(bool toggled, void* user_data);
		static u16		   on_framing_aspect_selected(void* user_data);
		static void		   on_framing_aspect_pressed(u16 value, void* user_data);
		static const char* on_framing_aspect_build_title(u64 value, void* user_data);
		static void		   on_framing_guides_pressed(bool toggled, void* user_data);
		static void		   on_framing_guides_edited(void* user_data);
		static void		   on_framing_guides_edit_submitted(void* user_data);
		static void		   on_framing_guides_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void		   on_framing_guides_popup_uninstall(ui::ui_context_t& ui, void* user_data);
		static void		   on_sequencer_toggled(bool toggled, void* user_data);
		static void		   on_ragdoll_simulate_pressed(bool toggled, void* user_data);
		static void		   on_ragdoll_reset_pressed(bool toggled, void* user_data);
		static void		   on_ragdoll_mesh_toggled(bool toggled, void* user_data);
		static void		   on_ragdoll_skeleton_toggled(bool toggled, void* user_data);
		static void		   on_ragdoll_capsules_toggled(bool toggled, void* user_data);
		static void		   on_ragdoll_limits_toggled(bool toggled, void* user_data);

	private:
		editor_popup_world_view_settings_t	  _settings_popup			   = {};
		editor_widget_reflection_t			  _framing_guides_reflection   = {};
		editor_popup_transform_tools_t		  _transform_tools_popup	   = {};
		editor_transform_tools_state_t		  _transform_tools_state	   = {};
		editor_dropdown_t					  _ambient_dropdown			   = {};
		editor_dropdown_t					  _debug_view_dropdown		   = {};
		editor_dropdown_t					  _framing_aspect_dropdown	   = {};
		editor_icon_button_t				  _transform_buttons[3]		   = {};
		editor_icon_button_t				  _shading_buttons[2]		   = {};
		editor_icon_button_t				  _wireframe_button			   = {};
		editor_icon_button_t				  _settings_button			   = {};
		editor_icon_button_t				  _perf_metrics_button		   = {};
		editor_icon_button_t				  _framing_guides_button	   = {};
		editor_icon_button_t				  _sequencer_button			   = {};
		editor_icon_button_t				  _locality_button			   = {};
		editor_icon_button_t				  _pivot_button				   = {};
		editor_icon_button_t				  _snapping_button			   = {};
		editor_icon_button_t				  _transform_tools_button	   = {};
		editor_icon_button_t				  _blockout_button			   = {};
		editor_icon_button_t				  _grid_button				   = {};
		editor_icon_button_t				  _bounding_boxes_button	   = {};
		editor_icon_button_t				  _physics_debug_button		   = {};
		editor_icon_button_t				  _game_view_button			   = {};
		editor_icon_button_t				  _reset_camera_button		   = {};
		editor_icon_button_t				  _particle_play_button		   = {};
		editor_icon_button_t				  _particle_reset_button	   = {};
		editor_icon_button_t				  _ragdoll_simulate_button	   = {};
		editor_icon_button_t				  _ragdoll_reset_button		   = {};
		editor_icon_button_t				  _ragdoll_mesh_button		   = {};
		editor_icon_button_t				  _ragdoll_skeleton_button	   = {};
		editor_icon_button_t				  _ragdoll_capsules_button	   = {};
		editor_icon_button_t				  _ragdoll_limits_button	   = {};
		editor_world_view_ragdoll_callbacks_t _ragdoll_callbacks		   = {};
		void (*_on_sequencer_toggled)(bool enabled, void* user_data)	   = nullptr;
		void*							   _sequencer_user_data			   = nullptr;
		transform_button_data_t			   _transform_button_data[3]	   = {};
		shading_button_data_t			   _shading_button_data[2]		   = {};
		ui::ui_context_t*				   _ui							   = nullptr;
		editor_world_handle_t			   _edit_world					   = {};
		u32								   _particle_selection_generation  = 0;
		u32								   _particle_command_generation	   = 0;
		u32								   _particle_visibility_generation = 0;
		ui::widget_id_t					   _root						   = NULL_WIDGET;
		ui::widget_id_t					   _bar							   = NULL_WIDGET;
		ui::widget_id_t					   _left_group					   = NULL_WIDGET;
		ui::widget_id_t					   _right_group					   = NULL_WIDGET;
		ui::widget_id_t					   _transform_divider			   = NULL_WIDGET;
		ui::widget_id_t					   _controls_divider			   = NULL_WIDGET;
		ui::widget_id_t					   _shading_divider				   = NULL_WIDGET;
		ui::widget_id_t					   _particle_divider			   = NULL_WIDGET;
		ui::widget_id_t					   _ragdoll_sim_divider			   = NULL_WIDGET;
		ui::widget_id_t					   _ragdoll_debug_divider		   = NULL_WIDGET;
		ui::widget_id_t					   _framing_guides_popup_root	   = NULL_WIDGET;
		ui::widget_id_t					   _bottom_divider				   = NULL_WIDGET;
		editor_world_edit_type_e		   _edit_type					   = editor_world_edit_type_e::full_control;
		editor_world_preview_environment_e _last_preview_environment	   = editor_world_preview_environment_e::dark;
	};
}
