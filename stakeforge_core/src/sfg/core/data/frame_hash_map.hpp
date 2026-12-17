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

#include "core/data/hash_map.hpp"
#include "core/data/pair.hpp"
#include "core/memory/frame_allocator.hpp"

namespace sfg
{
	/// <summary>
	/// Flat hash map backed by the calling thread's <see cref="frame_allocator_tls_t"/> scratch arena.
	/// Valid only for the current frame; never store across frame boundaries.
	/// </summary>
	template <typename T, typename U, typename Hash = phmap::priv::hash_default_hash<T>, typename Eq = phmap::priv::hash_default_eq<T>> using frame_hash_map_t = phmap::flat_hash_map<T, U, Hash, Eq, frame_allocator_t<pair_t<const T, U>>>;
}
