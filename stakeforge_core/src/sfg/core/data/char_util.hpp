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
#include <cstdarg>

namespace sfg
{
	/// <summary>
	/// Bounds-checked fixed-buffer C-string formatting helpers.
	/// All <c>append*</c> functions advance <c>cur</c> on success, always keep space for and write a trailing <c>'\0'</c>, and return <c>false</c> without advancing <c>cur</c> when the remaining capacity in <c>[cur, end)</c> is insufficient.
	/// </summary>
	namespace char_util
	{
		/// <summary>Appends <paramref name="len"/> bytes from <paramref name="data"/> into <c>[cur, end)</c> and null-terminates.</summary>
		SFG_API bool append(char*& cur, char* end, const char* data, size_t len);

		/// <summary>Appends null-terminated string <paramref name="cstr"/> into <c>[cur, end)</c> and null-terminates.</summary>
		SFG_API bool append(char*& cur, char* end, const char* cstr);

		/// <summary>Appends a single character <paramref name="c"/> into <c>[cur, end)</c> and null-terminates.</summary>
		SFG_API bool append_char(char*& cur, char* end, char c);

		/// <summary>Formats signed 32-bit integer <paramref name="v"/> in base 10 into <c>[cur, end)</c>.</summary>
		SFG_API bool append_i32(char*& cur, char* end, i32 v);

		/// <summary>Formats unsigned 32-bit integer <paramref name="v"/> in base 10 into <c>[cur, end)</c>.</summary>
		SFG_API bool append_u32(char*& cur, char* end, u32 v);

		/// <summary>Formats signed 64-bit integer <paramref name="v"/> in base 10 into <c>[cur, end)</c>.</summary>
		SFG_API bool append_i64(char*& cur, char* end, i64 v);

		/// <summary>Formats unsigned 64-bit integer <paramref name="v"/> in base 10 into <c>[cur, end)</c>.</summary>
		SFG_API bool append_u64(char*& cur, char* end, u64 v);

		/// <summary>Formats <paramref name="v"/> with fixed <paramref name="precision"/> decimal digits into <c>[cur, end)</c> (up to 127 characters).</summary>
		SFG_API bool append_double(char*& cur, char* end, double v, int precision);

		/// <summary>Formats a <c>printf</c>-style format string and <c>va_list</c> into <c>[cur, end)</c>. Returns <c>false</c> if truncated or on format error.</summary>
		SFG_API bool appendf_va(char*& cur, char* end, const char* fmt, va_list args);

		/// <summary>Replaces every occurrence of <paramref name="to_replace"/> with <paramref name="replacement"/> in null-terminated string <paramref name="c"/> in place.</summary>
		SFG_API void replace_all(char* c, char to_replace, char replacement);
	}
}
