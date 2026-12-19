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

/// <summary>[Engine Internal] Logs an engine error message prefixed with the calling function name using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_ERR(...) sfg::log_t::get().log_msg_func(sfg::log_source_e::engine, sfg::log_level_e::error, __FUNCTION__, __VA_ARGS__)

/// <summary>[Engine Internal] Logs an engine warning message prefixed with the calling function name using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_WARN(...) sfg::log_t::get().log_msg_func(sfg::log_source_e::engine, sfg::log_level_e::warning, __FUNCTION__, __VA_ARGS__)

/// <summary>[Engine Internal] Logs an engine info message prefixed with the calling function name using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_INFO(...) sfg::log_t::get().log_msg_func(sfg::log_source_e::engine, sfg::log_level_e::info, __FUNCTION__, __VA_ARGS__)

/// <summary>[Engine Internal] Logs an engine trace message using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_TRACE(...) sfg::log_t::get().log_msg(sfg::log_source_e::engine, sfg::log_level_e::trace, __VA_ARGS__)

/// <summary>[Engine Internal] Logs an engine error with the calling function name and throws the provided exception or a formatted <c>std::runtime_error</c>.</summary>
#define SFG_THROW(...) sfg::log_t::get().throw_msg_func(__FUNCTION__, __VA_ARGS__)

/// <summary>[Engine Internal] Logs an engine progress message using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_PROG(...) sfg::log_t::get().log_msg(sfg::log_source_e::engine, sfg::log_level_e::progress, __VA_ARGS__)

/// <summary>Logs a game-channel error message prefixed with the calling function name using <c>{0}</c>-style positional placeholders (e.g. <c>SFG_GAME_ERR("failed id={0}", id)</c>).</summary>
#define SFG_GAME_ERR(...) sfg::log_t::get().log_msg_func(sfg::log_source_e::game, sfg::log_level_e::error, __FUNCTION__, __VA_ARGS__)

/// <summary>Logs a game-channel warning message prefixed with the calling function name using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_GAME_WARN(...) sfg::log_t::get().log_msg_func(sfg::log_source_e::game, sfg::log_level_e::warning, __FUNCTION__, __VA_ARGS__)

/// <summary>Logs a game-channel info message prefixed with the calling function name using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_GAME_INFO(...) sfg::log_t::get().log_msg_func(sfg::log_source_e::game, sfg::log_level_e::info, __FUNCTION__, __VA_ARGS__)

/// <summary>Logs a game-channel trace message using <c>{0}</c>-style positional placeholders.</summary>
#define SFG_GAME_TRACE(...) sfg::log_t::get().log_msg(sfg::log_source_e::game, sfg::log_level_e::trace, __VA_ARGS__)

#include "core/common/size_definitions.hpp"
#include "core/data/mutex.hpp"
#include "core/memory/malloc_allocator_stl.hpp"
#include "core/data/vector.hpp"
#include "core/data/string.hpp"
#include <sstream>

namespace sfg
{
	/// <summary>
	/// Identifies whether a log entry originated from engine/editor internals or game code.
	/// </summary>
	enum class log_source_e : u8
	{
		engine,
		game,
	};

	/// <summary>
	/// Severity/channel of a log entry.
	/// </summary>
	enum class log_level_e : u8
	{
		info,
		error,
		trace,
		warning,
		progress,
	};

	/// <summary>
	/// Thread-safe process-wide logger with console output and pluggable listener callbacks.
	/// Game code should normally log via <see cref="SFG_GAME_INFO"/>, <see cref="SFG_GAME_WARN"/>, <see cref="SFG_GAME_ERR"/>, and <see cref="SFG_GAME_TRACE"/>.
	/// </summary>
	class SFG_API log_t final
	{
	public:
		/// <summary>
		/// Callback invoked synchronously under the logger mutex for each emitted log message.
		/// Do not call back into <see cref="log_t"/> (logging or adding/removing listeners) from inside a listener callback.
		/// </summary>
		typedef void (*callback_function)(log_source_e source, log_level_e lvl, const char* msg, void* user_data);

