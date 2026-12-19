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

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/fixed_vector.hpp"
#include "core/data/hash_map.hpp"
#include "core/math/vec2f.hpp"
#include "core/runtime/ui/ui_common.hpp"

namespace sfg::ui
{
	/// <summary>Mouse buttons tracked by <see cref="input_router_t"/>.</summary>
	enum class mouse_button_e : u8
	{
		left   = 0,
		right  = 1,
		middle = 2,
		count
	};

	/// <summary>Keyboard event transition kind.</summary>
	enum class key_action_e : u8
	{
		press,
		release,
		repeat
	};

	/// <summary>Keyboard event forwarded to the focused widget in <see cref="input_router_t"/>.</summary>
	struct key_event_t
	{
		u16			 key	   = 0;
		u16			 scan_code = 0;
		key_action_e action	   = key_action_e::press;
		bool		 shift	   = false;
	};

	class input_router_t;
	class layout_tree_t;

	/// <summary>Callback invoked for widget press, release, click, and double-click events.</summary>
	using on_mouse_fn = void (*)(input_router_t& router, widget_id_t id, const vec2f_t& pos, mouse_button_e btn, void* user_data);

	/// <summary>Callback invoked for widget hover enter/exit/move and drag begin/move/end events.</summary>
	using on_move_fn = void (*)(input_router_t& router, widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data);

	/// <summary>Callback invoked when a widget gains or loses keyboard focus (<paramref name="from_nav"/> is true for Tab/keyboard navigation).</summary>
	using on_focus_fn = void (*)(input_router_t& router, widget_id_t id, bool from_nav, void* user_data);

	/// <summary>Callback invoked when a key event is dispatched to the focused widget.</summary>
	using on_key_fn = void (*)(input_router_t& router, widget_id_t id, const key_event_t& ev, void* user_data);

	/// <summary>Callback invoked when a mouse wheel event is dispatched to a widget under the cursor.</summary>
	using on_wheel_fn = void (*)(input_router_t& router, widget_id_t id, f32 delta, void* user_data);

	/// <summary>Callback invoked when a mouse press lands outside all roots of an active popup scope.</summary>
	using on_popup_outside_press_fn = void (*)(input_router_t& router, const vec2f_t& pos, mouse_button_e btn, void* user_data);

	/// <summary>Controls whether widgets outside an active popup scope receive hover events.</summary>
	enum class popup_hover_policy_e : u8
	{
		block_outside,
		pass_outside,
	};

	/// <summary>Controls whether a press outside an active popup scope is consumed or forwarded to underlying widgets.</summary>
	enum class popup_outside_press_policy_e : u8
	{
		consume,
		pass_through,
	};

	/// <summary>Collection of optional input event callbacks and user-data pointer attached to a single widget.</summary>
	struct listener_bundle_t
	{
		on_mouse_fn on_press		= nullptr;
		on_mouse_fn on_release		= nullptr;
		on_mouse_fn on_click		= nullptr;
		on_mouse_fn on_double_click = nullptr;
		on_move_fn	on_hover_enter	= nullptr;
		on_move_fn	on_hover_exit	= nullptr;
		on_move_fn	on_hover_move	= nullptr;
		on_move_fn	on_drag_begin	= nullptr;
		on_move_fn	on_drag			= nullptr;
		on_move_fn	on_drag_end		= nullptr;
		on_focus_fn on_focus_gain	= nullptr;
		on_focus_fn on_focus_lose	= nullptr;
		on_key_fn	on_key			= nullptr;
		on_wheel_fn on_wheel		= nullptr;
		void*		user_data		= nullptr;
	};

	/// <summary>Click, double-click, and drag-threshold timing/distance parameters for <see cref="input_router_t"/>.</summary>
	struct input_config_t
	{
		f32 click_max_seconds		 = 0.25f;
		f32 double_click_max_seconds = 0.4f;
		f32 drag_threshold_pixels	 = 3.0f;
	};

