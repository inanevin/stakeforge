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

#include "core/runtime/resources/mesh_cook.hpp"

#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/mesh_def.hpp"
#include "core/common/hashing.hpp"
#include "core/common/packing.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/serialization/compression.hpp"
#include "core/serialization/serialization.hpp"

namespace sfg
{
#define MESH_DEF_BLOB_MAGIC make_resource_wire_magic('M', 'D', 'E', 'F')
#define MESH_RAW_BLOB_MAGIC make_resource_wire_magic('S', 'M', 'S', 'H')

	mesh_cook_config_reflection_t g_reflect_mesh_cook_config = {};

	namespace
	{
		template <typename gpu_vertex_t, typename primitive_t> void write_mesh_data(const vector_t<primitive_t>& primitives, ostream_t& stream)
		{
			u32 vertex_count = 0;
			u32 index_count	 = 0;

			for (const primitive_t& primitive : primitives)
			{
				vertex_count += static_cast<u32>(primitive.vertices.size());
				index_count += static_cast<u32>(primitive.indices.size());
			}

			stream << static_cast<u32>(primitives.size()) << vertex_count << index_count;
			u32 start_vertex = 0;
			u32 start_index	 = 0;

			for (const primitive_t& primitive : primitives)
			{
				const mesh_primitive_runtime_t runtime{
					.material_index = primitive.material_index,
					.start_index	= start_index,
					.start_vertex	= start_vertex,
					.index_count	= static_cast<u32>(primitive.indices.size()),
				};

				stream.write(runtime);
				start_vertex += static_cast<u32>(primitive.vertices.size());
				start_index += static_cast<u32>(primitive.indices.size());
			}

			for (const primitive_t& primitive : primitives)
			{
				for (const auto& vertex : primitive.vertices)
				{
					gpu_vertex_t packed{
						.pos	 = vertex.pos,
						.normal	 = packing_t::pack_direction_10_10_10_2(vertex.normal.x, vertex.normal.y, vertex.normal.z, 1.0f),
						.tangent = packing_t::pack_direction_10_10_10_2(vertex.tangent.x, vertex.tangent.y, vertex.tangent.z, vertex.tangent.w),
						.uv		 = vertex.uv,
					};

					if constexpr (requires { packed.bone_weights; })
					{
						packed.bone_weights = vertex.bone_weights;
						packed.bone_indices = vertex.bone_indices;
					}

					stream.write(packed);
				}
			}

			for (const primitive_t& primitive : primitives)
				stream.write_raw(reinterpret_cast<const u8*>(primitive.indices.data()), primitive.indices.size() * sizeof(primitive_index_t));
		}

		template <typename depth_vertex_t, typename primitive_t> void write_depth_vertices(const vector_t<primitive_t>& primitives, ostream_t& stream)
		{
			for (const primitive_t& primitive : primitives)
			{
				for (const auto& vertex : primitive.vertices)
				{
					depth_vertex_t depth_vertex{.pos = vertex.pos};

					if constexpr (requires { depth_vertex.uv; })
						depth_vertex.uv = vertex.uv;

					if constexpr (requires { depth_vertex.bone_weights; })
					{
						depth_vertex.bone_weights = vertex.bone_weights;
						depth_vertex.bone_indices = vertex.bone_indices;
					}

					stream.write(depth_vertex);
				}
			}
		}
	}

	bool mesh_cooker_t::serialize_def_blob(const mesh_def_t& def, ostream_t& stream)
	{
		stream << static_cast<u32>(MESH_DEF_BLOB_MAGIC);
		stream << static_cast<u32>(BLOB_WIRE_VERSION);

		if (!reflection_registry_t::get().type_to_stream(type_id_t<mesh_def_t>::value, const_cast<mesh_def_t*>(&def), nullptr, stream))
		{
			SFG_ERR("failed to serialize mesh definition blob");
			return false;
		}

		const u32 preview_material_count = static_cast<u32>(def.preview_materials.size());

		stream << preview_material_count;

		for (const resource_handle_t material : def.preview_materials)
			stream << material;

		return true;
	}

	bool mesh_cooker_t::deserialize_def_blob(istream_t& stream, mesh_def_t& out)
	{
		u32 magic	= 0;
		u32 version = 0;

		stream >> magic >> version;

		SFG_ASSERT(magic == MESH_DEF_BLOB_MAGIC);
		SFG_ASSERT(version == BLOB_WIRE_VERSION);

		if (!reflection_registry_t::get().type_from_stream(type_id_t<mesh_def_t>::value, &out, nullptr, stream))
			return false;

		if (stream.get_size() - stream.tellg() < sizeof(u32))
		{
			SFG_ERR("mesh definition blob preview materials are missing");
			return false;
		}

		u32 preview_material_count = 0;

		stream >> preview_material_count;

		if (static_cast<size_t>(preview_material_count) > (stream.get_size() - stream.tellg()) / sizeof(resource_handle_t))
		{
			SFG_ERR("mesh definition blob preview materials are invalid");
			return false;
		}

		out.preview_materials.resize(preview_material_count);

		for (resource_handle_t& material : out.preview_materials)
			stream >> material;

		return true;
	}

