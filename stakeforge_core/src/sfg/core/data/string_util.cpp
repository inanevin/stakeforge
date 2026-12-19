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

#include "core/data/string_util.hpp"
#include "core/memory/memory.hpp"
#include "core/io/assert.hpp"
#include <charconv>
#include <cstdlib>

#ifdef SFG_PLATFORM_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#ifdef SFG_COMPILER_MSVC
#pragma warning(push)
#pragma warning(disable : 4996)
#pragma warning(disable : 4333)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif

namespace sfg
{
	namespace string_util
	{
		bool contains_case_insensitive(const char* text, size_t text_size, const char* search, size_t search_size)
		{
			if (search_size == 0)
				return true;
			if (search_size > text_size)
				return false;

			const char* match = std::search(text, text + text_size, search, search + search_size, [](unsigned char left, unsigned char right) { return std::tolower(left) == std::tolower(right); });
			return match != text + text_size;
		}

		wstring_t to_wstr(const string_t& str)
		{
			return char_to_wchar(str.c_str());
		}

		string_t wchar_to_char(const wchar_t* wch)
		{
			if (wch == nullptr || wch[0] == L'\0')
				return {};

#ifdef SFG_PLATFORM_WINDOWS
			const int needed = WideCharToMultiByte(CP_UTF8, 0, wch, -1, nullptr, 0, nullptr, nullptr);

			if (needed <= 1)
				return {};

			string_t result(static_cast<size_t>(needed - 1), '\0');
			WideCharToMultiByte(CP_UTF8, 0, wch, -1, result.data(), needed, nullptr, nullptr);
			return result;
#else
			const size_t needed = std::wcstombs(nullptr, wch, 0);

			if (needed == static_cast<size_t>(-1) || needed == 0)
				return {};

			string_t result(needed, '\0');
			std::wcstombs(result.data(), wch, needed + 1);
			return result;
#endif
		}

		wstring_t char_to_wchar(const char* ch)
		{
			if (ch == nullptr || ch[0] == '\0')
				return {};

#ifdef SFG_PLATFORM_WINDOWS
			const int needed = MultiByteToWideChar(CP_UTF8, 0, ch, -1, nullptr, 0);

			if (needed <= 1)
				return {};

			wstring_t result(static_cast<size_t>(needed - 1), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, ch, -1, result.data(), needed);
			return result;
#else
			const size_t needed = std::mbstowcs(nullptr, ch, 0);

			if (needed == static_cast<size_t>(-1) || needed == 0)
				return {};

			wstring_t result(needed, L'\0');
			std::mbstowcs(result.data(), ch, needed + 1);
			return result;
#endif
		}

		void replace_all(string_t& str, const string_t& to_replace, const string_t& replacement)
		{
			if (to_replace.empty())
				return;

			std::string result;
			result.reserve(str.size());

			size_t pos = 0;
			while (pos < str.size())
			{
				size_t found = str.find(to_replace, pos);
				if (found == std::string::npos)
				{
					result.append(str, pos, str.size() - pos);
					break;
				}
				result.append(str, pos, found - pos);
				result.append(replacement);
				pos = found + to_replace.size();
			}
			str = result;
		}

		bool to_float(const string_t& str, f32& out_f, u32& out_decimals, char separator)
		{
			try
			{
				const std::size_t pos = str.find(separator);

				if (pos != std::string::npos)
					out_decimals = static_cast<u32>(str.length() - pos - 1);

				out_f = std::stof(str);
				return true;
			}
			catch (const std::exception& e)
			{
				return false;
			}
		}

		bool to_int(const string_t& str, int& out_i)
		{
			try
			{
				out_i = std::stoi(str);
				return true;
			}
			catch (const std::exception& e)
			{
				return false;
			}
		}

		bool to_big_uint(const string_t& str, u64& out_i)
		{
			try
			{
				out_i = static_cast<u64>(std::stoull(str));
				return true;
			}
			catch (const std::exception& e)
			{
				return false;
			}
		}

		bool to_bool(const string_t& str, bool& out_b)
		{
			if (str == "true" || str == "1")
			{
				out_b = true;
				return true;
			}
			if (str == "false" || str == "0")
			{
				out_b = false;
				return true;
			}
			return false;
		}

		string_t remove_all_except_first(const string_t& str, const string_t& delimiter)
		{
			string_t result = str;

			if (delimiter.empty())
				return result;

			std::size_t pos = result.find(delimiter);

			if (pos != std::string::npos)
			{
				pos += delimiter.size();
				std::size_t next = result.find(delimiter, pos);

				while (next != std::string::npos)
				{
					result.erase(next, delimiter.size());
					next = result.find(delimiter, next);
				}
			}

			return result;
		}

		int append_float(f32 value, char* target_buffer, u32 max_chars, u32 decimals, bool null_term)
		{
			SFG_ASSERT(decimals < max_chars);
			SFG_ASSERT(max_chars <= 16);
			int	 written = 0;
			char float_buf[16];

			for (int precision = decimals; precision >= 0; --precision)
			{
				written = snprintf(float_buf, sizeof(float_buf), "%.*f", precision, value);
				if (written <= static_cast<int>(max_chars))
					break;
			}

			SFG_MEMCPY(target_buffer, float_buf, written);

			if (null_term)
				target_buffer[written] = '\0';
			return written;
		}

		void split(vector_t<string_t>& out, const string_t& str, const string_t& split)
		{
			size_t start = 0, end = str.find(split.c_str());
			while (end != string_t::npos)
			{
				const auto aq = str.substr(start, end - start);
				out.push_back(aq);
				start = end + split.size();
				end	  = str.find(split.c_str(), start);
			}
			out.push_back(str.substr(start));
		}

		void to_lower(string_t& input)
		{
			for (char& c : input)
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}

		void to_upper(string_t& input)
		{
			for (char& c : input)
				c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		}

		string_t to_pascal_case(const char* str)
		{
			SFG_ASSERT(str != nullptr);

			string_t result		= {};
			bool	 capitalize = true;

			result.reserve(std::strlen(str));

			for (const char* current = str; *current != '\0'; ++current)
			{
				const unsigned char character = static_cast<unsigned char>(*current);

				if (!std::isalnum(character))
				{
					capitalize = true;
					continue;
				}

				result.push_back(capitalize ? static_cast<char>(std::toupper(character)) : static_cast<char>(character));
				capitalize = false;
			}

			return result;
		}

		void remove_whitespace(string_t& str)
		{
			size_t write = 0;
			for (size_t read = 0; read < str.size(); ++read)
			{
				if (!std::isspace(static_cast<unsigned char>(str[read])))
				{
					str[write++] = str[read];
				}
			}
			str.resize(write);
		}
	}
}

#ifdef SFG_COMPILER_MSVC
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif
