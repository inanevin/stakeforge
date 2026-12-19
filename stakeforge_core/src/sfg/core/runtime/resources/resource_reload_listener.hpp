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

#include "core/runtime/resources/resource_type.hpp"

#include "core/common/size_definitions.hpp"
#include "core/memory/pool_handle.hpp"

namespace sfg
{
	class resource_manager_t;
	struct resource_reload_listener_tag_t;

	/// <summary>Generational handle identifying a registered resource reload listener in <see cref="resource_manager_t"/>.</summary>
	using resource_reload_listener_handle_t = pool_handle_t<u32, resource_reload_listener_tag_t>;

	/// <summary>Callback signature invoked by <see cref="resource_manager_t"/> after a resource finishes hot-reloading.</summary>
	using resource_reload_listener_fn = void (*)(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data);
}
