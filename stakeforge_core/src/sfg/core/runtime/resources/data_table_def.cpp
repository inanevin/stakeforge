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

#include "core/runtime/resources/data_table_def.hpp"

#include "core/vendor/nhlohmann/json.hpp"

namespace sfg
{
	bool data_table_entry_def_t::operator==(const data_table_entry_def_t& other) const
	{
		if (type != other.type || key != other.key)
			return false;

		switch (type)
		{
		case data_table_value_type_e::string:
			return string_value == other.string_value;
		case data_table_value_type_e::int32:
			return int_value == other.int_value;
		case data_table_value_type_e::float32:
			return float_value == other.float_value;
		case data_table_value_type_e::boolean:
			return bool_value == other.bool_value;
		case data_table_value_type_e::color:
		case data_table_value_type_e::vec4:
			return vec4_value == other.vec4_value;
		case data_table_value_type_e::vec2:
			return vec2_value == other.vec2_value;
		case data_table_value_type_e::resource:
			return resource_handle == other.resource_handle && resource_type == other.resource_type;
		default:
			return true;
		}
	}

	void to_json(nlohmann::json& j, data_table_value_type_e value)
	{
		switch (value)
		{
		case data_table_value_type_e::string:
			j = "string";
			return;
		case data_table_value_type_e::int32:
			j = "int";
			return;
		case data_table_value_type_e::float32:
			j = "float";
			return;
		case data_table_value_type_e::boolean:
			j = "bool";
			return;
		case data_table_value_type_e::color:
			j = "color";
			return;
		case data_table_value_type_e::vec2:
			j = "vec2";
			return;
		case data_table_value_type_e::vec4:
			j = "vec4";
			return;
		case data_table_value_type_e::resource:
			j = "resource";
			return;
		default:
			j = "invalid";
			return;
		}
	}

	void from_json(const nlohmann::json& j, data_table_value_type_e& value)
	{
		if (!j.is_string())
		{
			value = data_table_value_type_e::invalid;
			return;
		}

		const string_t text = j.get<string_t>();

		if (text == "string")
			value = data_table_value_type_e::string;
		else if (text == "int")
			value = data_table_value_type_e::int32;
		else if (text == "float")
			value = data_table_value_type_e::float32;
		else if (text == "bool")
			value = data_table_value_type_e::boolean;
		else if (text == "color")
			value = data_table_value_type_e::color;
		else if (text == "vec2")
			value = data_table_value_type_e::vec2;
		else if (text == "vec4")
			value = data_table_value_type_e::vec4;
		else if (text == "resource")
			value = data_table_value_type_e::resource;
		else
			value = data_table_value_type_e::invalid;
	}

	void to_json(nlohmann::json& j, resource_type_e value)
	{
		switch (value)
		{
		case resource_type_e::audio:
			j = "audio";
			return;
		case resource_type_e::font:
			j = "font";
			return;
		case resource_type_e::mesh:
			j = "mesh";
			return;
		case resource_type_e::skeleton:
			j = "skeleton";
			return;
		case resource_type_e::animation:
			j = "animation";
			return;
		case resource_type_e::material:
			j = "material";
			return;
		case resource_type_e::shader:
			j = "shader";
			return;
		case resource_type_e::texture:
			j = "texture";
			return;
		case resource_type_e::texture_sampler:
			j = "texture_sampler";
			return;
		case resource_type_e::physical_material:
			j = "physical_material";
			return;
		case resource_type_e::prefab:
			j = "prefab";
			return;
		case resource_type_e::cubemap:
			j = "cubemap";
			return;
		case resource_type_e::physics_collision_mesh:
			j = "physics_collision_mesh";
			return;
		case resource_type_e::curve:
			j = "curve";
			return;
		case resource_type_e::ragdoll:
			j = "ragdoll";
			return;
		case resource_type_e::animation_library:
			j = "animation_library";
			return;
		case resource_type_e::data_table:
			j = "data_table";
			return;
		case resource_type_e::widget:
			j = "widget";
			return;
		default:
			j = "invalid";
			return;
		}
	}

