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

#include "core/runtime/resources/common_resources.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/data/string.hpp"
#include "core/io/assert.hpp"
#include "core/io/file_system.hpp"
#include "core/memory/memory.hpp"
#include <algorithm>
#include <cstring>

#include "core/runtime/resources/animation.hpp"
#include "core/runtime/resources/animation_library.hpp"
#include "core/runtime/resources/audio.hpp"
#include "core/runtime/resources/font.hpp"
#include "core/runtime/resources/material.hpp"
#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/physical_material.hpp"
#include "core/runtime/resources/physics_collision_mesh.hpp"
#include "core/runtime/resources/prefab.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/runtime/resources/skeleton.hpp"
#include "core/runtime/resources/cubemap.hpp"
#include "core/runtime/resources/curve.hpp"
#include "core/runtime/resources/data_table.hpp"
#include "core/runtime/resources/ragdoll.hpp"
#include "core/runtime/resources/texture.hpp"
#include "core/runtime/resources/texture_sampler.hpp"
#include "core/runtime/resources/widget.hpp"
#include "core/runtime/resources/sequence.hpp"
#include "core/vendor/nhlohmann/json.hpp"

namespace sfg
{
	resource_type_reflection_t g_reflect_resource_type = {};

	void resource_header_t::serialize(ostream_t& stream) const
	{
		stream.write_raw(reinterpret_cast<const u8*>(debug_name), sizeof(debug_name));
		stream << type;
		stream << magic << version;
		stream << fingerprint;
		stream << dependency_count;
	}

	void resource_header_t::deserialize(istream_t& stream)
	{
		stream.read_to_raw(reinterpret_cast<u8*>(debug_name), sizeof(debug_name));
		stream >> type;
		stream >> magic >> version;
		stream >> fingerprint;
		stream >> dependency_count;
	}

	void resource_header_t::set_debug_name(const char* name)
	{
		SFG_ASSERT(name != nullptr);

		const size_t copy_size = std::min(std::strlen(name), sizeof(debug_name) - 1);

		SFG_MEMSET(debug_name, 0, sizeof(debug_name));
		SFG_MEMCPY(debug_name, name, copy_size);
	}

	void resource_header_t::set_debug_name_from_path(const char* full_path)
	{
		SFG_ASSERT(full_path != nullptr);

		string_t path = full_path;
		file_system_t::fix_path(path);

		const string_t file_name = file_system_t::get_filename_and_extension_from_path(path);
		const char*	   name		 = !file_name.empty() ? file_name.c_str() : path.c_str();
		set_debug_name(name);
	}

	ostream_t resource_header_t::make_stream(const ostream_t& payload) const
	{
		ostream_t stream = {};
		stream.create(sizeof(resource_header_t) + payload.get_size());
		serialize(stream);
		stream.write_raw(payload.get_raw(), payload.get_size());
		return stream;
	}

	const resource_type_desc_t* const g_resource_type_descs[RESOURCE_TYPE_MAX] = {
		nullptr,
		&audio_resource_desc,
		&font_resource_desc,
		&mesh_resource_desc,
		&skeleton_resource_desc,
		&animation_resource_desc,
		&material_resource_desc,
		&shader_resource_desc,
		&texture_resource_desc,
		&texture_sampler_resource_desc,
		&physical_material_resource_desc,
		&prefab_resource_desc,
		&cubemap_resource_desc,
		&physics_collision_mesh_resource_desc,
		&curve_resource_desc,
		&ragdoll_resource_desc,
		&animation_library_resource_desc,
		&data_table_resource_desc,
		&widget_resource_desc,
		&sequence_resource_desc,
	};

	const char* resource_state_to_string(resource_state_e state)
	{
		switch (state)
		{
		case resource_state_e::failed:
			return "Failed";
		case resource_state_e::ready:
			return "Ready";
		default:
			return "Invalid";
		}
	}

	const char* resource_type_to_string(resource_type_e type)
	{
		switch (type)
		{
		case resource_type_e::audio:
			return "Audio";
		case resource_type_e::font:
			return "Font";
		case resource_type_e::mesh:
			return "Mesh";
		case resource_type_e::skeleton:
			return "Skeleton";
		case resource_type_e::animation:
			return "Animation";
		case resource_type_e::material:
			return "Material";
		case resource_type_e::shader:
			return "Shader";
		case resource_type_e::texture:
			return "Texture";
		case resource_type_e::texture_sampler:
			return "Texture Sampler";
		case resource_type_e::physical_material:
			return "Physical Material";
		case resource_type_e::prefab:
			return "Prefab";
		case resource_type_e::animation_library:
			return "Animation Library";
		case resource_type_e::cubemap:
			return "Cubemap";
		case resource_type_e::physics_collision_mesh:
			return "Physics Collision Mesh";
		case resource_type_e::curve:
			return "Curve";
		case resource_type_e::ragdoll:
			return "Ragdoll";
		case resource_type_e::data_table:
			return "Data Table";
		case resource_type_e::widget:
			return "Widget";
		case resource_type_e::sequence:
			return "Sequence";
		default:
			return "Invalid";
		}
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
		case resource_type_e::sequence:
			j = "sequence";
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
		else if (text == "sequence")
			value = resource_type_e::sequence;
		else
			value = resource_type_e::invalid;
	}

	void resource_dependency_t::serialize(ostream_t& stream) const
	{
		stream << type;
		stream << handle;
	}

	void resource_dependency_t::deserialize(istream_t& stream)
	{
		stream >> type;
		stream >> handle;
	}

	resource_type_reflection_t::resource_type_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name = "resource_type_e",
			.fields =
				{
					{.name = "invalid", .display_name = "Invalid"},
					{.name = "audio", .display_name = "Audio"},
					{.name = "font", .display_name = "Font"},
					{.name = "mesh", .display_name = "Mesh"},
					{.name = "skeleton", .display_name = "Skeleton"},
					{.name = "animation", .display_name = "Animation"},
					{.name = "material", .display_name = "Material"},
					{.name = "shader", .display_name = "Shader"},
					{.name = "texture", .display_name = "Texture"},
					{.name = "texture_sampler", .display_name = "Texture Sampler"},
					{.name = "physical_material", .display_name = "Physical Material"},
					{.name = "prefab", .display_name = "Prefab"},
					{.name = "cubemap", .display_name = "Cubemap"},
					{.name = "physics_collision_mesh", .display_name = "Physics Collision Mesh"},
					{.name = "curve", .display_name = "Curve"},
					{.name = "ragdoll", .display_name = "Ragdoll"},
					{
						.name		  = "animation_library",
						.display_name = "Animation Library",
					},
					{
						.name		  = "data_table",
						.display_name = "Data Table",
					},
					{
						.name		  = "widget",
						.display_name = "Widget",
					},
					{
						.name		  = "sequence",
						.display_name = "Sequence",
					},
				},
			.type_id   = type_id_t<resource_type_e>::value,
			.size	   = sizeof(resource_type_e),
			.alignment = alignof(resource_type_e),
			.flags	   = reflected_type_flag_enum,
		});
	}
}
