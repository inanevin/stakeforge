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

#include "core/common/type_id.hpp"

#include "core/runtime/resources/common_resources.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/vendor/nhlohmann/json.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Single asset declaration entry parsed from a JSON resource manifest.
	/// </summary>
	struct resource_manifest_entry_t
	{
		string_t		name;
		string_t		path;
		nlohmann::json	config;
		resource_type_e type		= resource_type_e::invalid;
		bool			editor_only = false;
	};

	/// <summary>
	/// [Engine Internal] Collection of <see cref="resource_manifest_entry_t"/> declarations loaded from a manifest file.
	/// </summary>
	struct SFG_API resource_manifest_t
	{
		vector_t<resource_manifest_entry_t> resources;

		/// <summary>[Engine Internal] Parses resource manifest entries from the JSON file at <paramref name="path"/>.</summary>
		/// <returns><c>true</c> if the manifest was opened and parsed successfully.</returns>
		bool load_from_file(const char* path);
	};

	SFG_DEFINE_TYPE_ID(resource_manifest_entry_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="resource_manifest_entry_t"/>.</summary>
	struct resource_manifest_entry_reflection_t
	{
		resource_manifest_entry_reflection_t();
	};

}
