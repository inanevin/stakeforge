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

#include <stdlib.h>
#include <new>
#include <limits>

#undef max

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Raw <c>malloc</c>/<c>free</c> allocator bypassing <see cref="memory_tracer_t"/> to prevent recursive tracking inside internal hash maps.
	/// </summary>
	template <class T> struct malloc_allocator_map_t
	{
		typedef size_t	  size_type;
		typedef ptrdiff_t difference_type;
		typedef T*		  pointer;
		typedef const T*  const_pointer;
		typedef T&		  reference;
		typedef const T&  const_reference;
		typedef T		  value_type;

		template <class U> struct rebind
		{
			typedef malloc_allocator_map_t<U> other;
		};

		malloc_allocator_map_t() noexcept									 = default;
		malloc_allocator_map_t(const malloc_allocator_map_t& other) noexcept = default;
		~malloc_allocator_map_t() noexcept									 = default;

		template <class U> malloc_allocator_map_t(const malloc_allocator_map_t<U>& other) noexcept
		{
		}

		pointer address(reference x) const noexcept
		{
			return &x;
		}

		const_pointer address(const_reference x) const noexcept
		{
			return &x;
		}

		pointer allocate(size_type s, const void* hint = nullptr)
		{
			if (s == 0)
				return nullptr;

			pointer temp = static_cast<pointer>(malloc(s * sizeof(T)));

			if (temp == nullptr)
				throw std::bad_alloc();

			return temp;
		}

		void deallocate(pointer p, size_type count) noexcept
		{
			free(p);
		}

		size_type max_size() const noexcept
		{
			return std::numeric_limits<size_t>::max() / sizeof(T);
		}

		void construct(pointer p, const T& val)
		{
			new (static_cast<void*>(p)) T(val);
		}

		void destroy(pointer p)
		{
			p->~T();
		}
	};

}
