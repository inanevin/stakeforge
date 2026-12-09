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

#include "core/runtime/resources/physics_collision_mesh_cook.hpp"

#include "core/runtime/resources/physics_collision_mesh.hpp"
#include "core/runtime/resources/physics_collision_mesh_def.hpp"
#include "core/common/hashing.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/serialization/compression.hpp"
#include "core/serialization/serialization.hpp"

namespace sfg
{
#define PHYSICS_COLLISION_MESH_DEF_BLOB_MAGIC make_resource_wire_magic('C', 'D', 'E', 'F')
#define PHYSICS_COLLISION_MESH_RAW_BLOB_MAGIC make_resource_wire_magic('S', 'C', 'O', 'L')

	physics_collision_mesh_cook_config_reflection_t g_reflect_physics_collision_mesh_cook_config = {};

	bool physics_collision_mesh_cooker::serialize_def_blob(const physics_collision_mesh_def_t& def, ostream_t& stream)
	{
		stream << static_cast<u32>(PHYSICS_COLLISION_MESH_DEF_BLOB_MAGIC);
		stream << BLOB_WIRE_VERSION;

		const bool serialized = reflection_registry_t::get().type_to_stream(type_id_t<physics_collision_mesh_def_t>::value, const_cast<physics_collision_mesh_def_t*>(&def), nullptr, stream);

		if (!serialized)
			SFG_ERR("failed to serialize physics collision mesh definition blob");

		return serialized;
	}

	bool physics_collision_mesh_cooker::deserialize_def_blob(istream_t& stream, physics_collision_mesh_def_t& out)
	{
		u32 magic	= 0;
		u32 version = 0;

		stream >> magic >> version;

		SFG_ASSERT(magic == PHYSICS_COLLISION_MESH_DEF_BLOB_MAGIC);
		SFG_ASSERT(version == BLOB_WIRE_VERSION);

		return reflection_registry_t::get().type_from_stream(type_id_t<physics_collision_mesh_def_t>::value, &out, nullptr, stream);
	}

	bool physics_collision_mesh_cooker::serialize_raw_blob(const physics_collision_mesh_def_t& def, ostream_t& stream)
	{
		if (def.vertices.empty() || def.indices.empty() || def.indices.size() % 3 != 0)
		{
			SFG_ERR("physics collision mesh raw blob has invalid geometry");
			return false;
		}

		const u32 vertex_count = static_cast<u32>(def.vertices.size());
		const u32 index_count  = static_cast<u32>(def.indices.size());

		stream << static_cast<u32>(PHYSICS_COLLISION_MESH_RAW_BLOB_MAGIC);
		stream << static_cast<u32>(RAW_BLOB_WIRE_VERSION);
		stream << vertex_count << index_count;
		stream.write_raw(reinterpret_cast<const u8*>(def.vertices.data()), def.vertices.size() * sizeof(vec3f_t));
		stream.write_raw(reinterpret_cast<const u8*>(def.indices.data()), def.indices.size() * sizeof(primitive_index));

		return true;
	}

	bool physics_collision_mesh_cooker::deserialize_raw_blob(istream_t& stream, physics_collision_mesh_def_t& out)
	{
		if (stream.get_size() - stream.tellg() < sizeof(u32) * 4)
			return false;

		u32 magic		 = 0;
		u32 version		 = 0;
		u32 vertex_count = 0;
		u32 index_count	 = 0;

		stream >> magic >> version >> vertex_count >> index_count;

		if (magic != PHYSICS_COLLISION_MESH_RAW_BLOB_MAGIC || version != RAW_BLOB_WIRE_VERSION)
		{
			SFG_ERR("invalid physics collision mesh raw blob header (magic={0}, version={1})", magic, version);
			return false;
		}

		const size_t vertex_bytes = static_cast<size_t>(vertex_count) * sizeof(vec3f_t);
		const size_t index_bytes  = static_cast<size_t>(index_count) * sizeof(primitive_index);

		if (stream.get_size() - stream.tellg() < vertex_bytes + index_bytes)
			return false;

		out.vertices.resize(vertex_count);
		out.indices.resize(index_count);

		if (vertex_bytes != 0)
			stream.read_to_raw(reinterpret_cast<u8*>(out.vertices.data()), vertex_bytes);

		if (index_bytes != 0)
			stream.read_to_raw(reinterpret_cast<u8*>(out.indices.data()), index_bytes);

		return true;
	}

	physics_collision_mesh_cook_config_reflection_t::physics_collision_mesh_cook_config_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name			 = "physics_collision_mesh_cook_config_t",
			.display_name	 = "Collision Mesh Cook Config",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<physics_collision_mesh_cook_config_t*>(ptr), physics_collision_mesh_cook_config_t{}); },
			.fields =
				{
					{
						.name		  = "optimize_mesh",
						.display_name = "Optimize Mesh",
						.tooltip	  = "Optimize collision mesh geometry when cooking.",
						.offset		  = offsetof(physics_collision_mesh_cook_config_t, optimize_mesh),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<physics_collision_mesh_cook_config_t>::value,
			.size	   = sizeof(physics_collision_mesh_cook_config_t),
			.alignment = alignof(physics_collision_mesh_cook_config_t),
		});
	}

	bool physics_collision_mesh_cooker::cook_from_file(const char* full_path, resource_header_t& out_header, ostream_t& stream)
	{
		istream_t def_stream = serializer_t::load_from_file_compressed(full_path);

		if (def_stream.empty())
		{
			SFG_ERR("failed to read physics collision mesh definition file: {0}", full_path);
			return false;
		}

		physics_collision_mesh_def_t def = {};

		if (!deserialize_def_blob(def_stream, def))
		{
			SFG_ERR("failed to deserialize physics collision mesh definition file: {0}", full_path);
			return false;
		}

		return cook_from_def(def, out_header, stream);
	}

	bool physics_collision_mesh_cooker::cook_from_def(const physics_collision_mesh_def_t& def, resource_header_t& out_header, ostream_t& stream, bool compress)
	{
		if (def.vertices.empty() || def.indices.empty() || def.indices.size() % 3 != 0)
		{
			SFG_ERR("physics collision mesh definition has invalid geometry");
			return false;
		}
		for (primitive_index index : def.indices)
		{
			if (index >= def.vertices.size())
			{
				SFG_ERR("physics collision mesh definition contains an invalid index");
				return false;
			}
		}

		ostream_t def_stream;
		if (!reflection_registry_t::get().type_to_stream(type_id_t<physics_collision_mesh_def_t>::value, const_cast<physics_collision_mesh_def_t*>(&def), nullptr, def_stream))
		{
			SFG_ERR("failed to serialize physics collision mesh definition");
			return false;
		}

		out_header = {
			.type		 = resource_type_e::physics_collision_mesh,
			.magic		 = physics_collision_mesh_loader_t::WIRE_MAGIC,
			.version	 = physics_collision_mesh_loader_t::WIRE_VERSION,
			.source_tick = hashing_t::hash_u64(def_stream.get_raw(), def_stream.get_size()),
		};

		if (!compress)
		{
			stream = std::move(def_stream);
			return true;
		}

		stream = compressor_t::compress(def_stream);
		if (stream.get_size() == 0)
		{
			SFG_ERR("failed to compress physics collision mesh payload");
			return false;
		}

		return true;
	}

#undef PHYSICS_COLLISION_MESH_DEF_BLOB_MAGIC
#undef PHYSICS_COLLISION_MESH_RAW_BLOB_MAGIC
}
