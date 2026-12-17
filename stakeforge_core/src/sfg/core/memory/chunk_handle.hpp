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

namespace sfg
{
	/// <summary>
	/// Non-generational page/offset/size handle identifying a variable-size allocation inside <see cref="chunk_allocator_t"/>.
	/// Evaluates to <c>false</c> when <c>size == 0</c> (null handle).
	/// </summary>
	struct chunk_handle32_t
	{
		u32 page = 0;
		u32 head = 0;
		u32 size = 0;

		explicit operator bool() const
		{
			return size != 0;
		}

		bool operator==(chunk_handle32_t other) const
		{
			return page == other.page && head == other.head && size == other.size;
		}

		bool operator!=(chunk_handle32_t other) const
		{
			return (page != other.page) || (head != other.head) || (size != other.size);
		}
	};
}
