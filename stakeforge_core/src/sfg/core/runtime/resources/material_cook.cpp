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

#include "core/runtime/resources/material_cook.hpp"

#include "core/runtime/resources/material.hpp"
#include "core/runtime/resources/material_def.hpp"
#include "core/common/hashing.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"

namespace sfg
{
	bool material_cooker_t::cook_from_def(const material_def_t& def, resource_header_t& out_header, ostream_t& stream)
	{
		if (def.shader == NULL_RESOURCE_HANDLE)
		{
			SFG_ERR("material has no shader");
			return false;
		}

		if (def.parameters.size() > SFG_MATERIAL_MAX_PARAMS)
		{
			SFG_ERR("material has too many parameters: {0} / {1}", def.parameters.size(), SFG_MATERIAL_MAX_PARAMS);
			return false;
		}

		if (def.textures.size() > SFG_MATERIAL_MAX_TEXTURES)
		{
			SFG_ERR("material has too many textures: {0} / {1}", def.textures.size(), SFG_MATERIAL_MAX_TEXTURES);
			return false;
		}

		if (def.samplers.size() > SFG_MATERIAL_MAX_TEXTURES)
		{
			SFG_ERR("material has too many samplers: {0} / {1}", def.samplers.size(), SFG_MATERIAL_MAX_TEXTURES);
			return false;
		}

		for (size_t i = 0; i < def.textures.size(); ++i)
		{
			if (def.textures[i].name.empty())
			{
				SFG_ERR("material texture name is empty");
				return false;
			}

			const sid_t name_hash = hashing_t::to_sid(def.textures[i].name);

			for (size_t j = 0; j < i; ++j)
			{
				if (hashing_t::to_sid(def.textures[j].name) == name_hash)
				{
					SFG_ERR("material texture name hash is duplicated: {0}", def.textures[i].name.c_str());
					return false;
				}
			}
		}

		for (size_t i = 0; i < def.samplers.size(); ++i)
		{
			if (def.samplers[i].name.empty())
			{
				SFG_ERR("material sampler name is empty");
				return false;
			}

			const sid_t name_hash = hashing_t::to_sid(def.samplers[i].name);

			for (size_t j = 0; j < i; ++j)
			{
				if (hashing_t::to_sid(def.samplers[j].name) == name_hash)
				{
					SFG_ERR("material sampler name hash is duplicated: {0}", def.samplers[i].name.c_str());
					return false;
				}
			}
		}

		for (size_t i = 0; i < def.parameters.size(); ++i)
		{
			if (def.parameters[i].name.empty())
			{
				SFG_ERR("material parameter name is empty");
				return false;
			}

			const sid_t name_hash = hashing_t::to_sid(def.parameters[i].name);

			for (size_t j = 0; j < i; ++j)
			{
				if (hashing_t::to_sid(def.parameters[j].name) == name_hash)
				{
					SFG_ERR("material parameter name hash is duplicated: {0}", def.parameters[i].name.c_str());
					return false;
				}
			}
		}

		ostream_t material_stream = {};

		material_stream << def;

		out_header = {
			.type	 = resource_type_e::material,
			.magic	 = material_loader_t::WIRE_MAGIC,
			.version = material_loader_t::WIRE_VERSION,
		};

		for (const material_texture_value_t& texture : def.textures)
		{
			if (texture.texture == NULL_SID)
				continue;

			const resource_dependency_t dependency = {
				.handle = texture.texture,
				.type	= shader_texture_type_to_resource_type(texture.type),
			};

			stream << dependency;
			++out_header.dependency_count;
		}

		for (const material_sampler_value_t& sampler : def.samplers)
		{
			if (sampler.sampler == NULL_SID)
				continue;

			const resource_dependency_t dependency = {
				.handle = sampler.sampler,
				.type	= resource_type_e::texture_sampler,
			};

			stream << dependency;
			++out_header.dependency_count;
		}

		const resource_dependency_t dependency = {
			.handle = def.shader,
			.type	= resource_type_e::shader,
		};

		stream << dependency;
		++out_header.dependency_count;

		stream.write_raw(material_stream.get_raw(), material_stream.get_size());

		return true;
	}

	bool material_cooker_t::collect_source_tick(const material_def_t& def, u64& out)
	{
		ostream_t material_stream = {};
		material_stream << def;
		out = hashing_t::hash_u64(material_stream.get_raw(), material_stream.get_size());
		return true;
	}
}
