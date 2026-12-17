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
#include "core/io/assert.hpp"

namespace sfg
{
	/// <summary>
	/// Thread-local linear scratch allocator reset once per frame by the engine runtime.
	/// Allocations live only until the owning thread's next <see cref="reset"/>; do not persist pointers across frames.
	/// </summary>
	class SFG_API frame_allocator_tls_t
	{
	public:
		/// <summary>[Engine Internal] Thread-local backing state for <see cref="frame_allocator_tls_t"/>.</summary>
		struct frame_allocator_state_t
		{
			size_t _capacity	   = 0;
			size_t _allocated_size = 0;
			size_t _head		   = 0;
			u8*	   _raw			   = nullptr;
			u8	   _owns		   = 0;
		};

	public:
		/// <summary>[Engine Internal] Allocates an owned thread-local scratch arena of <paramref name="size"/> bytes on the calling thread. Throws <c>std::bad_alloc</c> on OOM.</summary>
		static void init(size_t size, size_t alignment = alignof(std::max_align_t));

		/// <summary>[Engine Internal] Binds a caller-owned scratch buffer of <paramref name="size"/> bytes to the calling thread.</summary>
		static void init(u8* existing, size_t size);

		/// <summary>[Engine Internal] Releases the calling thread's scratch arena if owned and resets its state.</summary>
		static void uninit();

		/// <summary>[Engine Internal] Rewinds the calling thread's scratch arena cursor to zero, invalidating all prior frame allocations.</summary>
		static void reset();

		/// <summary>
		/// Allocates <paramref name="size"/> bytes aligned to power-of-two <paramref name="alignment"/> from the calling thread's frame arena.
		/// Asserts and throws <c>std::bad_alloc</c> if the arena is exhausted.
		/// </summary>
		static void* allocate(size_t size, size_t alignment);

		/// <summary>Returns <c>true</c> if the calling thread has an initialized frame arena.</summary>
		static bool is_init();

		/// <summary>Returns the calling thread's frame arena capacity in bytes.</summary>
		static size_t get_capacity();

		/// <summary>Returns the calling thread's current allocated byte offset.</summary>
		static size_t get_head();
	};

	/// <summary>
	/// STL-compatible stateless allocator backed by <see cref="frame_allocator_tls_t"/> (used by <c>frame_vector</c> and <c>frame_string</c>).
	/// <c>deallocate</c> is a no-op; all memory is reclaimed at the end of the frame on the allocating thread.
	/// </summary>
	template <class T> struct frame_allocator_t
	{
		typedef T value_type;

		using propagate_on_container_move_assignment = std::true_type;
		using is_always_equal						 = std::true_type;

		frame_allocator_t() = default;

		template <class U> constexpr frame_allocator_t(const frame_allocator_t<U>&) noexcept
		{
		}

		[[nodiscard]] T* allocate(std::size_t n)
		{
			if (n > std::numeric_limits<std::size_t>::max() / sizeof(T))
			{
				SFG_ASSERT(false);
				return nullptr;
			}

			if (n == 0)
			{
				SFG_ASSERT(false);
				return nullptr;
			}

			return static_cast<T*>(frame_allocator_tls_t::allocate(n * sizeof(T), alignof(T)));
		}

		void deallocate(T*, std::size_t) noexcept
		{
		}
	};

	template <class T, class U> bool operator==(const frame_allocator_t<T>&, const frame_allocator_t<U>&)
	{
		return true;
	}

	template <class T, class U> bool operator!=(const frame_allocator_t<T>&, const frame_allocator_t<U>&)
	{
		return false;
	}

}
