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

namespace sfg
{
	class world_t;
	class plugin_type_schema_t;
	struct plugin_type_schema_delta_t;

	/// <summary>
	/// [Engine Internal] Utilities for migrating world component storage across game plugin hot-reloads.
	/// </summary>
	class SFG_API world_component_util_t final
	{
	public:
		/// <summary>[Engine Internal] Migrates plugin-defined component tables in <paramref name="world"/> from <paramref name="previous"/> to <paramref name="current"/> according to <paramref name="delta"/>.</summary>
		static void apply_plugin_type_schema(world_t& world, const plugin_type_schema_t& previous, const plugin_type_schema_t& current, const plugin_type_schema_delta_t& delta);
	};
}