		/// <summary>Returns the process-wide <see cref="log_t"/> singleton.</summary>
		static log_t& get()
		{
			static log_t instance = {};

			return instance;
		}

		log_t()						   = default;
		~log_t()					   = default;
		log_t(const log_t&)			   = delete;
		log_t& operator=(const log_t&) = delete;

		/// <summary>
		/// Formats and emits a log message using <c>{0}</c>-style positional placeholders.
		/// Prefer the <c>SFG_GAME_*</c> macros in game code.
		/// </summary>
		template <typename... Args> void log_msg(log_source_e source, log_level_e level, const Args&... args)
		{
			log_impl(source, level, format_str(args...).c_str());
		}

		/// <summary>
		/// Formats and emits a log message prefixed with <paramref name="func"/> (<c>"func() -&gt; msg"</c>).
		/// </summary>
		template <typename... Args> void log_msg_func(log_source_e source, log_level_e level, const char* func, const Args&... args)
		{
			log_impl(source, level, func, format_str(args...).c_str());
		}

		/// <summary>
		/// [Engine Internal] Logs <paramref name="exception"/> as an engine error and rethrows it. Does not return.
		/// </summary>
		template <typename Exception> [[noreturn]] void throw_msg_func(const char* func, const Exception& exception)
		{
			log_impl(log_source_e::engine, log_level_e::error, func, exception.what());

			throw exception;
		}

		/// <summary>
		/// [Engine Internal] Formats an error message, logs it as an engine error, and throws a <c>std::runtime_error</c>. Does not return.
		/// </summary>
		template <typename... Args> [[noreturn]] void throw_msg_func(const char* func, const char* format, const Args&... args)
		{
			const std::runtime_error exception(format_str(format, args...));

			throw_msg_func(func, exception);
		}

		/// <summary>
		/// Registers a listener callback identified by <paramref name="id"/> to receive all subsequent log entries.
		/// Thread-safe. Caller must unregister via <see cref="remove_listener"/> before <paramref name="user_data"/> becomes invalid.
		/// </summary>
		/// <param name="id">Caller-chosen identifier used later to unregister the listener.</param>
		/// <param name="f">Non-null callback function pointer.</param>
		/// <param name="user_data">Opaque pointer forwarded to <paramref name="f"/> on every log call.</param>
		void add_listener(u32 id, callback_function f, void* user_data);

		/// <summary>
		/// Unregisters all listeners matching <paramref name="id"/>. Thread-safe.
		/// </summary>
		void remove_listener(u32 id);

	private:
		struct listener_t
		{
			void*			  user_data = nullptr;
			callback_function f			= nullptr;
			u32				  id		= 0;
		};

	private:
		// Helper to convert various types to string
		template <typename T> std::string to_str(const T& value)
		{
			std::ostringstream oss = {};
			oss << value;
			return oss.str();
		}

		template <typename... Args> std::string format_str(const std::string& format, const Args&... args)
		{
			std::vector<std::string> argList{to_str(args)...}; // Convert args to strings
			std::ostringstream		 result = {};
			size_t					 i		= 0;

			while (i < format.size())
			{
				if (format[i] == '{')
				{
					size_t end = format.find('}', i);
					if (end != std::string::npos)
					{
						std::string indexStr = format.substr(i + 1, end - i - 1);
						try
						{
							size_t index = std::stoul(indexStr);
							if (index < argList.size())
							{
								result << argList[index]; // Replace with corresponding argument
							}
							else
							{
								result << "{" << indexStr << "}"; // Keep original if out of bounds
							}
						}
						catch (...)
						{
							result << "{" << indexStr << "}"; // Handle invalid indices
						}
						i = end + 1;
						continue;
					}
				}
				result << format[i++];
			}

			return result.str();
		}

		void log_impl(log_source_e source, log_level_e level, const char* msg);
		void log_impl(log_source_e source, log_level_e level, const char* func, const char* msg);

	private:
		template <typename T> using vector_malloc = std::vector<T, malloc_allocator_stl_t<T>>;

		mutex_t					  _mtx;
		vector_malloc<listener_t> _listeners;
	};
}
