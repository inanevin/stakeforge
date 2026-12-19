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

#include "core/common/size_definitions.hpp"
#include "core/math/vec2i16.hpp"
#include "core/math/vec2u16.hpp"
#include "core/data/bitmask.hpp"
#include "core/gfx/common/gfx_constants.hpp"

namespace sfg
{
	struct window_event_t;
	struct window_runtime_t;
	/// <summary>[Engine Internal] Callback invoked on OS window/input events.</summary>
	typedef void (*window_event_callback)(void* hwnd, const window_event_t& ev, void* user_data);

	/// <summary>[Engine Internal] Hit-test callback for borderless windows returning <c>true</c> if <paramref name="pos"/> is draggable caption/chrome or client area as handled by the host.</summary>
	typedef bool (*window_client_hit_test_callback)(window_runtime_t& runtime, const vec2i16_t& pos, void* user_data);

	/// <summary>
	/// Physical display geometry (pixels) and DPI metrics queried from the OS.
	/// </summary>
	struct monitor_info_t
	{
		vec2i16_t position = vec2i16_t::zero;
		vec2u16_t size	   = vec2u16_t::zero;
		/// <summary>Usable work area excluding taskbar/dock, in physical pixels.</summary>
		vec2u16_t work_size	  = vec2u16_t::zero;
		u64		  device_hash = 0;
		u32		  dpi		  = 0;
		/// <summary>Normalized DPI scale factor (<c>dpi / 96.0f</c>).</summary>
		f32	 dpi_scale	= 0.0f;
		bool is_primary = false;
	};

	/// <summary>
	/// [Engine Internal] Native window chrome and compositing style.
	/// </summary>
	enum class window_style_e : u8
	{
		app_window,
		borderless,
		alpha,
	};

	/// <summary>
	/// Cursor clipping/locking behavior applied to a native window.
	/// </summary>
	enum class window_cursor_confinement_e : u8
	{
		none,
		window,
		/// <summary>Locks the cursor to its current screen pixel.</summary>
		pointer,
		/// <summary>Locks the cursor to <see cref="window_runtime_t::cursor_confinement_position"/> (client coordinates).</summary>
		position,
		center,
	};

	/// <summary>
	/// [Engine Internal] Bit flags attached to <see cref="window_event_t::flags"/>.
	/// </summary>
	enum class window_event_flags_e : u8
	{
		high_freq = 1 << 0,
	};

	/// <summary>
	/// Standard OS cursor icon shapes.
	/// </summary>
	enum class window_cursor_state_e : u8
	{
		arrow,
		hand,
		resize_hr,
		resize_vt,
		resize_nwse,
		resize_nesw,
		caret,
	};

	/// <summary>
	/// [Engine Internal] Category of native window/input event delivered via <see cref="window_event_callback"/>.
	/// </summary>
	enum class window_event_type_e : u8
	{
		key = 0,
		mouse,
		wheel,
		delta,
		focus,
		display_change,
		resize,
		repos,
	};

	/// <summary>
	/// [Engine Internal] Action subtype for key and mouse button window events.
	/// </summary>
	enum class window_event_sub_type_e : u8
	{
		press,
		release,
		repeat,
	};

	/// <summary>
	/// [Engine Internal] Platform-neutral event payload emitted by the native window message loop.
	/// </summary>
	struct window_event_t
	{
		vec2i16_t				value	 = vec2i16_t::zero;
		u16						button	 = 0;
		window_event_type_e		type	 = window_event_type_e::key;
		window_event_sub_type_e sub_type = window_event_sub_type_e::press;
		bitmask_t<u8>			flags	 = 0;
	};

	/// <summary>
	/// [Engine Internal] State flags stored on <see cref="window_runtime_t::flags"/>.
	/// </summary>
	enum class window_runtime_flags_e : u8
	{
		has_focus			 = 1 << 0,
		close_requested		 = 1 << 1,
		high_frequency_input = 1 << 2,
		minimized			 = 1 << 3,
		maximized			 = 1 << 4,
	};

	/// <summary>
	/// [Engine Internal] Mutable per-window runtime state owned by the host application and updated by the platform message loop.
	/// Must remain alive at a stable address while associated with an OS window handle.
	/// </summary>
	struct window_runtime_t
	{
		monitor_info_t					monitor_info				= {};
		window_event_callback			event_callback				= nullptr;
		void*							event_callback_user_data	= nullptr;
		window_client_hit_test_callback client_hit_test_callback	= nullptr;
		void*							client_hit_test_user_data	= nullptr;
		void*							window_handle				= nullptr;
		void*							platform_handle				= nullptr;
		vec2i16_t						pos							= vec2i16_t::zero;
		vec2u16_t						size						= vec2u16_t::zero;
		vec2u16_t						true_size					= vec2u16_t::zero;
		vec2i16_t						mouse_position_abs			= vec2i16_t::zero;
		vec2i16_t						mouse_position				= vec2i16_t::zero;
		vec2i16_t						cursor_confinement_position = vec2i16_t::zero;
		gfx_handle_t					swapchain					= {};
		window_style_e					style						= window_style_e::app_window;
		window_cursor_confinement_e		cursor_confinement			= window_cursor_confinement_e::none;
		bitmask_t<u8>					flags						= 0;
		bool							is_hidden					= false;
		bool							cursor_visible				= true;

		u16 resize_border_width = 1; // physical pixels inside a borderless window

		/// <summary>[Engine Internal] Returns <c>true</c> if <paramref name="flag"/> is set on this window.</summary>
		inline bool has_flag(window_runtime_flags_e flag) const
		{
			return flags.is_set(static_cast<u8>(flag));
		}

		/// <summary>[Engine Internal] Sets or clears <paramref name="flag"/> on this window.</summary>
		inline void set_flag(window_runtime_flags_e flag, bool is_set = true)
		{
			flags.set(static_cast<u8>(flag), is_set);
		}

		/// <summary>[Engine Internal] Clears <paramref name="flag"/> on this window.</summary>
		inline void remove_flag(window_runtime_flags_e flag)
		{
			flags.remove(static_cast<u8>(flag));
		}
	};

}
