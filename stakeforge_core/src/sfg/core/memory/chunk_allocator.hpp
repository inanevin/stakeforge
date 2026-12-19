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

#include "core/memory/chunk_handle.hpp"
#include "core/memory/memory.hpp"

#include "core/io/assert.hpp"
#include "core/data/vector.hpp"

#include <cstddef>
#include <type_traits>

namespace sfg
{
	/// <summary>
	/// Controls whether empty pages in a <see cref="chunk_allocator_t"/> are retained for reuse or immediately freed back to the heap.
	/// </summary>
	enum class chunk_page_policy_e : u8
	{
		keep,
		release,
	};

	/// <summary>
	/// Paged variable-size allocator with sorted coalescing free lists returning <see cref="chunk_handle32_t"/> handles.
	/// Pointers returned by <see cref="get"/> remain stable while the chunk is live (pages never reallocate).
	/// Caller must call <see cref="uninit"/> before destruction.
	/// </summary>
	class SFG_API chunk_allocator_t final
	{
	public:
		chunk_allocator_t() = default;
		~chunk_allocator_t();
		chunk_allocator_t(const chunk_allocator_t& other)			 = delete;
		chunk_allocator_t& operator=(const chunk_allocator_t& other) = delete;

		/// <summary>
		/// Initializes the allocator with a base page size (rounded up to <c>alignof(std::max_align_t)</c>) and allocates the first page.
		/// </summary>
		void init(size_t page_size, chunk_page_policy_e policy = chunk_page_policy_e::keep);

		/// <summary>Releases all pages and resets allocator state. Asserts if not initialized.</summary>
		void uninit();

		/// <summary>Invalidates all live handles, either resetting pages in place or releasing them according to the configured <see cref="chunk_page_policy_e"/>.</summary>
		void reset();

		/// <summary>
		/// Allocates <paramref name="size"/> bytes aligned to power-of-two <paramref name="alignment"/> (&lt;= <c>alignof(std::max_align_t)</c>), allocating a new page if needed.
		/// </summary>
		chunk_handle32_t allocate_bytes(size_t size, size_t alignment);

		/// <summary>Copies null-terminated string <paramref name="src"/> into a newly allocated chunk.</summary>
		chunk_handle32_t allocate_text(const char* src);

		/// <summary>Returns the null-terminated string stored at <paramref name="handle"/>, or <c>nullptr</c> if <paramref name="handle"/> is null.</summary>
		const char* get_text(chunk_handle32_t handle) const;

		/// <summary>Frees <paramref name="handle"/>, zero-fills its bytes, coalesces adjacent free blocks, and reclaims the page if it becomes empty.</summary>
		void free(chunk_handle32_t handle);

		/// <summary>Allocates and default-constructs <paramref name="count"/> trivially copyable, trivially destructible elements of type <typeparamref name="T"/>.</summary>
		template <typename T> inline chunk_handle32_t allocate(size_t count)
		{
			static_assert(std::is_trivially_copyable_v<T>, "chunk_allocator_t typed allocation only supports trivially copyable types");
			static_assert(std::is_trivially_destructible_v<T>, "chunk_allocator_t typed allocation only supports trivially destructible types");

			SFG_ASSERT(count != 0);
			SFG_ASSERT(sizeof(T) <= UINT32_MAX);
			SFG_ASSERT(count <= UINT32_MAX / sizeof(T));

			const chunk_handle32_t ret = allocate_bytes(sizeof(T) * count, alignof(T));
			T*					   ptr = get<T>(ret);

			for (size_t i = 0; i < count; ++i)
				std::construct_at(&ptr[i]);

			return ret;
		}

		/// <summary>Allocates and default-constructs <paramref name="count"/> elements of <typeparamref name="T"/> and writes the resolved pointer to <paramref name="out"/>.</summary>
		template <typename T> inline chunk_handle32_t allocate(size_t count, T*& out)
		{
			const chunk_handle32_t ret = allocate<T>(count);

			out = get<T>(ret);

			return ret;
		}

		/// <summary>Resolves a live non-null <paramref name="handle"/> to a typed pointer. Asserts that <paramref name="handle"/> is non-null.</summary>
		template <typename T> T* get(chunk_handle32_t handle)
		{
			SFG_ASSERT(handle.size != 0);

			return reinterpret_cast<T*>(_pages[handle.page].raw + handle.head);
		}

		/// <summary>Resolves a live non-null <paramref name="handle"/> to a const typed pointer. Asserts that <paramref name="handle"/> is non-null.</summary>
		template <typename T> const T* get(chunk_handle32_t handle) const
		{
			SFG_ASSERT(handle.size != 0);

			return reinterpret_cast<const T*>(_pages[handle.page].raw + handle.head);
		}

		/// <summary>Returns total currently allocated page capacity across all active pages in bytes.</summary>
		inline size_t get_capacity() const
		{
			return _capacity;
		}

	private:
		struct free_chunk_t
		{
			u32 head = 0;
			u32 size = 0;
		};

		struct page_t
		{
			vector_t<free_chunk_t> free_chunks		= {}; // ALWAYS kept sorted by head
			u8*					   raw				= nullptr;
			u32					   head				= 0;
			u32					   capacity			= 0;
			u32					   live_allocations = 0;
			u32					   next_free_page	= UINT32_MAX;
		};

		u32	 allocate_page(u32 size);
		void release_page(u32 index);
		// Insert while keeping order and coalescing neighbors.
		void insert_free_chunk_sorted(page_t& page, free_chunk_t chunk);

		vector_t<page_t>	_pages	   = {};
		size_t				_capacity  = 0;
		u32					_page_size = 0;
		u32					_free_page = UINT32_MAX;
		chunk_page_policy_e _policy	   = chunk_page_policy_e::keep;
	};

	using chunk_allocator32_t = chunk_allocator_t;
}
