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

#include "core/common/hashing.hpp"

namespace sfg
{
	/// <summary>
	/// Compile-time type identifier trait specialized via <see cref="SFG_DEFINE_TYPE_ID"/>.
	/// Exposes <c>type_id_t&lt;T&gt;::value</c> as a stable <see cref="sid_t"/> hash of the type name.
	/// </summary>
	template <typename T> struct type_id_t;
}

/// <summary>
/// Specializes <see cref="sfg::type_id_t"/> for <paramref name="Type"/> using the compile-time hash of its spelling.
/// Invoke inside <c>namespace sfg</c>.
/// </summary>
#define SFG_DEFINE_TYPE_ID(Type)                                                                                                                                                                                                                                   \
	template <> struct type_id_t<Type>                                                                                                                                                                                                                             \
	{                                                                                                                                                                                                                                                              \
		static inline constexpr sid_t value = hashing_t::to_sid(#Type);                                                                                                                                                                                            \
	}
