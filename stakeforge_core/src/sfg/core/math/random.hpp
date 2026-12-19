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
#include <random>

namespace sfg
{
	/// <summary>
	/// Pseudo-random number generation helpers providing both a shared <c>std::mt19937</c> generator and fast stateless/explicit-state 32-bit PRNG functions.
	/// </summary>
	namespace random
	{
		/// <summary>Returns the shared Mersenne Twister engine.</summary>
		SFG_API std::mt19937& rng();

		/// <summary>Reseeds the shared <see cref="rng"/> engine.</summary>
		SFG_API void seed_rng(u64 seed);

		/// <summary>Returns a uniform random float in <c>[0, 1)</c> from the shared generator.</summary>
		SFG_API f32 random_01();

		/// <summary>Returns a uniform random integer in the inclusive range <c>[min_inclusive, max_inclusive]</c> from the shared generator.</summary>
		SFG_API int random_int(int min_inclusive, int max_inclusive);

		/// <summary>Advances explicit PRNG <paramref name="state"/> and returns the next 32-bit unsigned value (thread-safe when callers own <paramref name="state"/>).</summary>
		SFG_API u32 next_u32(u32& state);

		/// <summary>Advances explicit PRNG <paramref name="state"/> and returns a uniform float in <c>[0, 1)</c>.</summary>
		SFG_API f32 random_01(u32& state);

		/// <summary>Advances explicit PRNG <paramref name="state"/> and returns a uniform float in <c>[minimum, maximum)</c>.</summary>
		SFG_API f32 random_range(u32& state, f32 minimum, f32 maximum);
	}

}
