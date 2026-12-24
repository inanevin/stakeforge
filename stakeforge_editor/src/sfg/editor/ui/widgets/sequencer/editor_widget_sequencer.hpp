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

#include "editor/ui/editor_action_menu_common.hpp"
#include "editor/ui/widgets/editor_split_border.hpp"
#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widgets_color_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include "editor/ui/widgets/editor_widgets_vec_fields.hpp"
#include "editor/ui/widgets/popups/editor_popup_resource.hpp"
#include "editor/world/editor_world_handle.hpp"

#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	class editor_world_sequence_controller_t;
	class world_t;
	struct editor_payload_t;
	struct reflected_field_t;

	namespace ui
	{
		class input_router_t;
		class paint_layer_t;
		class ui_context_t;
		class vg_canvas_t;
		struct key_event_t;
		enum class mouse_button_e : u8;
	}

	class SFG_EDITOR_API editor_widget_sequencer_t final
	{
	public:
		editor_widget_sequencer_t()											   = default;
		~editor_widget_sequencer_t()										   = default;
		editor_widget_sequencer_t(const editor_widget_sequencer_t&)			   = delete;
		editor_widget_sequencer_t& operator=(const editor_widget_sequencer_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();
		void serialize(nlohmann::json& j) const;
		void deserialize(const nlohmann::json& j);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_edit_world(editor_world_handle_t world);
		void set_active(bool active);
		void set_inspector_visible(bool visible);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

		inline editor_world_handle_t get_edit_world() const
		{
			return _edit_world;
		}

		inline bool is_active() const
		{
			return _active;
		}

		inline bool is_inspector_visible() const
		{
			return _inspector_visible;
		}

	private:
		enum class row_kind_e : u8
		{
			camera_cuts,
			events,
			slot_header,
			track,
		};

		enum class context_menu_kind_e : u8
		{
			none,
			add_track,
			keyframe,
			camera_cut,
			event,
		};

		enum class scale_handle_e : u8
		{
			none,
			left,
			right,
		};

		struct player_option_t
		{
			string_t	label		  = {};
			entity_id_t entity		  = NULL_ENTITY_ID;
			sid_t		sequence_guid = NULL_SID;
		};

		struct row_t
		{
			editor_widget_sequencer_t* owner	   = nullptr;
			ui::widget_id_t			   left_root   = NULL_WIDGET;
			ui::widget_id_t			   right_root  = NULL_WIDGET;
			ui::widget_id_t			   fold_icon   = NULL_WIDGET;
			ui::widget_id_t			   solo_btn	   = NULL_WIDGET;
			ui::widget_id_t			   mute_btn	   = NULL_WIDGET;
			ui::widget_id_t			   action_btn  = NULL_WIDGET;
			ui::widget_id_t			   remove_btn  = NULL_WIDGET;
			u32						   row_index   = 0;
			u32						   track_index = UINT32_MAX;
			u16						   slot_index  = UINT16_MAX;
			row_kind_e				   kind		   = row_kind_e::track;
			bool					   is_alt	   = false;
		};

		struct selected_key_t
		{
			u32 track_index = UINT32_MAX;
			u32 key_index	= UINT32_MAX;

			bool operator==(const selected_key_t&) const = default;
		};

		struct copied_key_t
		{
			sequence_key_t key		   = {};
			f32			   time_offset = 0.0f;
			u32			   track_index = UINT32_MAX;
		};

		struct copied_cut_t
		{
			sequence_camera_cut_t cut		  = {};
			f32					  time_offset = 0.0f;
		};

		struct copied_event_t
		{
			sequence_event_t event		 = {};
			f32				 time_offset = 0.0f;
		};

		struct add_track_option_t
		{
			string_t			  label										= {};
			sid_t				  component_type_id							= NULL_SID;
			sid_t				  resource_sub_type_id						= NULL_SID;
			sid_t				  field_path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
			u8					  field_path_depth							= 0;
			sequence_track_kind_e kind										= sequence_track_kind_e::reflected_property;
			sequence_value_type_e value_type								= sequence_value_type_e::invalid;
		};

		struct camera_menu_option_t
		{
			string_t	label  = {};
			entity_id_t entity = NULL_ENTITY_ID;
			u16			slot   = SEQUENCE_CAMERA_CUT_NONE_SLOT;
		};

		// player controls
		void	 refresh_players();
		void	 sync_controller();
		world_t* get_world() const;

		// ui rebuild & sync
		void rebuild_rows();
		void clear_rows();
		void create_row_widgets(row_t& row);
		void update_timecode_label();
		void apply_split();
		void refresh_inspector();
		void jump_to_adjacent_key(bool next);
		void update_timeline_content_width();
		void clear_selection();
		u32	 get_total_selection_count() const;
		bool get_selection_time_bounds(f32& out_min_t, f32& out_max_t) const;
		void begin_selection_drag(f32 start_local_x, f32 anchor_initial_time);
		void sort_and_remap_selection();
		void select_all_visible();
		void delete_selected_keys();
		void copy_selected_keys();
		void paste_copied_keys();
		void duplicate_selected_keys();
		void frame_all_timeline();
		void begin_timeline_pan(const vec2f_t& screen_pos);
		void update_timeline_pan(const vec2f_t& screen_pos);
		void end_timeline_pan();
		void handle_timeline_wheel(f32 delta);
		void handle_timeline_key(const ui::key_event_t& ev);
		f32	 snap_drag_time(f32 raw_time, bool clamp_to_duration, bool exclude_selection, bool include_playhead, bool include_duration, u32 exclude_edge_track, u32 exclude_edge_key, bool& out_snapped_to_element) const;
		f32	 time_to_local_x(f32 time) const;
		f32	 local_x_to_time(f32 local_x) const;

		// menus & popups
		void open_add_track_menu(u16 slot_index, const vec2f_t& pos);
		void open_keyframe_context_menu(u32 track_index, u32 key_index, const vec2f_t& pos);
		void open_camera_cut_context_menu(u32 cut_index, f32 click_time, const vec2f_t& pos);
		void open_event_context_menu(u32 event_index, f32 click_time, const vec2f_t& pos);
		void open_resource_picker_for_key(u32 track_index, u32 key_index);
		void close_context_menu();

		// hit testing
		bool		   hit_test_track_key(u32 track_index, const vec2f_t& local_pos, u32& out_key_index) const;
		bool		   hit_test_clip_right_edge(u32 track_index, const vec2f_t& local_pos, u32& out_key_index) const;
		u32			   hit_test_camera_cut(const vec2f_t& local_pos) const;
		u32			   hit_test_event(const vec2f_t& local_pos) const;
		bool		   is_key_selected(u32 track_index, u32 key_index) const;
		bool		   is_cut_selected(u32 cut_index) const;
		bool		   is_event_selected(u32 event_index) const;
		bool		   is_over_duration_notch(f32 local_x) const;
		scale_handle_e hit_test_selection_scale_handle(f32 local_x) const;

		// static callbacks
		static void		   on_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void		   on_split_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_inspector_split_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_inspector_toggled(bool toggled, void* user_data);
		static void		   on_inspector_edit_begin(void* user_data);
		static void		   on_inspector_cut_time_edited(void* user_data);
		static void		   on_inspector_cut_time_submitted(void* user_data);
		static void		   on_inspector_cut_blend_dur_edited(void* user_data);
		static void		   on_inspector_cut_blend_dur_submitted(void* user_data);
		static u16		   on_inspector_cut_ease_selected(void* user_data);
		static void		   on_inspector_cut_ease_pressed(u16 value, void* user_data);
		static void		   on_inspector_event_name_submitted(void* user_data);
		static void		   on_inspector_event_time_edited(void* user_data);
		static void		   on_inspector_event_time_submitted(void* user_data);
		static u16		   on_inspector_event_param_type_selected(void* user_data);
		static void		   on_inspector_event_param_type_pressed(u16 value, void* user_data);
		static void		   on_inspector_event_param_bool_submitted(void* user_data);
		static void		   on_inspector_event_param_f32_edited(void* user_data);
		static void		   on_inspector_event_param_f32_submitted(void* user_data);
		static void		   on_inspector_event_param_u32_edited(void* user_data);
		static void		   on_inspector_event_param_u32_submitted(void* user_data);
		static void		   on_inspector_event_param_str_submitted(void* user_data);
		static void		   on_inspector_anim_ref_submitted(void* user_data);
		static void		   on_inspector_anim_time_edited(void* user_data);
		static void		   on_inspector_anim_time_submitted(void* user_data);
		static void		   on_inspector_anim_dur_edited(void* user_data);
		static void		   on_inspector_anim_dur_submitted(void* user_data);
		static void		   on_inspector_anim_dur_reset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_inspector_anim_speed_edited(void* user_data);
		static void		   on_inspector_anim_speed_submitted(void* user_data);
		static void		   on_inspector_anim_blend_in_edited(void* user_data);
		static void		   on_inspector_anim_blend_in_submitted(void* user_data);
		static void		   on_inspector_anim_blend_out_edited(void* user_data);
		static void		   on_inspector_anim_blend_out_submitted(void* user_data);
		static void		   on_inspector_anim_trim_edited(void* user_data);
		static void		   on_inspector_anim_trim_submitted(void* user_data);
		static void		   on_inspector_anim_loop_submitted(void* user_data);
		static void		   on_inspector_anim_inplace_submitted(void* user_data);
		static void		   on_inspector_key_time_edited(void* user_data);
		static void		   on_inspector_key_time_submitted(void* user_data);
		static u16		   on_inspector_key_ease_selected(void* user_data);
		static void		   on_inspector_key_ease_pressed(u16 value, void* user_data);
		static void		   on_inspector_key_spline_submitted(void* user_data);
		static void		   on_inspector_key_audio_dur_edited(void* user_data);
		static void		   on_inspector_key_audio_dur_submitted(void* user_data);
		static void		   on_inspector_key_audio_dur_reset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_inspector_key_audio_vol_edited(void* user_data);
		static void		   on_inspector_key_audio_vol_submitted(void* user_data);
		static void		   on_inspector_key_audio_pitch_edited(void* user_data);
		static void		   on_inspector_key_audio_pitch_submitted(void* user_data);
		static u16		   on_inspector_key_look_at_target_selected(void* user_data);
		static void		   on_inspector_key_look_at_target_pressed(u16 value, void* user_data);
		static void		   on_inspector_key_look_at_weight_edited(void* user_data);
		static void		   on_inspector_key_look_at_weight_submitted(void* user_data);
		static u16		   on_inspector_key_particle_action_selected(void* user_data);
		static void		   on_inspector_key_particle_action_pressed(u16 value, void* user_data);
		static void		   on_inspector_key_ref_submitted(void* user_data);
		static void		   on_inspector_key_bool_submitted(void* user_data);
		static void		   on_inspector_key_f32_edited(void* user_data);
		static void		   on_inspector_key_f32_submitted(void* user_data);
		static void		   on_inspector_key_i32_edited(void* user_data);
		static void		   on_inspector_key_i32_submitted(void* user_data);
		static void		   on_inspector_key_u32_edited(void* user_data);
		static void		   on_inspector_key_u32_submitted(void* user_data);
		static void		   on_inspector_key_vec2_edited(void* user_data);
		static void		   on_inspector_key_vec2_submitted(void* user_data);
		static void		   on_inspector_key_vec3_edited(void* user_data);
		static void		   on_inspector_key_vec3_submitted(void* user_data);
		static void		   on_inspector_key_vec4_edited(void* user_data);
		static void		   on_inspector_key_vec4_submitted(void* user_data);
		static void		   on_inspector_key_quat_edited(void* user_data);
		static void		   on_inspector_key_quat_submitted(void* user_data);
		static void		   on_inspector_key_color_edited(void* user_data);
		static void		   on_inspector_key_color_submitted(void* user_data);
		static void		   on_inspector_key_set_live_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_inspector_batch_begin(void* user_data);
		static void		   on_inspector_batch_scale_edited(void* user_data);
		static void		   on_inspector_batch_scale_submitted(void* user_data);
		static void		   on_inspector_batch_shift_edited(void* user_data);
		static void		   on_inspector_batch_shift_submitted(void* user_data);
		static void		   on_inspector_batch_reverse_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_search_edited(void* user_data);
		static void		   on_search_clear_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static u16		   on_player_selected(void* user_data);
		static void		   on_player_pressed(u16 value, void* user_data);
		static const char* on_player_build_title(u64 value, void* user_data);
		static void		   on_player_dropdown_open(editor_dropdown_t& dropdown, void* user_data);
		static void		   on_new_sequence_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_add_selected_entity_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_jump_start_clicked(bool toggled, void* user_data);
		static void		   on_prev_key_clicked(bool toggled, void* user_data);
		static void		   on_play_toggled(bool toggled, void* user_data);
		static void		   on_next_key_clicked(bool toggled, void* user_data);
		static void		   on_loop_toggled(bool toggled, void* user_data);
		static void		   on_snap_toggled(bool toggled, void* user_data);
		static void		   on_auto_key_toggled(bool toggled, void* user_data);
		static void		   on_pilot_cam_toggled(bool toggled, void* user_data);
		static void		   on_zoom_in_clicked(bool toggled, void* user_data);
		static void		   on_zoom_out_clicked(bool toggled, void* user_data);
		static void		   on_duration_label_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_fps_label_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_duration_submitted(const char* value, void* user_data);
		static void		   on_fps_submitted(const char* value, void* user_data);
		static void		   on_row_left_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_row_solo_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_row_mute_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_row_action_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_row_remove_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_right_body_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_right_body_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_right_body_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_ruler_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_ruler_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_ruler_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_ruler_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_ruler_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_lane_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_lane_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_lane_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_lane_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_lane_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);
		static void		   on_lane_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void		   on_left_pane_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void		   on_left_row_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void		   on_timeline_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void		   on_row_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data);
		static void		   on_timeline_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void		   on_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void		   on_context_menu_command(u16 command, void* user_data);
		static void		   on_context_menu_closed(void* user_data);
		static void		   on_resource_picker_selected(sid_t guid, void* user_data);
		static void		   on_resource_picker_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void		   on_resource_picker_uninstall(ui::ui_context_t& ui, void* user_data);
		static bool		   on_payload_drop(const editor_payload_t& payload, void* user_data);
		static void		   draw_ruler(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void		   draw_row_lane(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void		   draw_playhead_overlay(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);

	private:
		editor_world_sequence_controller_t*		_controller															 = nullptr;
		u64										_last_model_revision												 = 0;
		u64										_last_visual_revision												 = 0;
		char									_inspector_event_name_buf[SEQUENCE_EVENT_NAME_CAPACITY]				 = {};
		char									_inspector_event_param_str_buf[SEQUENCE_EVENT_PARAM_STRING_CAPACITY] = {};
		char									_inspector_anim_dur_reset_tooltip[64]								 = {};
		char									_inspector_audio_dur_reset_tooltip[64]								 = {};
		vector_t<player_option_t>				_player_options														 = {};
		vector_t<editor_dropdown_item_t>		_player_dropdown_items												 = {};
		vector_t<row_t>							_rows																 = {};
		vector_t<u8>							_slot_expanded														 = {};
		string_t								_search_filter														 = {};
		vector_t<selected_key_t>				_selected_keys														 = {};
		vector_t<u32>							_selected_cuts														 = {};
		vector_t<u32>							_selected_events													 = {};
		vector_t<selected_key_t>				_marquee_base_selection												 = {};
		vector_t<u32>							_marquee_base_cuts													 = {};
		vector_t<u32>							_marquee_base_events												 = {};
		vector_t<copied_key_t>					_copied_keys														 = {};
		vector_t<copied_cut_t>					_copied_cuts														 = {};
		vector_t<copied_event_t>				_copied_events														 = {};
		vector_t<f32>							_drag_initial_times													 = {};
		vector_t<f32>							_drag_initial_cut_times												 = {};
		vector_t<f32>							_drag_initial_event_times											 = {};
		vector_t<f32>							_inspector_batch_key_times											 = {};
		vector_t<f32>							_inspector_batch_cut_times											 = {};
		vector_t<f32>							_inspector_batch_event_times										 = {};
		vector_t<add_track_option_t>			_menu_add_track_options												 = {};
		vector_t<camera_menu_option_t>			_menu_camera_options												 = {};
		vector_t<editor_action_menu_row_desc_t> _menu_root_rows														 = {};
		vector_t<editor_action_menu_row_desc_t> _menu_child_rows													 = {};
		editor_dropdown_t						_player_dropdown													 = {};
		editor_widget_button_t					_new_sequence_button												 = {};
		editor_widget_button_t					_add_entity_button													 = {};
		editor_icon_button_t					_jump_start_button													 = {};
		editor_icon_button_t					_prev_key_button													 = {};
		editor_icon_button_t					_play_button														 = {};
		editor_icon_button_t					_next_key_button													 = {};
		editor_icon_button_t					_loop_button														 = {};
		editor_icon_button_t					_snap_button														 = {};
		editor_icon_button_t					_auto_key_button													 = {};
		editor_icon_button_t					_pilot_cam_button													 = {};
		editor_icon_button_t					_zoom_out_button													 = {};
		editor_icon_button_t					_zoom_in_button														 = {};
		editor_icon_button_t					_inspector_toggle_button											 = {};
		editor_split_border_t					_split_border														 = {};
		editor_split_border_t					_inspector_split_border												 = {};
		editor_scrollbar_t						_right_scrollbar													 = {};
		editor_input_field_t					_inspector_cut_time_input											 = {};
		editor_input_field_t					_inspector_cut_blend_dur_input										 = {};
		editor_dropdown_t						_inspector_cut_ease_dropdown										 = {};
		editor_input_field_t					_inspector_event_name_input											 = {};
		editor_input_field_t					_inspector_event_time_input											 = {};
		editor_dropdown_t						_inspector_event_param_type_dropdown								 = {};
		editor_checkbox_t						_inspector_event_param_bool_checkbox								 = {};
		editor_input_field_t					_inspector_event_param_f32_input									 = {};
		editor_input_field_t					_inspector_event_param_u32_input									 = {};
		editor_input_field_t					_inspector_event_param_str_input									 = {};
		editor_widget_reference_t				_inspector_anim_ref													 = {};
		editor_input_field_t					_inspector_anim_time_input											 = {};
		editor_input_field_t					_inspector_anim_dur_input											 = {};
		editor_input_field_t					_inspector_anim_speed_input											 = {};
		editor_input_field_t					_inspector_anim_blend_in_input										 = {};
		editor_input_field_t					_inspector_anim_blend_out_input										 = {};
		editor_input_field_t					_inspector_anim_trim_input											 = {};
		editor_checkbox_t						_inspector_anim_loop_checkbox										 = {};
		editor_checkbox_t						_inspector_anim_inplace_checkbox									 = {};
		vector_t<editor_dropdown_item_t>		_inspector_look_at_target_items										 = {};
		vector_t<string_t>						_inspector_look_at_target_labels									 = {};
		editor_input_field_t					_inspector_key_time_input											 = {};
		editor_dropdown_t						_inspector_key_ease_dropdown										 = {};
		editor_checkbox_t						_inspector_key_spline_checkbox										 = {};
		editor_input_field_t					_inspector_key_audio_dur_input										 = {};
		editor_input_field_t					_inspector_key_audio_vol_input										 = {};
		editor_input_field_t					_inspector_key_audio_pitch_input									 = {};
		editor_dropdown_t						_inspector_key_look_at_target_dropdown								 = {};
		editor_input_field_t					_inspector_key_look_at_weight_input									 = {};
		editor_dropdown_t						_inspector_key_particle_action_dropdown								 = {};
		editor_widget_reference_t				_inspector_key_ref													 = {};
		editor_checkbox_t						_inspector_key_bool_checkbox										 = {};
		editor_input_field_t					_inspector_key_f32_input											 = {};
		editor_input_field_t					_inspector_key_i32_input											 = {};
		editor_input_field_t					_inspector_key_u32_input											 = {};
		editor_vec2_field_t						_inspector_key_vec2_field											 = {};
		editor_vec3_field_t						_inspector_key_vec3_field											 = {};
		editor_vec4_field_t						_inspector_key_vec4_field											 = {};
		editor_quat_field_t						_inspector_key_quat_field											 = {};
		editor_color_field_t					_inspector_key_color_field											 = {};
		editor_widget_button_t					_inspector_key_live_button											 = {};
		editor_input_field_t					_inspector_batch_scale_input										 = {};
		editor_input_field_t					_inspector_batch_shift_input										 = {};
		editor_widget_button_t					_inspector_batch_reverse_button										 = {};
		editor_input_field_t					_search_input														 = {};
		editor_popup_resource_t					_resource_picker													 = {};
		ui::ui_context_t*						_ui																	 = nullptr;
		editor_world_handle_t					_edit_world															 = {};
		sid_t									_picker_resource_sub_type											 = NULL_SID;
		u64										_inspector_anim_resource_value										 = NULL_RESOURCE_HANDLE;
		u64										_inspector_key_resource_value										 = NULL_RESOURCE_HANDLE;
		ui::widget_id_t							_root																 = NULL_WIDGET;
		ui::widget_id_t							_toolbar															 = NULL_WIDGET;
		ui::widget_id_t							_timecode_label														 = NULL_WIDGET;
		ui::widget_id_t							_frame_label														 = NULL_WIDGET;
		ui::widget_id_t							_fps_label															 = NULL_WIDGET;
		ui::widget_id_t							_body																 = NULL_WIDGET;
		ui::widget_id_t							_left_pane															 = NULL_WIDGET;
		ui::widget_id_t							_left_header														 = NULL_WIDGET;
		ui::widget_id_t							_search_clear_btn													 = NULL_WIDGET;
		ui::widget_id_t							_left_body															 = NULL_WIDGET;
		ui::widget_id_t							_right_pane															 = NULL_WIDGET;
		ui::widget_id_t							_ruler																 = NULL_WIDGET;
		ui::widget_id_t							_right_body															 = NULL_WIDGET;
		ui::widget_id_t							_right_content														 = NULL_WIDGET;
		ui::widget_id_t							_playhead_overlay													 = NULL_WIDGET;
		ui::widget_id_t							_empty_label														 = NULL_WIDGET;
		ui::widget_id_t							_inspector_pane														 = NULL_WIDGET;
		ui::widget_id_t							_inspector_header													 = NULL_WIDGET;
		ui::widget_id_t							_inspector_body														 = NULL_WIDGET;
		ui::widget_id_t							_inspector_empty_label												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_cut_section												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_cut_title												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_event_section											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_event_title												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_event_param_bool_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_event_param_f32_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_event_param_u32_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_event_param_str_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_anim_section												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_anim_title												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_anim_dur_reset_btn										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_section												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_title												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_time_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_ease_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_spline_row											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_audio_dur_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_audio_dur_reset_btn									 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_audio_vol_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_audio_pitch_row										 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_look_at_target_row									 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_look_at_weight_row									 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_particle_action_row									 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_ref_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_ref_label											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_bool_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_bool_label											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_f32_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_i32_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_u32_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_u32_label											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_vec2_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_vec3_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_vec3_label											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_vec4_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_quat_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_color_row											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_key_live_row												 = NULL_WIDGET;
		ui::widget_id_t							_inspector_batch_scale_row											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_batch_shift_row											 = NULL_WIDGET;
		ui::widget_id_t							_inspector_batch_reverse_row										 = NULL_WIDGET;
		color_t									_inspector_key_color_value											 = color_t::white;
		quat_t									_inspector_key_quat_value											 = quat_t::identity;
		vec4f_t									_inspector_key_vec4_value											 = vec4f_t::zero;
		vec3f_t									_inspector_key_vec3_value											 = vec3f_t::zero;
		vec2f_t									_inspector_key_vec2_value											 = vec2f_t::zero;
		vec2f_t									_pan_start_mouse													 = vec2f_t::zero;
		vec2f_t									_pan_start_scroll													 = vec2f_t::zero;
		vec2f_t									_marquee_start_screen												 = vec2f_t::zero;
		vec2f_t									_marquee_curr_screen												 = vec2f_t::zero;
		f32										_split_ratio														 = 0.27f;
		f32										_inspector_split_ratio												 = 0.22f;
		f32										_inspector_cut_time_value											 = 0.0f;
		f32										_inspector_cut_blend_dur_value										 = 0.0f;
		f32										_inspector_event_time_value											 = 0.0f;
		f32										_inspector_event_param_f32_value									 = 0.0f;
		f32										_inspector_anim_time_value											 = 0.0f;
		f32										_inspector_anim_dur_value											 = 1.0f;
		f32										_inspector_anim_speed_value											 = 1.0f;
		f32										_inspector_anim_blend_in_value										 = 0.0f;
		f32										_inspector_anim_blend_out_value										 = 0.0f;
		f32										_inspector_anim_trim_value											 = 0.0f;
		f32										_inspector_key_time_value											 = 0.0f;
		f32										_inspector_key_audio_dur_value										 = 0.75f;
		f32										_inspector_key_audio_vol_value										 = 1.0f;
		f32										_inspector_key_audio_pitch_value									 = 1.0f;
		f32										_inspector_key_look_at_weight_value									 = 1.0f;
		f32										_inspector_key_f32_value											 = 0.0f;
		i32										_inspector_key_i32_value											 = 0;
		u32										_inspector_key_u32_value											 = 0;
		u32										_inspector_event_param_u32_value									 = 0;
		f32										_pixels_per_second													 = 120.0f;
		f32										_drag_start_x														 = 0.0f;
		f32										_drag_anchor_initial_time											 = 0.0f;
		f32										_drag_indicator_time												 = 0.0f;
		f32										_drag_edge_initial_dur												 = 0.0f;
		f32										_scale_anchor_time													 = 0.0f;
		f32										_scale_initial_span													 = 0.0f;
		f32										_scale_current_factor												 = 1.0f;
		f32										_inspector_batch_scale_value										 = 1.0f;
		f32										_inspector_batch_shift_value										 = 0.0f;
		f32										_inspector_batch_anchor_time										 = 0.0f;
		f32										_menu_click_time													 = 0.0f;
		u32										_selected_player_index												 = 0;
		u32										_drag_edge_track													 = UINT32_MAX;
		u32										_drag_edge_key														 = UINT32_MAX;
		u32										_menu_track_index													 = UINT32_MAX;
		u32										_menu_key_index														 = UINT32_MAX;
		u32										_menu_cut_index														 = UINT32_MAX;
		u32										_menu_event_index													 = UINT32_MAX;
		u32										_picker_track_index													 = UINT32_MAX;
		u32										_picker_key_index													 = UINT32_MAX;
		u16										_menu_slot_index													 = UINT16_MAX;
		context_menu_kind_e						_menu_kind															 = context_menu_kind_e::none;
		scale_handle_e							_hover_scale_handle													 = scale_handle_e::none;
		scale_handle_e							_drag_scale_handle													 = scale_handle_e::none;
		u8										_inspector_event_param_bool_value									 = 0;
		u8										_inspector_anim_loop_value											 = 0;
		u8										_inspector_anim_inplace_value										 = 0;
		u8										_inspector_key_spline_value											 = 0;
		u8										_inspector_key_bool_value											 = 0;
		bool									_active																 = false;
		bool									_scrubbing															 = false;
		bool									_dragging_duration													 = false;
		bool									_hovering_duration_notch											 = false;
		bool									_dragging_keys														 = false;
		bool									_dragging_clip_edge													 = false;
		bool									_drag_edge_snapped_cycle											 = false;
		bool									_drag_snapped_to_element											 = false;
		bool									_hovering_clip_edge													 = false;
		bool									_drag_moved															 = false;
		bool									_panning															 = false;
		bool									_marquee_selecting													 = false;
		bool									_marquee_additive													 = false;
		bool									_context_menu_open													 = false;
		bool									_inspector_visible													 = true;
	};
}
