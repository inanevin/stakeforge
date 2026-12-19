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
#include "core/memory/pool_handle.hpp"

namespace sfg
{
	/// <summary>[Engine Internal] Type tag distinguishing <see cref="render_resource_handle_t"/> from other pool handles.</summary>
	struct render_resource_tag_t
	{
	};

	/// <summary>Opaque generational handle referencing a GPU resource managed asynchronously by <see cref="render_resources_t"/>.</summary>
	typedef pool_handle_t<u32, render_resource_tag_t> render_resource_handle_t;

}
