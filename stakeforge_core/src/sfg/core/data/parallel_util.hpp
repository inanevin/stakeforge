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

#include "core/common/size_definitions.hpp"
#include <execution>

namespace sfg::parallel_util
{
#define PARALLEL_RANGE_MAX_CHUNKS 128

	/// <summary>
	/// Splits <c>[0, count)</c> into at most <c>PARALLEL_RANGE_MAX_CHUNKS</c> contiguous chunks of at least <paramref name="min_items_per_chunk"/> items and invokes <c>fn(u32 begin, u32 end)</c> in parallel via <c>std::execution::par</c>.
	/// Runs inline on the calling thread when fewer than 2 chunks are produced.
	/// </summary>
	template <typename F> void for_each_range(u32 count, u32 min_items_per_chunk, const F& fn)
	{
		const u32 available_chunks = count / min_items_per_chunk;
		const u32 chunk_count	   = available_chunks < PARALLEL_RANGE_MAX_CHUNKS ? available_chunks : PARALLEL_RANGE_MAX_CHUNKS;

		if (chunk_count < 2)
		{
			fn(0, count);
			return;
		}

		u32 chunk_indices[PARALLEL_RANGE_MAX_CHUNKS] = {};

		for (u32 i = 0; i < chunk_count; ++i)
			chunk_indices[i] = i;

		std::for_each(std::execution::par, chunk_indices, chunk_indices + chunk_count, [&](u32 chunk_index) {
			const u32 begin = static_cast<u32>(static_cast<u64>(count) * chunk_index / chunk_count);
			const u32 end	= static_cast<u32>(static_cast<u64>(count) * (chunk_index + 1) / chunk_count);
			fn(begin, end);
		});
	}
}
