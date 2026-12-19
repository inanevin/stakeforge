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
#include "core/data/vector.hpp"

namespace sfg
{
	/// <summary>
	/// Fixed-capacity contiguous string pool with a coalescing free list.
	/// Each allocation is preceded internally by a 4-byte size header and is guaranteed null-terminated.
	/// </summary>
	class SFG_API text_allocator_t final
	{
	private:
		struct allocation_t
		{
			char*  ptr	= nullptr;
			size_t size = 0;
		};

	public:
		text_allocator_t()									 = default;
		~text_allocator_t()									 = default;
		text_allocator_t(const text_allocator_t&)			 = delete;
		text_allocator_t& operator=(const text_allocator_t&) = delete;
		text_allocator_t(text_allocator_t&&)				 = delete;
		text_allocator_t& operator=(text_allocator_t&&)		 = delete;

		// -----------------------------------------------------------------------------
		// lifecycle
		// -----------------------------------------------------------------------------

		/// <summary>Allocates a zero-initialized backing buffer of <paramref name="capacity"/> bytes.</summary>
		void init(u32 capacity);

		/// <summary>Releases the backing buffer and clears the free list.</summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// memory api
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Allocates a writable buffer for <paramref name="len"/> characters plus a trailing null terminator.
		/// Returns <c>nullptr</c> if capacity is exhausted.
		/// </summary>
		const char* allocate(size_t len);

		/// <summary>
		/// Copies null-terminated <paramref name="text"/> into the pool, reserving at least <c>max(strlen(text) + 1, len)</c> payload bytes (zero-padded if <paramref name="len"/> is larger).
		/// Returns <c>nullptr</c> if <paramref name="text"/> is null or capacity is exhausted.
		/// </summary>
		const char* allocate(const char* text, size_t len = 0);

		/// <summary>Returns a string previously allocated from this pool to the coalescing free list. Safe to call with <c>nullptr</c>.</summary>
		void deallocate(char* ptr);

		/// <summary>Returns a string previously allocated from this pool to the coalescing free list. Safe to call with <c>nullptr</c>.</summary>
		void deallocate(const char* ptr);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns total backing buffer capacity in bytes.</summary>
		inline constexpr size_t get_capacity() const
		{
			return _capacity;
		}

		/// <summary>Returns the current bump watermark offset in bytes.</summary>
		inline constexpr size_t get_head() const
		{
			return _head;
		}

		/// <summary>Returns the raw backing buffer pointer.</summary>
		inline char* get_raw() const
		{
			return _raw;
		}

		/// <summary>Invalidates all active string allocations without releasing the backing buffer.</summary>
		inline void reset()
		{
			_free_list.resize(0);
			_head = 0;
		}

	private:
		void insert_free_allocation_sorted(allocation_t allocation);

		vector_t<allocation_t> _free_list;
		char*				   _raw		 = nullptr;
		u32					   _head	 = 0;
		u32					   _capacity = 0;
	};

}
