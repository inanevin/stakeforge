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

#include "editor/assets_v2/editor_asset_validator_v2.hpp"
#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/shader_cook.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>

namespace sfg
{
	bool editor_asset_validator_v2_t::resolve_shader_source_full_path(const editor_asset_manager_v2_t& manager, sid_t shader_guid, string_t& out_full_path)
	{
		out_full_path.resize(0);

		if (shader_guid == NULL_SID)
			return false;

		const editor_asset_v2_t* shader_asset = manager.find_asset(shader_guid);

		if (shader_asset == nullptr || shader_asset->descriptor != "shader"_hs)
		{
			SFG_ERR("material validation failed: shader asset {0} not found", shader_guid);
			return false;
		}

		const editor_asset_source_v2_t* shader_source = manager.find_source(shader_asset->source_guid);

		if (shader_source == nullptr || shader_source->relative_path.empty())
		{
			SFG_ERR("material validation failed: shader source {0} not found for shader {1}", shader_asset->source_guid, shader_guid);
			return false;
		}

		const string_t& root_path = shader_source->is_engine_asset ? editor_directories_t::get_editor_assets() : editor_project_t::get()._runtime.assets_path;

		if (root_path.empty())
			return false;

		out_full_path = root_path;
		out_full_path += shader_source->relative_path;
		file_system_t::fix_path(out_full_path);

		if (!file_system_t::exists(out_full_path.c_str()))
		{
			SFG_ERR("material validation failed: shader source file missing at {0}", out_full_path);
			out_full_path.resize(0);
			return false;
		}

		return true;
	}

	bool editor_asset_validator_v2_t::validate_material_def_with_shader_path(const char* shader_source_full_path, material_def_t& in_out_material)
	{
		if (in_out_material.shader == NULL_RESOURCE_HANDLE || shader_source_full_path == nullptr || shader_source_full_path[0] == '\0')
			return false;

		shader_data_definition_t shader_def = {};

		if (!shader_cooker::parse_data_definition_from_file(shader_source_full_path, shader_def))
		{
			SFG_ERR("material validation failed: could not parse shader definition from {0}", shader_source_full_path);
			return false;
		}

		material_def_t normalized	 = material_def_from_shader_def(shader_def, in_out_material.shader);
		normalized.blend_mode		 = in_out_material.blend_mode;
		normalized.write_shadows	 = in_out_material.write_shadows;
		normalized.write_reflections = in_out_material.write_reflections;
		normalized.double_sided		 = in_out_material.double_sided;
		normalized.use_alpha_cutoff	 = in_out_material.use_alpha_cutoff;

		for (material_texture_value_t& texture : normalized.textures)
		{
			const auto it = std::find_if(in_out_material.textures.begin(), in_out_material.textures.end(), [&](const material_texture_value_t& value) { return value.name == texture.name; });

			if (it != in_out_material.textures.end())
				texture.texture = it->texture;
		}

		for (material_sampler_value_t& sampler : normalized.samplers)
		{
			const auto it = std::find_if(in_out_material.samplers.begin(), in_out_material.samplers.end(), [&](const material_sampler_value_t& value) { return value.name == sampler.name; });

			if (it != in_out_material.samplers.end())
				sampler.sampler = it->sampler;
		}

		for (material_param_value_t& parameter : normalized.parameters)
		{
			const auto it = std::find_if(in_out_material.parameters.begin(), in_out_material.parameters.end(), [&](const material_param_value_t& value) { return value.name == parameter.name && value.type == parameter.type; });

			if (it != in_out_material.parameters.end())
			{
				for (u8 i = 0; i < 4; ++i)
				{
					if (parameter.type == shader_param_type_e::u32)
						parameter.value_u32[i] = it->value_u32[i];
					else
						parameter.value[i] = it->value[i];
				}
			}
		}

		in_out_material = std::move(normalized);
		return true;
	}

	bool editor_asset_validator_v2_t::validate_material_def(const editor_asset_manager_v2_t& manager, material_def_t& in_out_material)
	{
		string_t shader_source_full_path = {};

		if (!resolve_shader_source_full_path(manager, in_out_material.shader, shader_source_full_path))
			return false;

		return validate_material_def_with_shader_path(shader_source_full_path.c_str(), in_out_material);
	}

	bool editor_asset_validator_v2_t::validate_material_embedded_source(const editor_asset_manager_v2_t& manager, string_t& in_out_embedded_source)
	{
		if (in_out_embedded_source.empty())
			return false;

		const nlohmann::json parsed = nlohmann::json::parse(in_out_embedded_source, nullptr, false);

		if (parsed.is_discarded() || !parsed.is_object())
			return false;

		material_def_t material = {};

		try
		{
			parsed.get_to(material);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("material validation failed: invalid material JSON: {0}", error.what());
			return false;
		}

		if (!validate_material_def(manager, material))
			return false;

		nlohmann::json normalized_json = material;
		normalized_json["schema"]	   = "sfg.schema.material";
		in_out_embedded_source		   = normalized_json.dump();
		return true;
	}
}
