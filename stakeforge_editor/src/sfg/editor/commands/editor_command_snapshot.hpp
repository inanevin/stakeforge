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

#include <sfg/core/data/span.hpp>
#include <sfg/core/memory/chunk_allocator.hpp>

#include <memory>

namespace sfg
{
	template <typename T> struct editor_command_snapshot_t
	{
		chunk_handle32_t values = {};
		u32				 count	= 0;

		static editor_command_snapshot_t capture(chunk_allocator_t& storage, const T& previous, const T& post)
		{
			return capture(storage, {.data = &previous, .size = 1}, {.data = &post, .size = 1});
		}

		static editor_command_snapshot_t capture(chunk_allocator_t& storage, span_t<const T> previous, span_t<const T> post)
		{
			SFG_ASSERT(previous.size != 0 && previous.size == post.size);
			SFG_ASSERT(previous.size <= UINT32_MAX / (2 * sizeof(T)));

			const chunk_handle32_t handle = storage.allocate_bytes(2 * previous.size * sizeof(T), alignof(T));
			T*					   data	  = storage.get<T>(handle);
			std::uninitialized_copy_n(previous.data, previous.size, data);
			std::uninitialized_copy_n(post.data, post.size, data + previous.size);
			return {.values = handle, .count = static_cast<u32>(previous.size)};
		}

		const T* get(const chunk_allocator_t& storage, bool undo) const
		{
			return storage.get<T>(values) + (undo ? 0 : count);
		}

		void destroy(chunk_allocator_t& storage)
		{
			std::destroy_n(storage.get<T>(values), 2 * count);
			storage.free(values);
			*this = {};
		}
	};
}
