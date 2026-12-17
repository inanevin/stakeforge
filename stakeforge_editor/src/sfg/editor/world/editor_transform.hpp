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

#include <sfg/core/common/size_definitions.hpp>

namespace sfg
{
	enum class editor_transform_control_type_e : u8
	{
		invalid,
		move,
		rotate,
		scale,
	};

	enum class editor_transform_locality_e : u8
	{
		invalid,
		local,
		world,
	};

	enum class editor_transform_snapping_e : u8
	{
		invalid,
		none,
		default_,
	};

	enum class editor_transform_pivot_e : u8
	{
		invalid,
		anchor,
		center,
	};

}
