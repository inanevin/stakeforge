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

#include "core/memory/memory.hpp"
#include "core/common/size_definitions.hpp"
#include "core/io/assert.hpp"
#include <type_traits>

namespace sfg
{
	/// <summary>
	/// Fixed-capacity linear bump allocator supporting owned or externally borrowed backing buffers.
	/// Individual allocations cannot be freed; call <see cref="reset"/> to reclaim the entire buffer at once.
	/// Owning instances assert that <see cref="uninit"/> is called before destruction.
	/// </summary>
	class SFG_API bump_allocator_t
	{
	public:
		/// <summary>Allocates an owned backing buffer of <paramref name="sz"/> bytes aligned to <paramref name="alignment"/>.</summary>
		void init(size_t sz, size_t alignment);

		/// <summary>Initializes the allocator over caller-owned memory <paramref name="existing"/> of length <paramref name="sz"/> bytes.</summary>
		void init(u8* existing, size_t sz);

		/// <summary>Releases the backing buffer if owned and clears the raw pointer.</summary>
		void uninit();

		bump_allocator_t()										   = default;
		bump_allocator_t& operator=(const bump_allocator_t& other) = delete;
		bump_allocator_t(const bump_allocator_t& other)			   = delete;
		~bump_allocator_t()
		{
			SFG_ASSERT(!_owns || _raw == nullptr);
		}

		/// <summary>
		/// Allocates <paramref name="size"/> raw bytes aligned to <paramref name="alignment"/>.
		/// Asserts that <paramref name="size"/> fits in the remaining capacity; returns <c>nullptr</c> if alignment padding exceeds remaining space.
		/// </summary>
		void* allocate(size_t size, size_t alignment = 1);

		/// <summary>Resets the bump cursor to zero without releasing the backing buffer.</summary>
		inline void reset()
		{
			_head = 0;
		}

		/// <summary>
		/// Allocates uninitialized aligned storage for <paramref name="count"/> trivially copyable and trivially destructible elements.
		/// Returns <c>nullptr</c> if <paramref name="count"/> is 0.
		/// </summary>
		template <typename T, typename... Args> T* allocate(size_t count, Args&&... args)
		{
			static_assert(std::is_trivially_copyable_v<T>, "bump_allocator_t typed allocation only supports trivially copyable types");
			static_assert(std::is_trivially_destructible_v<T>, "bump_allocator_t typed allocation only supports trivially destructible types");
			static_assert(sizeof...(Args) == 0, "bump_allocator_t typed allocation does not construct objects; use only trivial raw allocation");

			if (count == 0)
				return nullptr;

			void* ptr	   = allocate(sizeof(T) * count, std::alignment_of<T>::value);
			T*	  arrayPtr = reinterpret_cast<T*>(ptr);
			return arrayPtr;
		}

		/// <summary>
		/// Allocates aligned storage and copies one or more trivially copyable values sequentially into the buffer.
		/// Returns <c>nullptr</c> if alignment padding exceeds remaining space.
		/// </summary>
		template <typename T, typename... Args> T* emplace_aux(T first_value, Args&&... remaining_values)
		{
			static_assert(std::is_trivially_copyable_v<T>, "bump_allocator_t::emplace_aux only supports trivially copyable types");
			static_assert(std::is_trivially_destructible_v<T>, "bump_allocator_t::emplace_aux only supports trivially destructible types");

			constexpr size_t count = 1 + sizeof...(Args);
			T*				 dst   = allocate<T>(count);

			if (dst == nullptr)
				return nullptr;

			const T values[count] = {first_value, static_cast<T>(std::forward<Args>(remaining_values))...};
			SFG_MEMCPY(dst, values, sizeof(values));

			return dst;
		}

		/// <summary>Returns total backing buffer capacity in bytes.</summary>
		inline size_t get_size() const
		{
			return _size;
		}

		/// <summary>Returns the current allocated offset in bytes.</summary>
		inline size_t get_head() const
		{
			return _head;
		}

	private:
		size_t _size = 0;
		size_t _head = 0;
		void*  _raw	 = nullptr;
		u8	   _owns = 0;
	};
}
