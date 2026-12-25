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

#include "core/runtime/resources/mesh.hpp"

#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/serialization/compression.hpp"

namespace sfg
{
	namespace
	{
		void clear_mesh_runtime_cpu_data(mesh_runtime_t& runtime)
		{
			runtime.vertex_data		 = {};
			runtime.index_data		 = {};
			runtime.vertex_data_size = 0;
			runtime.index_data_size	 = 0;
			runtime.vertex_count	 = 0;
			runtime.index_count		 = 0;
		}

		void free_mesh_cpu_data(chunk_allocator_t& mem, mesh_runtime_t& runtime)
		{
			mem.free(runtime.vertex_data);
			mem.free(runtime.index_data);

			clear_mesh_runtime_cpu_data(runtime);
		}

		bool load_mesh_data(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream)
		{
			chunk_allocator_t& mem		 = ctx.resource_manager.get_memory();
			mesh_runtime_t*	   runtime	 = mem.get<mesh_runtime_t>(entry.runtime);
			mesh_internals_t*  internals = mem.get<mesh_internals_t>(entry.internals);
			*runtime					 = {};
			*internals					 = {};

			stream >> internals->local_bounds >> runtime->is_skinned >> runtime->required_joint_count >> runtime->primitive_count >> runtime->vertex_count >> runtime->index_count;
			internals->local_bounds.update_half_extents();
			runtime->vertex_stride		 = runtime->is_skinned ? sizeof(vertex_skinned_gpu_t) : sizeof(vertex_static_gpu_t);
			runtime->index_stride		 = sizeof(primitive_index_t);
			runtime->vertex_data_size	 = runtime->vertex_count * runtime->vertex_stride;
			runtime->index_data_size	 = runtime->index_count * runtime->index_stride;
			const size_t primitive_bytes = sizeof(mesh_primitive_runtime_t) * runtime->primitive_count;
			runtime->primitives			 = mem.allocate_bytes(primitive_bytes, alignof(mesh_primitive_runtime_t));
			runtime->vertex_data		 = mem.allocate_bytes(runtime->vertex_data_size, alignof(vertex_static_gpu_t));
			runtime->index_data			 = mem.allocate_bytes(runtime->index_data_size, alignof(primitive_index_t));

			stream.read_to_raw(mem.get<u8>(runtime->primitives), primitive_bytes);
			stream.read_to_raw(mem.get<u8>(runtime->vertex_data), runtime->vertex_data_size);
			stream.read_to_raw(mem.get<u8>(runtime->index_data), runtime->index_data_size);
			internals->primitive_count = runtime->primitive_count;
			internals->vertex_count	   = runtime->vertex_count;
			internals->index_count	   = runtime->index_count;
			internals->vertex_stride   = runtime->vertex_stride;
			internals->is_skinned	   = runtime->is_skinned;

			internals->mesh_handle = render_resources_t::get().enqueue_mesh_upload({
				.vertex_data	  = mem.get<u8>(runtime->vertex_data),
				.index_data		  = mem.get<u8>(runtime->index_data),
				.vertex_data_size = runtime->vertex_data_size,
				.index_data_size  = runtime->index_data_size,
				.is_skinned		  = runtime->is_skinned != 0,
			});

			free_mesh_cpu_data(mem, *runtime);

			return true;
		}
	}

	bool mesh_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read mesh resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(file_stream.get_raw(), file_stream.get_size());
		istream_t payload = compressor_t::decompress(stream);

		if (payload.empty())
		{
			SFG_ERR("failed to decompress mesh payload: {0}", entry.hash);
			return false;
		}

		return load_mesh_data(entry, ctx, payload);
	}

	bool mesh_loader_t::runtime_load(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream)
	{
		return load_mesh_data(entry, ctx, stream);
	}

	void mesh_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t& mem		 = ctx.resource_manager.get_memory();
		mesh_runtime_t*	   runtime	 = mem.get<mesh_runtime_t>(entry.runtime);
		mesh_internals_t*  internals = mem.get<mesh_internals_t>(entry.internals);

		clear_mesh_runtime_cpu_data(*runtime);
		if (!internals->mesh_handle.is_null())
			render_resources_t::get().release_mesh(internals->mesh_handle);
		mem.free(runtime->primitives);
		*runtime   = {};
		*internals = {};
	}

	const resource_type_desc_t mesh_resource_desc = {
		.type				 = resource_type_e::mesh,
		.runtime_size		 = sizeof(mesh_runtime_t),
		.runtime_alignment	 = alignof(mesh_runtime_t),
		.internals_size		 = sizeof(mesh_internals_t),
		.internals_alignment = alignof(mesh_internals_t),
		.wire_magic			 = mesh_loader_t::WIRE_MAGIC,
		.wire_version		 = mesh_loader_t::WIRE_VERSION,
		.load				 = mesh_loader_t::load,
		.runtime_load		 = mesh_loader_t::runtime_load,
		.unload				 = mesh_loader_t::unload,
	};
}