	bool mesh_cooker_t::serialize_raw_blob(const mesh_def_t& def, ostream_t& stream)
	{
		if (def.static_primitives.empty() == def.skinned_primitives.empty())
		{
			SFG_ERR("mesh raw blob must contain either static or skinned primitives");
			return false;
		}

		const u8  is_skinned	  = def.static_primitives.empty() ? 1 : 0;
		const u32 primitive_count = static_cast<u32>(is_skinned ? def.skinned_primitives.size() : def.static_primitives.size());

		stream << static_cast<u32>(MESH_RAW_BLOB_MAGIC);
		stream << static_cast<u32>(RAW_BLOB_WIRE_VERSION);
		stream << def.local_bounds;
		stream << is_skinned;
		stream << primitive_count;

		if (is_skinned)
		{
			for (const primitive_skinned_def_t& primitive : def.skinned_primitives)
			{
				const u32 vertex_count = static_cast<u32>(primitive.vertices.size());
				const u32 index_count  = static_cast<u32>(primitive.indices.size());

				stream << primitive.material_index << vertex_count << index_count;

				if (vertex_count != 0)
					stream.write_raw(reinterpret_cast<const u8*>(primitive.vertices.data()), primitive.vertices.size() * sizeof(vertex_skinned_t));

				if (index_count != 0)
					stream.write_raw(reinterpret_cast<const u8*>(primitive.indices.data()), primitive.indices.size() * sizeof(primitive_index_t));
			}
		}
		else
		{
			for (const primitive_static_def_t& primitive : def.static_primitives)
			{
				const u32 vertex_count = static_cast<u32>(primitive.vertices.size());
				const u32 index_count  = static_cast<u32>(primitive.indices.size());

				stream << primitive.material_index << vertex_count << index_count;

				if (vertex_count != 0)
					stream.write_raw(reinterpret_cast<const u8*>(primitive.vertices.data()), primitive.vertices.size() * sizeof(vertex_static_t));

				if (index_count != 0)
					stream.write_raw(reinterpret_cast<const u8*>(primitive.indices.data()), primitive.indices.size() * sizeof(primitive_index_t));
			}
		}

		return true;
	}

	bool mesh_cooker_t::deserialize_raw_blob(istream_t& stream, mesh_def_t& out)
	{
		if (stream.get_size() - stream.tellg() < sizeof(u32) * 2 + sizeof(aabb_t) + sizeof(u8) + sizeof(u32))
			return false;

		u32 magic			= 0;
		u32 version			= 0;
		u8	is_skinned		= 0;
		u32 primitive_count = 0;

		stream >> magic >> version >> out.local_bounds >> is_skinned >> primitive_count;

		if (magic != MESH_RAW_BLOB_MAGIC || version != RAW_BLOB_WIRE_VERSION)
		{
			SFG_ERR("invalid mesh raw blob header (magic={0}, version={1})", magic, version);
			return false;
		}

		out.static_primitives.clear();
		out.skinned_primitives.clear();

		if (is_skinned != 0)
		{
			out.skinned_primitives.resize(primitive_count);

			for (u32 i = 0; i < primitive_count; ++i)
			{
				if (stream.get_size() - stream.tellg() < sizeof(u32) * 3)
					return false;

				primitive_skinned_def_t& primitive	  = out.skinned_primitives[i];
				u32						 vertex_count = 0;
				u32						 index_count  = 0;

				stream >> primitive.material_index >> vertex_count >> index_count;

				const size_t vertex_bytes = static_cast<size_t>(vertex_count) * sizeof(vertex_skinned_t);
				const size_t index_bytes  = static_cast<size_t>(index_count) * sizeof(primitive_index_t);

				if (stream.get_size() - stream.tellg() < vertex_bytes + index_bytes)
					return false;

				primitive.vertices.resize(vertex_count);
				primitive.indices.resize(index_count);

				if (vertex_bytes != 0)
					stream.read_to_raw(reinterpret_cast<u8*>(primitive.vertices.data()), vertex_bytes);

				if (index_bytes != 0)
					stream.read_to_raw(reinterpret_cast<u8*>(primitive.indices.data()), index_bytes);
			}
		}
		else
		{
			out.static_primitives.resize(primitive_count);

			for (u32 i = 0; i < primitive_count; ++i)
			{
				if (stream.get_size() - stream.tellg() < sizeof(u32) * 3)
					return false;

				primitive_static_def_t& primitive	 = out.static_primitives[i];
				u32						vertex_count = 0;
				u32						index_count	 = 0;

				stream >> primitive.material_index >> vertex_count >> index_count;

				const size_t vertex_bytes = static_cast<size_t>(vertex_count) * sizeof(vertex_static_t);
				const size_t index_bytes  = static_cast<size_t>(index_count) * sizeof(primitive_index_t);

				if (stream.get_size() - stream.tellg() < vertex_bytes + index_bytes)
					return false;

				primitive.vertices.resize(vertex_count);
				primitive.indices.resize(index_count);

				if (vertex_bytes != 0)
					stream.read_to_raw(reinterpret_cast<u8*>(primitive.vertices.data()), vertex_bytes);

				if (index_bytes != 0)
					stream.read_to_raw(reinterpret_cast<u8*>(primitive.indices.data()), index_bytes);
			}
		}

		return true;
	}

