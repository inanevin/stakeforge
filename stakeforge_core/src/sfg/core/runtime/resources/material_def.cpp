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

#include "core/runtime/resources/material_def.hpp"
#include "core/common/hashing.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/vendor/nhlohmann/json.hpp"

namespace sfg
{
	namespace
	{
		void copy_name(const char* src, string_t& out)
		{
			out = src != nullptr ? src : "";
		}
	}

	void material_def_t::serialize(ostream_t& stream) const
	{
		stream << shader;
		stream << blend_mode;
		stream << write_shadows;
		stream << write_reflections;
		stream << double_sided;
		stream << use_alpha_cutoff;

		const u8 texture_count = static_cast<u8>(textures.size());
		stream << texture_count;
		for (const material_texture_value_t& texture : textures)
		{
			const sid_t name_hash = texture.name.empty() ? texture.name_hash : hashing_t::to_sid(texture.name);
			stream << name_hash;
			stream << texture.texture;
			stream << texture.type;
		}

		const u8 sampler_count = static_cast<u8>(samplers.size());
		stream << sampler_count;
		for (const material_sampler_value_t& sampler : samplers)
		{
			const sid_t name_hash = sampler.name.empty() ? sampler.name_hash : hashing_t::to_sid(sampler.name);
			stream << name_hash;
			stream << sampler.sampler;
		}

		const u8 parameter_count = static_cast<u8>(parameters.size());
		stream << parameter_count;
		for (const material_param_value_t& parameter : parameters)
		{
			const sid_t name_hash = parameter.name.empty() ? parameter.name_hash : hashing_t::to_sid(parameter.name);
			stream << name_hash;
			stream << parameter.type;
			stream << parameter.hint;

			for (u8 i = 0; i < 4; ++i)
			{
				if (parameter.type == shader_param_type_e::u32)
					stream << parameter.value_u32[i];
				else
					stream << parameter.value[i];
			}
		}
	}

	void material_def_t::deserialize(istream_t& stream)
	{
		*this = {};

		stream >> shader;
		stream >> blend_mode;
		stream >> write_shadows;
		stream >> write_reflections;
		stream >> double_sided;
		stream >> use_alpha_cutoff;

		u8 texture_count = 0;
		stream >> texture_count;
		textures.resize(texture_count);
		for (material_texture_value_t& texture : textures)
		{
			stream >> texture.name_hash;
			stream >> texture.texture;
			stream >> texture.type;
		}

		u8 sampler_count = 0;
		stream >> sampler_count;
		samplers.resize(sampler_count);
		for (material_sampler_value_t& sampler : samplers)
		{
			stream >> sampler.name_hash;
			stream >> sampler.sampler;
		}

		u8 parameter_count = 0;
		stream >> parameter_count;
		parameters.resize(parameter_count);
		for (material_param_value_t& parameter : parameters)
		{
			stream >> parameter.name_hash;
			stream >> parameter.type;
			stream >> parameter.hint;

			for (u8 i = 0; i < 4; ++i)
			{
				if (parameter.type == shader_param_type_e::u32)
					stream >> parameter.value_u32[i];
				else
					stream >> parameter.value[i];
			}
		}
	}

	material_def_t material_def_from_shader_def(const shader_data_definition_t& shader_def, resource_handle_t shader)
	{
		material_def_t out = {};
		out.shader		   = shader;

		for (const shader_texture_definition_t& texture : shader_def.textures)
		{
			material_texture_value_t& value = out.textures.emplace_back();
			value.name						= texture.texture_name != nullptr ? texture.texture_name : "";
			value.name_hash					= hashing_t::to_sid(value.name);
			value.type						= texture.type;
		}

		for (const shader_sampler_definition_t& sampler : shader_def.samplers)
		{
			material_sampler_value_t& value = out.samplers.emplace_back();
			value.name						= sampler.sampler_name != nullptr ? sampler.sampler_name : "";
			value.name_hash					= hashing_t::to_sid(value.name);
		}

		for (const shader_param_definition_t& parameter : shader_def.parameters)
		{
			material_param_value_t& value = out.parameters.emplace_back();
			value.name					  = parameter.param_name != nullptr ? parameter.param_name : "";
			value.name_hash				  = hashing_t::to_sid(value.name);
			value.type					  = parameter.type;
			value.hint					  = parameter.hint;

			for (u8 i = 0; i < 4; ++i)
			{
				if (parameter.type == shader_param_type_e::u32)
				{
					value.value_u32[i]	   = parameter.default_value_u32[i];
					value.min_value_u32[i] = parameter.min_value_u32[i];
					value.max_value_u32[i] = parameter.max_value_u32[i];
				}
				else
				{
					value.value[i]	   = parameter.default_value[i];
					value.min_value[i] = parameter.min_value[i];
					value.max_value[i] = parameter.max_value[i];
				}
			}
		}

		return out;
	}

	void to_json(nlohmann::json& j, const material_texture_value_t& value)
	{
		j["name"]	 = value.name;
		j["texture"] = value.texture;
		j["type"]	 = shader_texture_type_to_string(value.type);
	}

	void from_json(const nlohmann::json& j, material_texture_value_t& value)
	{
		value = {};
		if (j.is_number_unsigned() || j.is_number_integer())
		{
			value.texture = j.get<resource_handle_t>();
			return;
		}

		value.name		= j.value<string_t>("name", {});
		value.name_hash = hashing_t::to_sid(value.name);
		value.texture	= j.value<resource_handle_t>("texture", NULL_RESOURCE_HANDLE);
		value.type		= shader_texture_type_from_string(j.value<string_t>("type", "texture2d"));
	}

	void to_json(nlohmann::json& j, const material_sampler_value_t& value)
	{
		j["name"]	 = value.name;
		j["sampler"] = value.sampler;
	}

