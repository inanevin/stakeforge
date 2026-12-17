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

#ifdef SFG_COMPILER_MSVC
#include <malloc.h>
#else
#include <cstdlib>
#endif

#include <memory>
/// <summary>Engine wrapper for <c>memcpy</c>; use instead of calling <c>std::memcpy</c> directly.</summary>
#define SFG_MEMCPY(...) memcpy(__VA_ARGS__)

/// <summary>Engine wrapper for <c>memmove</c>; use instead of calling <c>std::memmove</c> directly.</summary>
#define SFG_MEMMOVE(...) memmove(__VA_ARGS__)

/// <summary>Engine wrapper for <c>memset</c>; use instead of calling <c>std::memset</c> directly.</summary>
#define SFG_MEMSET(...) memset(__VA_ARGS__)

/// <summary>Engine wrapper for <c>memcmp</c>; use instead of calling <c>std::memcmp</c> directly.</summary>
#define SFG_MEMCMP(...) memcmp(__VA_ARGS__)

namespace sfg
{
	/// <summary>Allocates <paramref name="size"/> uninitialized bytes and records the allocation with the debug memory tracer. Free with <see cref="free_traced"/>.</summary>
	SFG_API void* malloc_traced(size_t size);

	/// <summary>Frees a block returned by <see cref="malloc_traced"/> and notifies the debug memory tracer.</summary>
	SFG_API void free_traced(void* ptr);

	/// <summary>Allocates <paramref name="size"/> bytes aligned to <paramref name="alignment"/> (power of two) and records it with the debug memory tracer. Must be freed with <see cref="aligned_free_traced"/>, not <see cref="free_traced"/>.</summary>
	SFG_API void* aligned_malloc_traced(size_t alignment, size_t size);

	/// <summary>Frees an aligned block returned by <see cref="aligned_malloc_traced"/> and notifies the debug memory tracer.</summary>
	SFG_API void aligned_free_traced(void* ptr);

	/// <summary>
	/// Allocates aligned traced memory and constructs a single <typeparamref name="T"/> in place.
	/// Throws <c>std::bad_alloc</c> on allocation failure; free with <see cref="sfg_delete"/>.
	/// </summary>
	template <typename T, typename... Args> T* sfg_new(Args&&... args)
	{
		static_assert(!std::is_array_v<T>);

		T* const object = static_cast<T*>(aligned_malloc_traced(alignof(T), sizeof(T)));

		if (object == nullptr)
			throw std::bad_alloc{};

		try
		{
			return std::construct_at(object, std::forward<Args>(args)...);
		}
		catch (...)
		{
			aligned_free_traced(object);

			throw;
		}
	}

	/// <summary>
	/// Destroys and frees an object created with <see cref="sfg_new"/>. Safe to call with <c>nullptr</c>.
	/// </summary>
	template <typename T> void sfg_delete(T* object)
	{
		static_assert(!std::is_array_v<T>);

		if (object == nullptr)
			return;

		std::destroy_at(object);
		aligned_free_traced(object);
	}
}

/// <summary>Allocates <paramref name="SIZE"/> traced bytes; pair with <see cref="SFG_FREE"/>.</summary>
#define SFG_MALLOC(SIZE) sfg::malloc_traced(SIZE)

/// <summary>Frees memory allocated with <see cref="SFG_MALLOC"/>.</summary>
#define SFG_FREE(PTR) sfg::free_traced(PTR)

/// <summary>Allocates <paramref name="SIZE"/> traced bytes aligned to <paramref name="ALIGNMENT"/>; pair with <see cref="SFG_ALIGNED_FREE"/>.</summary>
#define SFG_ALIGNED_MALLOC(ALIGNMENT, SIZE) sfg::aligned_malloc_traced(ALIGNMENT, SIZE)

/// <summary>Frees memory allocated with <see cref="SFG_ALIGNED_MALLOC"/>.</summary>
#define SFG_ALIGNED_FREE(PTR) sfg::aligned_free_traced(PTR)
