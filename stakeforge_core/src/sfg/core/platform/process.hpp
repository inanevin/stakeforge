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
#include "core/data/vector.hpp"
#include "core/data/string.hpp"

namespace sfg
{
	struct monitor_info_t;
	struct vec2u16_t;
	struct vec2i16_t;
	struct window_runtime_t;
	enum class window_style_e : u8;
	enum class window_cursor_confinement_e : u8;
	enum class window_cursor_state_e : u8;
	enum class input_code_e : u16;

	/// <summary>
	/// Bit flags classifying a translated key character returned by <see cref="process_t::get_character_mask_from_key"/>.
	/// </summary>
	enum class character_mask_e : u16
	{
		letter	   = 1 << 0,
		number	   = 1 << 1,
		separator  = 1 << 2,
		symbol	   = 1 << 3,
		whitespace = 1 << 4,
		control	   = 1 << 5,
		printable  = 1 << 6,
		op		   = 1 << 7,
		sign	   = 1 << 8,
	};

	/// <summary>
	/// Result returned by <see cref="process_t::execute"/> after spawning and waiting for a child process.
	/// </summary>
	struct process_execute_result_t
	{
		/// <summary>Combined stdout/stderr output, or a launch error message if <see cref="started"/> is <c>false</c>.</summary>
		string_t output;
		i32		 exit_code = -1;
		bool	 started   = false;
	};

	/// <summary>
	/// Platform abstraction for OS process lifecycle, dynamic library loading, shell/file dialogs, clipboard, monitors, input polling, and native windows.
	/// Window and lifecycle methods are engine-internal; game plugins typically interact with windows and input through higher-level engine/plugin callbacks.
	/// </summary>
	class SFG_API process_t final
	{
	public:
		process_t() = delete;
		// -----------------------------------------------------------------------------
		// process lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Initializes OS process state (DPI awareness, COM, window class registration). Managed by the host executable.</summary>
		static void init();

		/// <summary>[Engine Internal] Tears down OS process state initialized by <see cref="init"/>.</summary>
		static void uninit();

		/// <summary>[Engine Internal] Drains and dispatches pending OS messages on the calling thread without blocking.</summary>
		static void pump_os_messages();

		/// <summary>
		/// Loads a dynamic library (DLL/shared object) from <paramref name="path"/>.
		/// </summary>
		/// <param name="path">Path to the library binary.</param>
		/// <param name="diagnostics">Receives an OS error message on failure.</param>
		/// <returns>Opaque library handle, or <c>nullptr</c> on failure.</returns>
		static void* load_library(const char* path, string_t& diagnostics);

		/// <summary>
		/// Resolves an exported symbol <paramref name="name"/> from a loaded library handle.
		/// </summary>
		/// <returns>Symbol address, or <c>nullptr</c> on failure.</returns>
		static void* get_library_symbol(void* library, const char* name, string_t& diagnostics);

		/// <summary>
		/// Unloads a library previously opened with <see cref="load_library"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> on OS error.</returns>
		static bool unload_library(void* library, string_t& diagnostics);

		// -----------------------------------------------------------------------------
		// io
		// -----------------------------------------------------------------------------

		/// <summary>Opens <paramref name="url"/> in the user's default web browser.</summary>
		static void open_url(const char* url);

		/// <summary>Opens <paramref name="path"/> using the OS default associated application.</summary>
		static void open_file(const char* path);

		/// <summary>[Engine Internal] Launches Visual Studio Code for <paramref name="workspace_path"/> focused on <paramref name="path"/>.</summary>
		static void open_file_in_vscode(const char* workspace_path, const char* path);

		/// <summary>Opens <paramref name="dir"/> in the OS file explorer. Returns <c>true</c> if the shell launch succeeded.</summary>
		static bool open_directory(const char* dir);

		/// <summary>Displays a blocking native modal message box with <paramref name="title"/> and <paramref name="msg"/>.</summary>
		static void message_box(const char* title, const char* msg);

		/// <summary>Opens a native multi-file picker dialog filtered by <paramref name="extension"/> and appends selected paths to <paramref name="out_files"/>.</summary>
		static void select_files(const char* title, const char* extension, vector_t<string_t>& out_files);

		/// <summary>Copies null-terminated text <paramref name="cp"/> to the OS clipboard.</summary>
		static void push_clipboard(const char* cp);

		/// <summary>
		/// Spawns a hidden child process for <paramref name="command_line"/>, blocks until it exits, and captures combined stdout/stderr output and exit code.
		/// </summary>
		static process_execute_result_t execute(const char* command_line);

		/// <summary>Opens a native folder picker dialog. Returns the selected folder path, or an empty string if canceled.</summary>
		static string_t select_folder(const char* title);

		/// <summary>Opens a native single-file open dialog filtered by <paramref name="extension"/>. Returns the selected path, or an empty string if canceled.</summary>
		static string_t select_file(const char* title, const char* extension);

		/// <summary>Opens a native save-file dialog filtered by <paramref name="extension"/>. Returns the chosen path, or an empty string if canceled.</summary>
		static string_t save_file(const char* title, const char* extension);

		/// <summary>Reads plain text from the OS clipboard, or returns an empty string if unavailable.</summary>
		static string_t get_clipboard();