	void from_json(const nlohmann::json& j, material_sampler_value_t& value)
	{
		value = {};
		if (j.is_number_unsigned() || j.is_number_integer())
		{
			value.sampler = j.get<resource_handle_t>();
			return;
		}

		value.name		= j.value<string_t>("name", {});
		value.name_hash = hashing_t::to_sid(value.name);
		value.sampler	= j.value<resource_handle_t>("sampler", NULL_RESOURCE_HANDLE);
	}

	void to_json(nlohmann::json& j, const material_param_value_t& value)
	{
		j["name"] = value.name;
		j["type"] = shader_param_type_to_string(value.type);
		j["hint"] = shader_param_hint_to_string(value.hint);
		if (value.type == shader_param_type_e::u32)
		{
			j["value"]	   = {value.value_u32[0], value.value_u32[1], value.value_u32[2], value.value_u32[3]};
			j["min_value"] = {value.min_value_u32[0], value.min_value_u32[1], value.min_value_u32[2], value.min_value_u32[3]};
			j["max_value"] = {value.max_value_u32[0], value.max_value_u32[1], value.max_value_u32[2], value.max_value_u32[3]};
		}
		else
		{
			j["value"]	   = {value.value[0], value.value[1], value.value[2], value.value[3]};
			j["min_value"] = {value.min_value[0], value.min_value[1], value.min_value[2], value.min_value[3]};
			j["max_value"] = {value.max_value[0], value.max_value[1], value.max_value[2], value.max_value[3]};
		}
	}

	void from_json(const nlohmann::json& j, material_param_value_t& value)
	{
		value			= {};
		value.name		= j.value<string_t>("name", {});
		value.name_hash = hashing_t::to_sid(value.name);
		value.type		= shader_param_type_from_string(j.value<string_t>("type", "invalid"));
		value.hint		= shader_param_hint_from_string(j.value<string_t>("hint", "none"));

		const auto read_array = [&](const char* key, f32* dst_f32, u32* dst_u32) {
			const nlohmann::json values = j.value(key, nlohmann::json::array());
			if (!values.is_array())
				return;

			const size_t count = values.size() < 4 ? values.size() : 4;
			for (size_t i = 0; i < count; ++i)
			{
				if (value.type == shader_param_type_e::u32)
					dst_u32[i] = values[i].get<u32>();
				else
					dst_f32[i] = values[i].get<f32>();
			}
		};

		read_array("value", value.value, value.value_u32);
		read_array("min_value", value.min_value, value.min_value_u32);
		read_array("max_value", value.max_value, value.max_value_u32);
	}

	void to_json(nlohmann::json& j, const material_def_t& value)
	{
		j["shader"]			   = value.shader;
		j["blend_mode"]		   = value.blend_mode;
		j["write_shadows"]	   = value.write_shadows;
		j["write_reflections"] = value.write_reflections;
		j["double_sided"]	   = value.double_sided;
		j["use_alpha_cutoff"]  = value.use_alpha_cutoff;
		j["textures"]		   = nlohmann::json::array();
		j["samplers"]		   = nlohmann::json::array();
		j["parameters"]		   = nlohmann::json::array();

		for (const material_texture_value_t& texture : value.textures)
			j["textures"].push_back(texture);

		for (const material_sampler_value_t& sampler : value.samplers)
			j["samplers"].push_back(sampler);

		for (const material_param_value_t& parameter : value.parameters)
			j["parameters"].push_back(parameter);
	}

	void from_json(const nlohmann::json& j, material_def_t& value)
	{
		value					= {};
		value.shader			= j.value<resource_handle_t>("shader", NULL_RESOURCE_HANDLE);
		value.blend_mode		= j.value<material_blend_mode_e>("blend_mode", material_blend_mode_e::opaque);
		value.write_shadows		= j.value<bool>("write_shadows", false);
		value.write_reflections = j.value<bool>("write_reflections", false);
		value.double_sided		= j.value<bool>("double_sided", false);
		value.use_alpha_cutoff	= j.value<bool>("use_alpha_cutoff", false);

		const nlohmann::json textures = j.value("textures", nlohmann::json::array());

		for (const nlohmann::json& item : textures)
		{
			if (value.textures.full())
				break;
			value.textures.push_back(item.get<material_texture_value_t>());
		}

		const nlohmann::json samplers = j.value("samplers", nlohmann::json::array());

		for (const nlohmann::json& item : samplers)
		{
			if (value.samplers.full())
				break;
			value.samplers.push_back(item.get<material_sampler_value_t>());
		}

		const nlohmann::json parameters = j.value("parameters", nlohmann::json::array());

		for (const nlohmann::json& item : parameters)
		{
			if (value.parameters.full())
				break;
			value.parameters.push_back(item.get<material_param_value_t>());
		}
	}

	void to_json(nlohmann::json& j, material_blend_mode_e value)
	{
		switch (value)
		{
		case material_blend_mode_e::opaque:
			j = "opaque";
			break;
		case material_blend_mode_e::alpha:
			j = "alpha";
			break;
		case material_blend_mode_e::premultiplied_alpha:
			j = "premultiplied_alpha";
			break;
		case material_blend_mode_e::additive:
			j = "additive";
			break;
		}
	}

	void from_json(const nlohmann::json& j, material_blend_mode_e& value)
	{
		const string_t text = j.is_string() ? j.get<string_t>() : "";

		if (text == "alpha")
			value = material_blend_mode_e::alpha;
		else if (text == "premultiplied_alpha")
			value = material_blend_mode_e::premultiplied_alpha;
		else if (text == "additive")
			value = material_blend_mode_e::additive;
		else
			value = material_blend_mode_e::opaque;
	}
}
