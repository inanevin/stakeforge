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

#include <cstdio>
#include <cstdlib>
#include <utility>

namespace sfg
{
	/// <summary>[Engine Internal] Prints a failed assertion expression and source location to <c>stderr</c>.</summary>
	inline void report_assert_failure(const char* expr, const char* file, int line) noexcept
	{
		std::fprintf(stderr, "Assertion failed: %s\nFile: %s:%d\n", expr, file, line);
		std::fflush(stderr);
	}

	/// <summary>[Engine Internal] Prints a failed assertion expression, optional message, and source location to <c>stderr</c>.</summary>
	inline void report_assert_failure(const char* expr, const char* file, int line, const char* message) noexcept
	{
		if (message != nullptr && message[0] != '\0')
			std::fprintf(stderr, "Assertion failed: %s (%s)\nFile: %s:%d\n", expr, message, file, line);
		else
			std::fprintf(stderr, "Assertion failed: %s\nFile: %s:%d\n", expr, file, line);

		std::fflush(stderr);
	}

	/// <summary>[Engine Internal] Prints a failed assertion expression, printf-formatted message, and source location to <c>stderr</c>.</summary>
	template <typename... Args> inline void report_assert_failure(const char* expr, const char* file, int line, const char* fmt, Args&&... args) noexcept
	{
		if (fmt != nullptr && fmt[0] != '\0')
		{
			std::fprintf(stderr, "Assertion failed: %s (", expr);
			std::fprintf(stderr, fmt, std::forward<Args>(args)...);
			std::fprintf(stderr, ")\nFile: %s:%d\n", file, line);
		}
		else
		{
			std::fprintf(stderr, "Assertion failed: %s\nFile: %s:%d\n", expr, file, line);
		}

		std::fflush(stderr);
	}
}

#ifdef SFG_PLATFORM_WINDOWS
/// <summary>Triggers a hardware debugger breakpoint trap.</summary>
#define DBG_BRK __debugbreak();
#else
/// <summary>Triggers a hardware debugger breakpoint trap.</summary>
#define DBG_BRK __builtin_trap();
#endif

#ifdef SFG_DEBUG
/// <summary>
/// Debug-only contract assertion. When <paramref name="x"/> evaluates to false in debug builds, prints the failed expression, optional message/format args, and file/line to <c>stderr</c> and triggers <see cref="DBG_BRK"/>; compiled out in non-debug builds.
/// </summary>
#define SFG_ASSERT(x, ...)                                                                                                                                                                                                                                         \
	do                                                                                                                                                                                                                                                             \
	{                                                                                                                                                                                                                                                              \
		if (!(x))                                                                                                                                                                                                                                                  \
		{                                                                                                                                                                                                                                                          \
			::sfg::report_assert_failure(#x, __FILE__, __LINE__, ##__VA_ARGS__);                                                                                                                                                                                   \
			DBG_BRK                                                                                                                                                                                                                                                \
		}                                                                                                                                                                                                                                                          \
	} while (0)

#else
/// <summary>
/// Debug-only contract assertion. When <paramref name="x"/> evaluates to false in debug builds, prints the failed expression, optional message/format args, and file/line to <c>stderr</c> and triggers <see cref="DBG_BRK"/>; compiled out in non-debug builds.
/// </summary>
#define SFG_ASSERT(x, ...) ((void)0)
#endif

/// <summary>
/// Unconditional fatal check active in all build configurations.
/// When <paramref name="condition"/> is false, writes <paramref name="message"/> with file/line to <c>stderr</c>, breaks in debug builds, and terminates the process with <c>EXIT_FAILURE</c>.
/// </summary>
#define SFG_FAIL(condition, message)                                                                                                                                                                                                                               \
	do                                                                                                                                                                                                                                                             \
	{                                                                                                                                                                                                                                                              \
		if (!(condition))                                                                                                                                                                                                                                          \
		{                                                                                                                                                                                                                                                          \
			std::fprintf(stderr, "Fatal: %s\nFile: %s:%d\n", (message), __FILE__, __LINE__);                                                                                                                                                                       \
			std::fflush(stderr);                                                                                                                                                                                                                                   \
			SFG_ASSERT(condition, message);                                                                                                                                                                                                                        \
			std::exit(EXIT_FAILURE);                                                                                                                                                                                                                               \
		}                                                                                                                                                                                                                                                          \
	} while (0)

/// <summary>Triggers a compile-time error marking an unimplemented code path.</summary>
#define SFG_NOTIMPLEMENTED static_assert(false, "Implementation missing!")
