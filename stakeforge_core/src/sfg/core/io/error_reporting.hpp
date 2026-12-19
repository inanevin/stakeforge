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
#include "core/data/mutex.hpp"
#include "core/data/string.hpp"
#include "core/common/size_definitions.hpp"

namespace sfg
{
	enum class log_source_e : u8;
	enum class log_level_e : u8;

	/// <summary>
	/// [Engine Internal] Process-wide crash handler and warning/error log file writer.
	/// Installs OS/CRT crash hooks and persists warnings, errors, and fatal crashes under the user's <c>AppData/Stakeforge/&lt;project&gt;/Logs/</c> directory.
	/// Managed by the host executable/editor; game plugins should not call lifecycle methods directly.
	/// </summary>
	class SFG_API error_reporting_t final
	{
	public:
		error_reporting_t()									   = default;
		~error_reporting_t()								   = default;
		error_reporting_t(const error_reporting_t&)			   = delete;
		error_reporting_t& operator=(const error_reporting_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>
		/// [Engine Internal] Opens the session log file, registers a <see cref="log_t"/> listener for warnings/errors, and installs unhandled-exception, terminate, abort, and CRT invalid-parameter handlers.
		/// Asserts if already initialized.
		/// </summary>
		/// <param name="application">Application name used as the initial log subfolder and filename prefix.</param>
		/// <returns><c>true</c> if the log file was created and handlers were installed; <c>false</c> on I/O failure.</returns>
		bool init(const char* application);

		/// <summary>
		/// [Engine Internal] Logs graceful shutdown, flushes and closes the log file, removes the log listener, and restores previous crash handlers.
		/// </summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>
		/// [Engine Internal] Redirects subsequent error log writes to <c>Stakeforge/&lt;project_name&gt;/Logs/</c> under the user directory.
		/// </summary>
		/// <param name="project_name">Project folder name used under the user directory.</param>
		/// <returns><c>true</c> on success or if the resolved path is unchanged; <c>false</c> if the directory or file could not be opened.</returns>
		bool set_project_name(const char* project_name);

		/// <summary>
		/// [Engine Internal] Records a crash reason to the error log, displays a modal crash dialog, and immediately terminates the process.
		/// Thread-safe against concurrent crash invocations; does not return.
		/// </summary>
		/// <param name="reason">Null-terminated human-readable crash description.</param>
		[[noreturn]] void report_crash(const char* reason) noexcept;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>
		/// [Engine Internal] Returns the process-wide <see cref="error_reporting_t"/> singleton.
		/// </summary>
		static error_reporting_t& get()
		{
			static error_reporting_t instance = {};

			return instance;
		}

		/// <summary>
		/// Returns the full filesystem path to the currently active error log file, or an empty string if uninitialized.
		/// </summary>
		const string_t& get_log_path() const
		{
			return _log_path;
		}

	private:
		static void on_log(log_source_e source, log_level_e level, const char* message, void* user_data);
		bool		write_line(const char* level, const char* message) noexcept;
		void		close_file();

	private:
		mutex_t	 _mutex		= {};
		string_t _filename	= {};
		string_t _log_path	= {};
		void*	 _file		= nullptr;
		bool	 _io_failed = false;
	};
}
