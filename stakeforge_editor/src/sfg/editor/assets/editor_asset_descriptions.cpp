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

#include "editor/assets/editor_asset_descriptions.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	sid_t editor_asset_descriptor_from_reflection_sub_type_id(sid_t sub_type_id)
	{
		if (sub_type_id == SFG_EDITOR_REFLECTION_ASSET_SUB_TYPE_ID_WORLD)
			return "world"_hs;

		switch (resource_type_from_reflection_sub_type_id(sub_type_id))
		{
		case resource_type_e::audio:
			return "audio"_hs;
		case resource_type_e::font:
			return "font"_hs;
		case resource_type_e::mesh:
			return "mesh"_hs;
		case resource_type_e::skeleton:
			return "skeleton"_hs;
		case resource_type_e::animation:
			return "animation"_hs;
		case resource_type_e::material:
			return "material"_hs;
		case resource_type_e::shader:
			return "shader"_hs;
		case resource_type_e::texture:
			return "texture"_hs;
		case resource_type_e::texture_sampler:
			return "texture_sampler"_hs;
		case resource_type_e::physical_material:
			return "physical_material"_hs;
		case resource_type_e::prefab:
			return "prefab"_hs;
		case resource_type_e::cubemap:
			return "cubemap"_hs;
		case resource_type_e::physics_collision_mesh:
			return "physics_collision_mesh"_hs;
		case resource_type_e::sprite:
			return "sprite"_hs;
		case resource_type_e::curve:
			return "curve"_hs;
		case resource_type_e::ragdoll:
			return "ragdoll"_hs;
		case resource_type_e::animation_library:
			return "animation_library"_hs;
		default:
			return NULL_SID;
		}
	}
	void to_json(nlohmann::json& j, const editor_asset_t& asset)
	{
		nlohmann::json embedded_source = asset.embedded_source.empty() ? nlohmann::json(nullptr) : nlohmann::json::parse(asset.embedded_source, nullptr, false);
		nlohmann::json cook_options	   = asset.cook_options.empty() ? nlohmann::json::object() : nlohmann::json::parse(asset.cook_options, nullptr, false);
		nlohmann::json editor_metadata = asset.editor_metadata.empty() ? nlohmann::json(nullptr) : nlohmann::json::parse(asset.editor_metadata, nullptr, false);

		if (embedded_source.is_discarded() || cook_options.is_discarded() || editor_metadata.is_discarded())
			throw nlohmann::json::type_error::create(302, "invalid asset embedded_source, cook_options, or editor_metadata JSON", &j);

		j["embedded_source"] = std::move(embedded_source);
		j["cook_options"]	 = std::move(cook_options);
		j["editor_metadata"] = std::move(editor_metadata);
		j["guid"]			 = asset.guid;
		j["thumbnail_guid"]	 = asset.thumbnail_guid;
		j["source_guid"]	 = asset.source_guid;
		j["descriptor"]		 = asset.descriptor;
	}

	void from_json(const nlohmann::json& j, editor_asset_t& asset)
	{
		const nlohmann::json embedded_source = j.value<nlohmann::json>("embedded_source", nlohmann::json(nullptr));
		const nlohmann::json cook_options	 = j.value<nlohmann::json>("cook_options", nlohmann::json::object());
		const nlohmann::json editor_metadata = j.value<nlohmann::json>("editor_metadata", nlohmann::json(nullptr));

		asset.embedded_source = embedded_source.is_null() ? string_t{} : string_t(embedded_source.dump());
		asset.cook_options	  = cook_options.is_null() ? string_t{} : string_t(cook_options.dump());
		asset.editor_metadata = editor_metadata.is_null() ? string_t{} : string_t(editor_metadata.dump());
		asset.guid			  = j.value<sid_t>("guid", NULL_SID);
		asset.thumbnail_guid  = j.value<sid_t>("thumbnail_guid", NULL_SID);
		asset.source_guid	  = j.value<sid_t>("source_guid", NULL_SID);
		asset.descriptor	  = j.value<sid_t>("descriptor", NULL_SID);
	}
}
