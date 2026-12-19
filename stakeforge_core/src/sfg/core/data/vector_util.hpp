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

#include "core/data/vector.hpp"
#include "core/common/size_definitions.hpp"

namespace sfg
{
	/// <summary>
	/// Convenience search, index, and erase algorithms for <see cref="vector_t"/>.
	/// </summary>
	namespace vector_util
	{

		/// <summary>Finds the first element matching <paramref name="pred"/>, copies it to <paramref name="out_value"/>, and returns <c>true</c>; otherwise returns <c>false</c>.</summary>
		template <typename T, class Predicate> inline bool find(const vector_t<T>& vec, T& out_value, Predicate pred)
		{
			auto it = std::find_if(vec.begin(), vec.end(), pred);

			if (it != vec.end())
			{
				out_value = *it;
				return true;
			}

			return false;
		}

		/// <summary>Returns a const iterator to the first element matching <paramref name="pred"/>, or <c>vec.cend()</c>.</summary>
		template <typename T, class Predicate> inline typename vector_t<T>::const_iterator find_if(const vector_t<T>& vec, Predicate pred)
		{
			return std::find_if(vec.cbegin(), vec.cend(), pred);
		}

		/// <summary>Returns an iterator to the first element matching <paramref name="pred"/>, or <c>vec.end()</c>.</summary>
		template <typename T, class Predicate> inline typename vector_t<T>::iterator find_if(vector_t<T>& vec, Predicate pred)
		{
			return std::find_if(vec.begin(), vec.end(), pred);
		}

		/// <summary>Erases all elements matching <paramref name="pred"/> and returns the number of elements removed.</summary>
		template <typename T, class Predicate> inline u32 erase_if(vector_t<T>& vec, Predicate pred)
		{
			return static_cast<u32>(std::erase_if(vec, pred));
		}

		/// <summary>Erases all elements equal to <paramref name="value"/> using erase-remove and returns the new <c>end()</c> iterator.</summary>
		template <typename T> inline typename vector_t<T>::iterator remove(vector_t<T>& vec, const T& value)
		{
			return vec.erase(std::remove(vec.begin(), vec.end(), value), vec.end());
		}

		/// <summary>Returns the zero-based index of the first element equal to <paramref name="value"/>, or <c>-1</c> if not found.</summary>
		template <typename T> inline i32 index_of(const vector_t<T>& vec, const T& value)
		{
			const i32 sz = static_cast<i32>(vec.size());

			for (i32 i = 0; i < sz; ++i)
			{
				if (vec[i] == value)
					return i;
			}

			return -1;
		}

		/// <summary>Returns the index to select after removing <paramref name="value"/> from <paramref name="vec"/>, or <c>-1</c> if the vector would become empty.</summary>
		template <typename T> inline i32 find_next_index_if_removed(const vector_t<T>& vec, const T& value)
		{
			const i32 currentIndex = index_of(vec, value);

			if (currentIndex == 0)
			{
				if (vec.size() == 1)
					return -1;

				return 0;
			}

			return currentIndex - 1;
		}

		/// <summary>Moves <paramref name="src"/> directly after <paramref name="target"/> in <paramref name="vec"/>.</summary>
		template <typename T> inline void place_after(vector_t<T>& vec, const T& src, const T& target)
		{
			auto it_src	   = std::find(vec.begin(), vec.end(), src);
			auto it_target = std::find(vec.begin(), vec.end(), target);

			if (it_src == vec.end() || it_target == vec.end() || it_src == it_target)
				return;

			if (it_src < it_target)
				std::rotate(it_src, it_src + 1, it_target + 1);
			else
				std::rotate(it_target + 1, it_src, it_src + 1);
		}

		/// <summary>Moves <paramref name="src"/> directly before <paramref name="target"/> in <paramref name="vec"/>.</summary>
		template <typename T> inline void place_before(vector_t<T>& vec, const T& src, const T& target)
		{
			auto it_src	   = std::find(vec.begin(), vec.end(), src);
			auto it_target = std::find(vec.begin(), vec.end(), target);

			if (it_src == vec.end() || it_target == vec.end() || it_src == it_target)
				return;

			if (it_src < it_target)
				std::rotate(it_src, it_src + 1, it_target);
			else
				std::rotate(it_target, it_src, it_src + 1);
		}

		/// <summary>Returns <c>true</c> if <paramref name="vec"/> contains an element equal to <paramref name="data"/>.</summary>
		template <typename T> inline bool contains(const vector_t<T>& vec, const T& data)
		{
			for (const auto& v : vec)
			{
				if (v == data)
					return true;
			}

			return false;
		}

	} // namespace Utilvector
}