		/// <summary>Returns the UTF-8 forward-slash path to the current process executable, or an empty string on error.</summary>
		static string_t get_executable_path();

		// -----------------------------------------------------------------------------
		// os query
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Queries the current process's resident memory usage (working set) in bytes.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if the OS query fails.</returns>
		static bool get_memory_usage_bytes(u64& bytes);

		/// <summary>Appends <see cref="monitor_info_t"/> entries for every active display to <paramref name="out"/>.</summary>
		static void get_all_monitors(vector_t<monitor_info_t>& out);

		/// <summary>
		/// Returns the primary monitor from <paramref name="monitors"/>, falling back to <c>monitors[0]</c>.
		/// Asserts that <paramref name="monitors"/> is non-empty.
		/// </summary>
		static const monitor_info_t& find_primary_monitor(const vector_t<monitor_info_t>& monitors);

		/// <summary>
		/// Translates a platform virtual-key code <paramref name="key"/> into its current-layout ASCII character, or <c>0</c> for non-character/dead keys.
		/// </summary>
		static char get_character_from_key(u32 key);

		/// <summary>
		/// Computes a <see cref="character_mask_e"/> bitmask classifying <paramref name="key"/> and translated character <paramref name="ch"/>.
		/// </summary>
		static u16 get_character_mask_from_key(u32 key, char ch);

		/// <summary>
		/// Polls the OS asynchronous key state for virtual key <paramref name="key"/>.
		/// Prefer plugin input callbacks in gameplay code so input respects window focus and editor routing.
		/// </summary>
		static bool is_key_down(input_code_e key);

		/// <summary>
		/// Polls the OS asynchronous button state for mouse button code <paramref name="button"/>.
		/// </summary>
		static bool is_mouse_down(input_code_e button);

		/// <summary>Returns the OS cursor position in virtual-screen coordinates (pixels).</summary>
		static vec2i16_t get_cursor_position();

		/// <summary>
		/// Warps the OS cursor to <paramref name="position"/> in client-area pixel coordinates of <paramref name="window_handle"/>.
		/// Asserts that <paramref name="window_handle"/> is non-null.
		/// </summary>
		static void set_cursor_position(void* window_handle, const vec2i16_t& position);

		// -----------------------------------------------------------------------------
		// window
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Creates a native OS window bound to <paramref name="runtime"/>. Caller must keep <paramref name="runtime"/> alive until <see cref="destroy_window"/>.</summary>
		static bool create_window(const char* title, const vec2i16_t& pos, const vec2u16_t& size, window_style_e window_style, f32 window_alpha, bool always_on_top, window_runtime_t& runtime);

		/// <summary>[Engine Internal] Destroys a native OS window created by <see cref="create_window"/>.</summary>
		static void destroy_window(void* window_handle);

		/// <summary>[Engine Internal] Rebinds the <see cref="window_runtime_t"/> user pointer stored on <paramref name="window_handle"/>.</summary>
		static void set_window_runtime(void* window_handle, window_runtime_t& runtime);

		/// <summary>[Engine Internal] Resizes <paramref name="window_handle"/> to <paramref name="size"/> (pixels) under <paramref name="style"/>.</summary>
		static void set_window_size(void* window_handle, const vec2u16_t& size, window_style_e style);

		/// <summary>[Engine Internal] Moves <paramref name="window_handle"/> to virtual-screen coordinates <paramref name="pos"/>.</summary>
		static void set_window_position(void* window_handle, const vec2i16_t& pos);

		/// <summary>[Engine Internal] Shows or hides <paramref name="window_handle"/>.</summary>
		static void set_window_visible(void* window_handle, bool visible);

		/// <summary>[Engine Internal] Updates the native style and size of <paramref name="window_handle"/>.</summary>
		static void set_window_style(void* window_handle, const vec2u16_t& size, window_style_e style);

		/// <summary>[Engine Internal] Minimizes <paramref name="window_handle"/>.</summary>
		static void minimize_window(void* window_handle);

		/// <summary>[Engine Internal] Toggles <paramref name="window_handle"/> between maximized and restored states.</summary>
		static void toggle_maximize_window(void* window_handle);

		/// <summary>[Engine Internal] Maximizes or restores <paramref name="window_handle"/>.</summary>
		static void set_window_maximized(void* window_handle, bool maximized);

		/// <summary>[Engine Internal] Brings <paramref name="window_handle"/> to the foreground and activates it.</summary>
		static void bring_to_front(void* window_handle);

		/// <summary>[Engine Internal] Applies cursor confinement mode <paramref name="conf"/> to <paramref name="window_handle"/>.</summary>
		static void set_cursor_confinement(void* window_handle, window_cursor_confinement_e conf);

		/// <summary>[Engine Internal] Sets the client-area anchor used when confinement mode is <see cref="window_cursor_confinement_e::position"/>.</summary>
		static void set_cursor_confinement_position(void* window_handle, const vec2i16_t& position);

		/// <summary>Sets the active OS cursor icon shape.</summary>
		static void set_cursor_state(window_cursor_state_e state);

		/// <summary>[Engine Internal] Shows or hides the OS cursor associated with <paramref name="window_handle"/>.</summary>
		static void set_cursor_visible(void* window_handle, bool visible);
	};
}