	/// <summary>
	/// Handles hit testing, hover, press/click/double-click/drag gestures, focus cycling, focus scopes, and modal popup scopes for a <see cref="layout_tree_t"/>.
	/// </summary>
	class SFG_API input_router_t final
	{
	public:
		input_router_t()								 = default;
		~input_router_t()								 = default;
		input_router_t(const input_router_t&)			 = delete;
		input_router_t& operator=(const input_router_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Reserves hit-test and focus-order tables for up to <paramref name="max_widgets"/> widgets.</summary>
		void init(const input_config_t& cfg = {}, u32 max_widgets = 1024);

		/// <summary>[Engine Internal] Clears listeners, hit/focus tables, and active input state.</summary>
		void uninit();

		/// <summary>[Engine Internal] Advances input timers by <paramref name="dt_seconds"/> and binds <paramref name="tree"/> for the current frame.</summary>
		void begin_frame(const layout_tree_t& tree, f32 dt_seconds);

		/// <summary>[Engine Internal] Refreshes hit-test order before layout solving when topology changed.</summary>
		void prepare_layout(const layout_tree_t& tree);

		/// <summary>[Engine Internal] Rebuilds hit/focus lists after layout solving and reconciles hover/focus/press states.</summary>
		void finalize_frame(const layout_tree_t& tree);

		// -----------------------------------------------------------------------------
		// listener
		// -----------------------------------------------------------------------------

		/// <summary>Registers or replaces the <see cref="listener_bundle_t"/> for widget <paramref name="id"/>.</summary>
		void set_listener(widget_id_t id, const listener_bundle_t& b);

		/// <summary>Removes any registered input listener for widget <paramref name="id"/>.</summary>
		void clear_listener(widget_id_t id);

		/// <summary>Clears any active hover, focus, press, or click-tracking references to widget <paramref name="id"/>.</summary>
		void clear_widget_state(widget_id_t id);

		/// <summary>
		/// Activates a modal popup scope covering <paramref name="owner_root"/> and up to 8 <paramref name="popup_roots"/>, invoking <paramref name="on_outside_press"/> when clicking outside.
		/// </summary>
		void set_popup_scope(widget_id_t				  owner_root,
							 const widget_id_t*			  popup_roots,
							 u32						  popup_root_count,
							 on_popup_outside_press_fn	  on_outside_press,
							 void*						  user_data,
							 popup_hover_policy_e		  hover_policy		   = popup_hover_policy_e::block_outside,
							 popup_outside_press_policy_e outside_press_policy = popup_outside_press_policy_e::consume);

		/// <summary>Deactivates any active popup scope and restores previous keyboard focus.</summary>
		void clear_popup_scope();

		/// <summary>Restricts Tab/keyboard focus cycling to descendants of <paramref name="root"/>.</summary>
		void set_focus_scope(widget_id_t root);

		/// <summary>Removes any active focus scope restriction and restores previous keyboard focus.</summary>
		void clear_focus_scope();

		// -----------------------------------------------------------------------------
		// events
		// -----------------------------------------------------------------------------

		/// <summary>Updates pointer position (UI pixels), hover target, and active drag callbacks.</summary>
		void on_mouse_move(const vec2f_t& pos, bool hover_enabled = true);

		/// <summary>Processes a mouse button press or release, firing press/release/click/double-click/drag-end/outside-popup callbacks.</summary>
		void on_mouse_button(mouse_button_e btn, bool pressed);

		/// <summary>Dispatches a scroll wheel delta to the hovered widget (or its nearest scrollable/listening ancestor).</summary>
		void on_wheel(f32 delta);

		/// <summary>Dispatches a key event to the focused widget (handling Tab focus traversal and key-click activation).</summary>
		void on_key(const key_event_t& ev);

		/// <summary>Moves keyboard focus forward to the next focusable widget in DFS order (within the active focus scope).</summary>
		void next_focus();

		/// <summary>Moves keyboard focus backward to the previous focusable widget in DFS order (within the active focus scope).</summary>
		void prev_focus();

		/// <summary>Explicitly sets keyboard focus to <paramref name="id"/> (or clears focus when <c>NULL_WIDGET</c>), firing focus gain/lose listeners.</summary>
		void set_focus(widget_id_t id, bool from_nav);

		/// <summary>Maps an engine <c>input_code_e</c> mouse button value to <see cref="mouse_button_e"/>.</summary>
		static mouse_button_e map_button(u16 button);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the topmost visible input-enabled widget covering <paramref name="pos"/> (respecting clips and popup scope), or <c>NULL_WIDGET</c>.</summary>
		widget_id_t get_hit_widget(const vec2f_t& pos) const;

		/// <summary>Returns true if <paramref name="id"/> and all of its ancestors in <paramref name="tree"/> have <c>wf_visible</c> set.</summary>
		bool is_widget_visible(const layout_tree_t& tree, widget_id_t id) const;

		/// <summary>Returns the currently hovered widget ID, or <c>NULL_WIDGET</c>.</summary>
		inline widget_id_t get_hovered() const
		{
			return _hovered;
		}

		/// <summary>Returns the currently focused widget ID, or <c>NULL_WIDGET</c>.</summary>
		inline widget_id_t get_focused() const
		{
			return _focused;
		}

		/// <summary>Returns the widget ID currently capturing mouse button <paramref name="b"/>, or <c>NULL_WIDGET</c>.</summary>
		inline widget_id_t is_pressed(mouse_button_e b) const
		{
			return _pressed[static_cast<u32>(b)];
		}

		/// <summary>Returns the latest pointer position in UI pixel coordinates.</summary>
		inline const vec2f_t& get_mouse_position() const
		{
			return _mouse;
		}

		/// <summary>Returns true if a modal popup scope is currently active.</summary>
		inline bool is_popup_scope_active() const
		{
			return _popup_scope.active;
		}

	private:
		void		rebuild_hit_test(const layout_tree_t& tree);
		widget_id_t raw_hit_test(const vec2f_t& pos) const;
		widget_id_t find_focus_target(widget_id_t id) const;
		bool		is_in_popup_scope(widget_id_t id) const;
		bool		is_in_subtree(widget_id_t id, widget_id_t root) const;
		void		fire_hover_change(widget_id_t new_hover);
		void		refresh_state(const layout_tree_t& tree);

	private:
		struct press_state_t
		{
			widget_id_t target		 = NULL_WIDGET;
			vec2f_t		press_pos	 = {0, 0};
			f32			held_seconds = 0.0f;
			bool		dragging	 = false;
		};

		struct click_record_t
		{
			widget_id_t target	  = NULL_WIDGET;
			f32			t_seconds = 0.0f;
		};

		static constexpr u32 POPUP_SCOPE_MAX_ROOTS = 8;

		struct popup_scope_t
		{
			widget_id_t					 owner_root							= NULL_WIDGET;
			widget_id_t					 popup_roots[POPUP_SCOPE_MAX_ROOTS] = {};
			widget_id_t					 previous_focus						= NULL_WIDGET;
			u32							 popup_root_count					= 0;
			on_popup_outside_press_fn	 on_outside_press					= nullptr;
			void*						 user_data							= nullptr;
			popup_hover_policy_e		 hover_policy						= popup_hover_policy_e::block_outside;
			popup_outside_press_policy_e outside_press_policy				= popup_outside_press_policy_e::consume;
			bool						 active								= false;
		};

	private:
		hash_map_t<widget_id_t, listener_bundle_t> _listeners;
		fixed_vector_t<widget_id_t>				   _focus_order;
		fixed_vector_t<widget_id_t>				   _hit_order;
		input_config_t							   _config = {};
		const layout_tree_t*					   _tree   = nullptr;

		press_state_t  _pressed_state[static_cast<u32>(mouse_button_e::count)] = {};
		widget_id_t	   _pressed[static_cast<u32>(mouse_button_e::count)]	   = {NULL_WIDGET, NULL_WIDGET, NULL_WIDGET};
		click_record_t _last_click[static_cast<u32>(mouse_button_e::count)]	   = {};

		vec2f_t		  _mouse				= {0, 0};
		vec2f_t		  _mouse_prev			= {0, 0};
		f32			  _accum_time			= 0.0f;
		widget_id_t	  _hovered				= NULL_WIDGET;
		widget_id_t	  _focused				= NULL_WIDGET;
		popup_scope_t _popup_scope			= {};
		widget_id_t	  _focus_scope			= NULL_WIDGET;
		widget_id_t	  _previous_scope_focus = NULL_WIDGET;
		bool		  _hover_enabled		= true;
	};
}
