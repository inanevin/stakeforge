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

#include "core/data/vector.hpp"
#include "core/data/string.hpp"
#include "core/common/size_definitions.hpp"
#include <cctype>

namespace sfg
{
	/// <summary>
	/// String parsing, case conversion, splitting, and UTF-8 / wide-string conversion helpers.
	/// </summary>
	namespace string_util
	{
		/// <summary>Returns a copy of <paramref name="str"/> keeping the first occurrence of <paramref name="delimiter"/> and erasing subsequent <c>'.'</c> characters.</summary>
		SFG_API string_t remove_all_except_first(const string_t& str, const string_t& delimiter);

		/// <summary>
		/// Formats <paramref name="value"/> into <paramref name="target_bufffer"/>, reducing decimal precision from <paramref name="decimals"/> down to 0 until it fits within <paramref name="max_chars"/> (&lt;= 16).
		/// When <paramref name="null_term"/> is <c>true</c>, caller must provide at least <c>max_chars + 1</c> bytes.
		/// </summary>
		/// <returns>Number of characters written (excluding the optional null terminator).</returns>
		SFG_API int append_float(f32 value, char* target_bufffer, u32 max_chars, u32 decimals, bool null_term);

		/// <summary>Replaces all non-overlapping occurrences of <paramref name="to_replace"/> with <paramref name="replacement"/> in <paramref name="str"/> in place.</summary>
		SFG_API void replace_all(string_t& str, const string_t& to_replace, const string_t& replacement);

		/// <summary>Converts ASCII letters in <paramref name="str"/> to uppercase in place.</summary>
		SFG_API void to_upper(string_t& str);

		/// <summary>Converts ASCII letters in <paramref name="str"/> to lowercase in place.</summary>
		SFG_API void to_lower(string_t& str);

		/// <summary>Returns <c>true</c> if <paramref name="search"/> appears as an ASCII case-insensitive substring within <paramref name="text"/>.</summary>
		SFG_API bool contains_case_insensitive(const char* text, size_t text_size, const char* search, size_t search_size);

		/// <summary>Converts a delimited identifier (e.g., <c>"my_field_name"</c>) to PascalCase (<c>"MyFieldName"</c>), dropping non-alphanumeric separators.</summary>
		SFG_API string_t to_pascal_case(const char* str);

		/// <summary>Converts ASCII letters in any mutable character container <paramref name="input"/> to lowercase in place.</summary>
		template <class STRING> void to_lower(STRING& input)
		{
			for (char& c : input)
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}

		/// <summary>Removes all ASCII whitespace characters from <paramref name="str"/> in place.</summary>
		SFG_API void remove_whitespace(string_t& str);

		/// <summary>Converts a UTF-8 <see cref="string_t"/> to a wide string (<c>wstring_t</c>).</summary>
		SFG_API wstring_t to_wstr(const string_t& string_t);

		/// <summary>Splits <paramref name="str"/> on every occurrence of <paramref name="split"/> and appends each token to <paramref name="out"/>.</summary>
		SFG_API void split(vector_t<string_t>& out, const string_t& str, const string_t& split);

		/// <summary>Converts a wide C string into a newly heap-allocated multibyte <c>char[]</c> buffer. Caller owns the result and must free it with <c>delete[]</c>.</summary>
		SFG_API char* wchar_to_char(const wchar_t* wch);

		/// <summary>Converts a UTF-8 C string into a newly heap-allocated <c>wchar_t[]</c> buffer. Caller owns the result and must free it with <c>delete[]</c>.</summary>
		SFG_API const wchar_t* char_to_wchar(const char* ch);

		/// <summary>Parses a float from <paramref name="str"/> into <paramref name="out_f"/> and counts characters after <paramref name="seperator"/> into <paramref name="out_decimals"/>. Returns <c>false</c> on parse failure.</summary>
		SFG_API bool to_float(const string_t& str, f32& out_f, u32& out_decimals, char seperator = '.');

		/// <summary>Parses a signed integer from <paramref name="str"/> into <paramref name="out_i"/>. Returns <c>false</c> on parse failure.</summary>
		SFG_API bool to_int(const string_t& str, int& out_i);

		/// <summary>Parses an unsigned 64-bit integer from <paramref name="str"/> into <paramref name="out_i"/>. Returns <c>false</c> on parse failure.</summary>
		SFG_API bool to_big_uint(const string_t& str, u64& out_i);

		/// <summary>Parses <c>"true"</c>/<c>"1"</c> or <c>"false"</c>/<c>"0"</c> (case-sensitive) into <paramref name="out_b"/>. Returns <c>false</c> for any other input.</summary>
		SFG_API bool to_bool(const string_t& str, bool& out_b);
	}

}
