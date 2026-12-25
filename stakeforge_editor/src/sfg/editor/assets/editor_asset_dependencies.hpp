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

#include "editor/editor_exports.hpp"

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	struct editor_asset_t;

	struct editor_asset_dependency_t
	{
		sid_t			sid		  = NULL_SID;
		resource_type_e type	  = resource_type_e::invalid;
		bool			generated = false;
	};

	class SFG_EDITOR_API editor_asset_dependencies_t final
	{
	public:
		editor_asset_dependencies_t()											   = delete;
		~editor_asset_dependencies_t()											   = delete;
		editor_asset_dependencies_t(const editor_asset_dependencies_t&)			   = delete;
		editor_asset_dependencies_t& operator=(const editor_asset_dependencies_t&) = delete;

		/// <summary>Collects resource references and optionally prepares generated dependencies in the supplied cache directory.</summary>
		static bool fetch_dependencies(const editor_asset_t& asset, vector_t<editor_asset_dependency_t>& out_dependencies, const char* cache_dir = nullptr);

		/// <summary>Collects dependencies directly from a parsed source document.</summary>
		static bool fetch_dependencies(sid_t descriptor, const nlohmann::json& source, vector_t<editor_asset_dependency_t>& out_dependencies, const char* cache_dir = nullptr);
	};
}