	void from_json(const nlohmann::json& j, resource_type_e& value)
	{
		if (!j.is_string())
		{
			value = resource_type_e::invalid;
			return;
		}

		const string_t text = j.get<string_t>();

		if (text == "audio")
			value = resource_type_e::audio;
		else if (text == "font")
			value = resource_type_e::font;
		else if (text == "mesh")
			value = resource_type_e::mesh;
		else if (text == "skeleton")
			value = resource_type_e::skeleton;
		else if (text == "animation")
			value = resource_type_e::animation;
		else if (text == "material")
			value = resource_type_e::material;
		else if (text == "shader")
			value = resource_type_e::shader;
		else if (text == "texture")
			value = resource_type_e::texture;
		else if (text == "texture_sampler")
			value = resource_type_e::texture_sampler;
		else if (text == "physical_material")
			value = resource_type_e::physical_material;
		else if (text == "prefab")
			value = resource_type_e::prefab;
		else if (text == "cubemap")
			value = resource_type_e::cubemap;
		else if (text == "physics_collision_mesh")
			value = resource_type_e::physics_collision_mesh;
		else if (text == "curve")
			value = resource_type_e::curve;
		else if (text == "ragdoll")
			value = resource_type_e::ragdoll;
		else if (text == "animation_library")
			value = resource_type_e::animation_library;
		else if (text == "data_table")
			value = resource_type_e::data_table;
		else if (text == "widget")
			value = resource_type_e::widget;
		else
			value = resource_type_e::invalid;
	}

	void to_json(nlohmann::json& j, const data_table_entry_def_t& value)
	{
		j		  = nlohmann::json::object();
		j["key"]  = value.key;
		j["type"] = value.type;

		switch (value.type)
		{
		case data_table_value_type_e::string:
			j["value"] = value.string_value;
			return;
		case data_table_value_type_e::int32:
			j["value"] = value.int_value;
			return;
		case data_table_value_type_e::float32:
			j["value"] = value.float_value;
			return;
		case data_table_value_type_e::boolean:
			j["value"] = value.bool_value;
			return;
		case data_table_value_type_e::color:
		case data_table_value_type_e::vec4:
			j["value"] = nlohmann::json::array({value.vec4_value.x, value.vec4_value.y, value.vec4_value.z, value.vec4_value.w});
			return;
		case data_table_value_type_e::vec2:
			j["value"] = nlohmann::json::array({value.vec2_value.x, value.vec2_value.y});
			return;
		case data_table_value_type_e::resource:
			j["resource_type"] = value.resource_type;
			j["value"]		   = value.resource_handle;
			return;
		default:
			return;
		}
	}

	void from_json(const nlohmann::json& j, data_table_entry_def_t& value)
	{
		value	   = {};
		value.key  = j.value<string_t>("key", string_t{});
		value.type = j.value<data_table_value_type_e>("type", data_table_value_type_e::invalid);

		switch (value.type)
		{
		case data_table_value_type_e::string:
			value.string_value = j.value<string_t>("value", string_t{});
			return;
		case data_table_value_type_e::int32:
			value.int_value = j.value<i32>("value", 0);
			return;
		case data_table_value_type_e::float32:
			value.float_value = j.value<f32>("value", 0.0f);
			return;
		case data_table_value_type_e::boolean:
			value.bool_value = j.value<bool>("value", false);
			return;
		case data_table_value_type_e::color:
		case data_table_value_type_e::vec4: {
			const vector_t<f32> components = j.value<vector_t<f32>>("value", vector_t<f32>{});

			if (components.size() == 4)
				value.vec4_value = {components[0], components[1], components[2], components[3]};
			else if (value.type == data_table_value_type_e::color)
				value.vec4_value = {1.0f, 1.0f, 1.0f, 1.0f};
			else
				value.vec4_value = vec4f_t::zero;

			return;
		}
		case data_table_value_type_e::vec2: {
			const vector_t<f32> components = j.value<vector_t<f32>>("value", vector_t<f32>{});

			if (components.size() == 2)
				value.vec2_value = {components[0], components[1]};
			else
				value.vec2_value = vec2f_t::zero;

			return;
		}
		case data_table_value_type_e::resource:
			value.resource_type	  = j.value<resource_type_e>("resource_type", resource_type_e::invalid);
			value.resource_handle = j.value<resource_handle_t>("value", NULL_RESOURCE_HANDLE);
			return;
		default:
			return;
		}
	}

	void to_json(nlohmann::json& j, const data_table_def_t& value)
	{
		j			 = nlohmann::json::object();
		j["schema"]	 = "sfg.schema.data_table";
		j["entries"] = value.entries;
	}

	void from_json(const nlohmann::json& j, data_table_def_t& value)
	{
		value.entries = j.value<vector_t<data_table_entry_def_t>>("entries", vector_t<data_table_entry_def_t>{});
	}
}
