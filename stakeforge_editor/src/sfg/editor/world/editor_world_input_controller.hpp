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

#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class editor_world_t;
	struct editor_payload_t;
	struct editor_world_camera_input_t;
	struct editor_world_folder_tag_t;
	struct window_event_t;
	struct window_runtime_t;

	using editor_world_folder_handle_t = pool_handle_t<u32, editor_world_folder_tag_t>;

	enum class editor_world_input_pointer_button_e : u8
	{
		left,
		right,
	};

	struct editor_world_pointer_drag_callbacks_t
	{
		bool (*begin)(const vec2f_t& relative_position, void* user_data)  = nullptr;
		void (*update)(const vec2f_t& relative_position, void* user_data) = nullptr;
		void (*end)(void* user_data)									  = nullptr;
		void* user_data													  = nullptr;
	};

	using editor_world_toast_fn = void (*)(const char* text, f32 hold_seconds, void* user_data);

	class SFG_EDITOR_API editor_world_input_controller_t final
	{
	public:
		editor_world_input_controller_t()												   = default;
		~editor_world_input_controller_t()												   = default;
		editor_world_input_controller_t(const editor_world_input_controller_t&)			   = delete;
		editor_world_input_controller_t& operator=(const editor_world_input_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(editor_world_t& world, editor_world_handle_t handle);
		void uninit();
		void deactivate();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void tick(const vec2f_t& relative_position, bool hovered);
		void pointer_press(const vec2f_t& relative_position, editor_world_input_pointer_button_e button);
		void pointer_release(const vec2f_t& relative_position, editor_world_input_pointer_button_e button, bool hovered);
		void pointer_hover_move(const vec2f_t& relative_position);
		void pointer_hover_exit();
		void pointer_drag(const vec2f_t& relative_position);
		void cancel_pointer_drag();
		void cancel_box_select();
		void focus_lost();
		bool key_press(u16 key);
		void wheel(f32 delta);
		void toggle_entity_enabled(entity_id_t entity, bool recurse_children = true);
		void toggle_folder_enabled(editor_world_folder_handle_t folder);
		void toggle_entity_locked(entity_id_t entity, bool recurse_children = true);
		void toggle_folder_locked(editor_world_folder_handle_t folder);
		void payload_hover(const editor_payload_t& payload, const vec2f_t& relative_position);
		void payload_hover_end();
		bool payload_drop(const editor_payload_t& payload, const vec2f_t& relative_position);
		/// <summary>Handles viewport placement shortcuts while dragging an asset or drawing a brush.</summary>
		bool		placement_event(const window_event_t& ev);
		static bool on_window_event(window_runtime_t& runtime, const window_event_t& ev);
		static void reset_camera_input(window_runtime_t& runtime);

		void set_pointer_drag_callbacks(const editor_world_pointer_drag_callbacks_t& callbacks)
		{
			_drag_callbacks = callbacks;
		}

		void set_toast_callback(editor_world_toast_fn fn, void* user_data)
		{
			_toast_fn		 = fn;
			_toast_user_data = user_data;
		}

		void show_toast(const char* text, f32 hold_seconds = 1.4f) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline u32 get_visibility_generation() const
		{
			return _visibility_generation;
		}

		inline bool is_box_select_active() const
		{
			return _box_select_active;
		}

		inline const vec2f_t& get_box_select_start() const
		{
			return _box_select_start;
		}

		inline const vec2f_t& get_box_select_current() const
		{
			return _box_select_current;
		}

	private:
		void begin_camera_control(window_runtime_t& runtime, bool pan);
		void end_camera_control();
		void pass_camera_input(const editor_world_camera_input_t& input);
		bool pass_camera_key(const window_event_t& ev);
		void cancel_gizmo_action();
		void cancel_component_handle_action();
		void focus_selection();
		bool is_camera_move_input_active() const;

	private:
		editor_world_pointer_drag_callbacks_t _drag_callbacks				   = {};
		editor_world_t*						  _world						   = nullptr;
		window_runtime_t*					  _camera_runtime				   = nullptr;
		window_runtime_t*					  _pointer_drag_runtime			   = nullptr;
		editor_world_toast_fn				  _toast_fn						   = nullptr;
		void*								  _toast_user_data				   = nullptr;
		vec2f_t								  _box_select_start				   = vec2f_t::zero;
		vec2f_t								  _box_select_current			   = vec2f_t::zero;
		editor_world_handle_t				  _handle						   = {};
		u32									  _visibility_generation		   = 0;
		bool								  _camera_control				   = false;
		bool								  _gizmo_press_consumed			   = false;
		bool								  _component_handle_press_consumed = false;
		bool								  _camera_pan_control			   = false;
		bool								  _camera_speed_dirty			   = false;
		bool								  _pointer_drag_active			   = false;
		bool								  _box_select_pending			   = false;
		bool								  _box_select_active			   = false;

		static editor_world_input_controller_t* s_active_camera_controller;
		static editor_world_input_controller_t* s_active_drag_controller;
		static window_runtime_t*				s_event_runtime;
	};
}