	mesh_cook_config_reflection_t::mesh_cook_config_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name			 = "mesh_cook_config_t",
			.display_name	 = "Mesh Cook Config",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<mesh_cook_config_t*>(ptr), mesh_cook_config_t{}); },
			.fields =
				{
					{
						.name		  = "optimize_mesh",
						.display_name = "Optimize Mesh",
						.tooltip	  = "Run meshoptimizer vertex cache, overdraw, and fetch optimization when cooking.",
						.offset		  = offsetof(mesh_cook_config_t, optimize_mesh),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<mesh_cook_config_t>::value,
			.size	   = sizeof(mesh_cook_config_t),
			.alignment = alignof(mesh_cook_config_t),
		});
	}

	bool mesh_cooker_t::cook_from_file(const char* full_path, resource_header_t& out_header, ostream_t& stream)
	{
		istream_t mesh_def_stream = serializer_t::load_from_file_compressed(full_path);

		if (mesh_def_stream.empty())
		{
			SFG_ERR("failed to read mesh definition file: {0}", full_path);
			return false;
		}

		mesh_def_t def = {};

		if (!deserialize_def_blob(mesh_def_stream, def))
		{
			SFG_ERR("failed to deserialize mesh definition file: {0}", full_path);
			return false;
		}

		return cook_from_def(def, out_header, stream);
	}

	bool mesh_cooker_t::cook_from_def(const mesh_def_t& def, resource_header_t& out_header, ostream_t& stream, bool compress)
	{
		if (def.static_primitives.empty() == def.skinned_primitives.empty())
		{
			SFG_ERR("mesh must contain either static or skinned primitives");
			return false;
		}

		if (std::any_of(def.static_primitives.begin(), def.static_primitives.end(), [](const primitive_static_def_t& primitive) { return primitive.vertices.empty() || primitive.indices.empty(); }) ||
			std::any_of(def.skinned_primitives.begin(), def.skinned_primitives.end(), [](const primitive_skinned_def_t& primitive) { return primitive.vertices.empty() || primitive.indices.empty(); }))
		{
			SFG_ERR("mesh primitive has no geometry");
			return false;
		}

		u32 required_joint_count = 0;

		for (const primitive_skinned_def_t& primitive : def.skinned_primitives)
		{
			for (const auto& vertex : primitive.vertices)
			{
				const auto& joints	= vertex.bone_indices;
				const u32	highest = std::max(std::max(joints.x, joints.y), std::max(joints.z, joints.w));

				if (highest >= MAX_SKELETON_BONES)
				{
					SFG_ERR("mesh joint index {0} exceeds skeleton capacity", highest);
					return false;
				}

				required_joint_count = std::max(required_joint_count, highest + 1);
			}
		}

		ostream_t  temporary   = {};
		ostream_t& mesh_stream = compress ? temporary : stream;
		mesh_stream.shrink(0);
		const u8 is_skinned = def.static_primitives.empty() ? 1 : 0;
		mesh_stream << def.local_bounds << is_skinned << required_joint_count;

		if (is_skinned)
		{
			write_mesh_data<vertex_skinned_gpu_t>(def.skinned_primitives, mesh_stream);
			write_depth_vertices<vertex_depth_skinned_t>(def.skinned_primitives, mesh_stream);
			write_depth_vertices<vertex_depth_alpha_skinned_t>(def.skinned_primitives, mesh_stream);
		}
		else
		{
			write_mesh_data<vertex_static_gpu_t>(def.static_primitives, mesh_stream);
			write_depth_vertices<vertex_depth_t>(def.static_primitives, mesh_stream);
			write_depth_vertices<vertex_depth_alpha_t>(def.static_primitives, mesh_stream);
		}

		out_header = {
			.type	 = resource_type_e::mesh,
			.magic	 = mesh_loader_t::WIRE_MAGIC,
			.version = mesh_loader_t::WIRE_VERSION,
		};

		if (!compress)
			return true;

		stream = compressor_t::compress(mesh_stream);

		if (stream.get_size() == 0)
		{
			SFG_ERR("failed to compress mesh payload");
			return false;
		}

		return true;
	}

#undef MESH_DEF_BLOB_MAGIC
#undef MESH_RAW_BLOB_MAGIC
}
