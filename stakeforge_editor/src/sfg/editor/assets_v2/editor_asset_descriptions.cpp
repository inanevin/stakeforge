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

#include "editor/assets_v2/editor_asset_descriptions.hpp"

#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void to_json(nlohmann::json& j, const editor_asset_v2_t& asset)
	{
		j["embedded_source"] = asset.embedded_source;
		j["cook_options"]	 = asset.cook_options;
		j["guid"]			 = asset.guid;
		j["thumbnail_guid"]	 = asset.thumbnail_guid;
		j["source_guid"]	 = asset.source_guid;
		j["descriptor"]		 = asset.descriptor;
	}

	void from_json(const nlohmann::json& j, editor_asset_v2_t& asset)
	{
		asset.embedded_source = j.value<string_t>("embedded_source", {});
		asset.cook_options	  = j.value<string_t>("cook_options", {});
		asset.guid			  = j.value<sid_t>("guid", NULL_SID);
		asset.thumbnail_guid  = j.value<sid_t>("thumbnail_guid", NULL_SID);
		asset.source_guid	  = j.value<sid_t>("source_guid", NULL_SID);
		asset.descriptor	  = j.value<sid_t>("descriptor", NULL_SID);
	}
}
