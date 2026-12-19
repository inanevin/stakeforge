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

#include "render_resources_mesh_context.hpp"

#include "core/gfx/common/descriptions.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/resources/vertex.hpp"

namespace sfg
{
	void render_resources_mesh_context_t::range_allocator_t::init(u32 max_count)
	{
		capacity = max_count;
		free_ranges.clear();

		if (max_count != 0)
			free_ranges.push_back({0, max_count});
	}

	void render_resources_mesh_context_t::range_allocator_t::reset()
	{
		capacity = 0;
		free_ranges.clear();
	}

	render_resources_mesh_context_t::range_t render_resources_mesh_context_t::range_allocator_t::allocate(u32 count)
	{
		if (count == 0)
			return {};

		const size_t range_count = free_ranges.size();
		for (size_t i = 0; i < range_count; ++i)
		{
			range_t& free_range = free_ranges[i];
			if (free_range.count < count)
				continue;

			const range_t result = {free_range.offset, count};
			if (free_range.count == count)
			{
				free_ranges.erase(free_ranges.begin() + static_cast<ptrdiff_t>(i));
			}
			else
			{
				free_range.offset += count;
				free_range.count -= count;
			}

			return result;
		}

		return {};
	}

	void render_resources_mesh_context_t::range_allocator_t::free(range_t range)
	{
		if (!range.is_valid())
			return;

		SFG_ASSERT(range.offset <= capacity && range.count <= capacity - range.offset);

		size_t insert_index = 0;
		while (insert_index < free_ranges.size() && free_ranges[insert_index].offset < range.offset)
			++insert_index;

		free_ranges.insert(free_ranges.begin() + static_cast<ptrdiff_t>(insert_index), range);

		if (insert_index + 1 < free_ranges.size())
		{
			range_t&	   curr = free_ranges[insert_index];
			const range_t& next = free_ranges[insert_index + 1];
			if (curr.offset + curr.count == next.offset)
			{
				curr.count += next.count;
				free_ranges.erase(free_ranges.begin() + static_cast<ptrdiff_t>(insert_index + 1));
			}
		}

		if (insert_index > 0)
		{
			range_t&	   prev = free_ranges[insert_index - 1];
			const range_t& curr = free_ranges[insert_index];
			if (prev.offset + prev.count == curr.offset)
			{
				prev.count += curr.count;
				free_ranges.erase(free_ranges.begin() + static_cast<ptrdiff_t>(insert_index));
			}
		}
	}

	void render_resources_mesh_context_t::init()
	{
		const u32 static_stride	 = static_cast<u32>(sizeof(vertex_static_gpu_t));
		const u32 skinned_stride = static_cast<u32>(sizeof(vertex_skinned_gpu_t));
		const u32 index_stride	 = static_cast<u32>(sizeof(primitive_index_t));

		const u32 static_capacity  = STATIC_VERTICES_BYTES / static_stride;
		const u32 skinned_capacity = SKINNED_VERTICES_BYTES / skinned_stride;
		const u32 index_capacity   = INDICES_BYTES / index_stride;

		const u32 static_bytes	= static_capacity * static_stride;
		const u32 skinned_bytes = skinned_capacity * skinned_stride;
		const u32 index_bytes	= index_capacity * index_stride;

		SFG_ASSERT(static_capacity != 0 && skinned_capacity != 0 && index_capacity != 0);

		resource_desc_t static_staging = {};
		static_staging.size			   = static_bytes;
		static_staging.flags		   = resource_flags_e::rf_cpu_visible;
		static_staging.set_name("mesh_static_vertices_staging");

		resource_desc_t static_gpu = {};
		static_gpu.size			   = static_bytes;
		static_gpu.structure_size  = static_stride;
		static_gpu.structure_count = static_capacity;
		static_gpu.flags		   = resource_flags_e::rf_gpu_only | resource_flags_e::rf_vertex_buffer | resource_flags_e::rf_storage_buffer;
		static_gpu.set_name("mesh_static_vertices");
		_static_vertices.create(static_staging, static_gpu);

		resource_desc_t skinned_staging = {};
		skinned_staging.size			= skinned_bytes;
		skinned_staging.flags			= resource_flags_e::rf_cpu_visible;
		skinned_staging.set_name("mesh_skinned_vertices_staging");

		resource_desc_t skinned_gpu = {};
		skinned_gpu.size			= skinned_bytes;
		skinned_gpu.structure_size	= skinned_stride;
		skinned_gpu.structure_count = skinned_capacity;
		skinned_gpu.flags			= resource_flags_e::rf_gpu_only | resource_flags_e::rf_vertex_buffer | resource_flags_e::rf_storage_buffer;
		skinned_gpu.set_name("mesh_skinned_vertices");
		_skinned_vertices.create(skinned_staging, skinned_gpu);

		resource_desc_t index_staging = {};
		index_staging.size			  = index_bytes;
		index_staging.flags			  = resource_flags_e::rf_cpu_visible;
		index_staging.set_name("mesh_indices_staging");

		resource_desc_t index_gpu = {};
		index_gpu.size			  = index_bytes;
		index_gpu.structure_size  = index_stride;
		index_gpu.structure_count = index_capacity;
		index_gpu.flags			  = resource_flags_e::rf_gpu_only | resource_flags_e::rf_index_buffer | resource_flags_e::rf_storage_buffer;
		index_gpu.set_name("mesh_indices");
		_indices.create(index_staging, index_gpu);

		_static_vertices_allocator.init(static_capacity);
		_skinned_vertices_allocator.init(skinned_capacity);
		_indices_allocator.init(index_capacity);
	}

	void render_resources_mesh_context_t::uninit()
	{
		_indices.destroy();
		_skinned_vertices.destroy();
		_static_vertices.destroy();

		_static_vertices_allocator.reset();
		_skinned_vertices_allocator.reset();
		_indices_allocator.reset();

		_meshes.clear();
		_dirty_static_copies.clear();
		_dirty_skinned_copies.clear();
		_dirty_index_copies.clear();
	}

	void render_resources_mesh_context_t::upload_mesh(render_resource_handle_t handle, const void* vertex_data, u32 vertex_data_size, const void* index_data, u32 index_data_size, bool is_skinned)
	{
		SFG_ASSERT(!handle.is_null());
		SFG_ASSERT(vertex_data != nullptr && vertex_data_size != 0);
		SFG_ASSERT(index_data != nullptr && index_data_size != 0);

		const u32 vertex_stride = is_skinned ? static_cast<u32>(sizeof(vertex_skinned_gpu_t)) : static_cast<u32>(sizeof(vertex_static_gpu_t));
		const u32 index_stride	= static_cast<u32>(sizeof(primitive_index_t));

		SFG_ASSERT(vertex_data_size % vertex_stride == 0);
		SFG_ASSERT(index_data_size % index_stride == 0);

		const u32 vertex_count = vertex_data_size / vertex_stride;
		const u32 index_count  = index_data_size / index_stride;

		range_allocator_t& vertex_allocator = is_skinned ? _skinned_vertices_allocator : _static_vertices_allocator;
		const range_t	   vertex_range		= vertex_allocator.allocate(vertex_count);

		if (!vertex_range.is_valid())
		{
			SFG_ERR("render_resources_mesh_context_t: {} vertex buffer capacity exceeded (requested {} bytes)", is_skinned ? "skinned" : "static", vertex_data_size);
			return;
		}

		const range_t index_range = _indices_allocator.allocate(index_count);

		if (!index_range.is_valid())
		{
			vertex_allocator.free(vertex_range);
			SFG_ERR("render_resources_mesh_context_t: index buffer capacity exceeded (requested {} bytes)", index_data_size);
			return;
		}

		const u32 vertex_byte_offset = vertex_range.offset * vertex_stride;
		const u32 index_byte_offset	 = index_range.offset * index_stride;

		if (is_skinned)
		{
			_skinned_vertices.buffer_data(vertex_byte_offset, vertex_data, vertex_data_size);
			_dirty_skinned_copies.push_back({vertex_byte_offset, vertex_data_size});
		}
		else
		{
			_static_vertices.buffer_data(vertex_byte_offset, vertex_data, vertex_data_size);
			_dirty_static_copies.push_back({vertex_byte_offset, vertex_data_size});
		}

		_indices.buffer_data(index_byte_offset, index_data, index_data_size);
		_dirty_index_copies.push_back({index_byte_offset, index_data_size});

		if (_meshes.size() <= handle.index)
			_meshes.resize(static_cast<size_t>(handle.index) + 1);

		render_mesh_allocation_t& entry = _meshes[handle.index];
		entry.render_handle				= handle;
		entry.vertex_offset				= vertex_range.offset;
		entry.vertex_count				= vertex_range.count;
		entry.index_offset				= index_range.offset;
		entry.index_count				= index_range.count;
		entry.is_skinned				= is_skinned ? 1 : 0;
	}

	void render_resources_mesh_context_t::free_mesh(render_resource_handle_t handle)
	{
		if (handle.is_null() || handle.index >= _meshes.size())
			return;

		render_mesh_allocation_t& entry = _meshes[handle.index];

		if (entry.render_handle != handle || !entry.is_valid())
			return;

		if (entry.is_skinned != 0)
			_skinned_vertices_allocator.free({entry.vertex_offset, entry.vertex_count});
		else
			_static_vertices_allocator.free({entry.vertex_offset, entry.vertex_count});

		_indices_allocator.free({entry.index_offset, entry.index_count});
		entry = {};
	}

	bool render_resources_mesh_context_t::flush_uploads(gfx_handle_t command)
	{
		SFG_ASSERT(!command.is_null());

		bool copied = false;

		if (!_dirty_static_copies.empty())
		{
			for (const copy_region_t& region : _dirty_static_copies)
				_static_vertices.copy_region(command, region.offset, region.size);

			_dirty_static_copies.clear();
			copied = true;
		}

		if (!_dirty_skinned_copies.empty())
		{
			for (const copy_region_t& region : _dirty_skinned_copies)
				_skinned_vertices.copy_region(command, region.offset, region.size);

			_dirty_skinned_copies.clear();
			copied = true;
		}

		if (!_dirty_index_copies.empty())
		{
			for (const copy_region_t& region : _dirty_index_copies)
				_indices.copy_region(command, region.offset, region.size);

			_dirty_index_copies.clear();
			copied = true;
		}

		return copied;
	}

	const render_mesh_allocation_t& render_resources_mesh_context_t::get_mesh(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		SFG_ASSERT(handle.index < _meshes.size());

		const render_mesh_allocation_t& entry = _meshes[handle.index];
		SFG_ASSERT(entry.render_handle == handle);
		SFG_ASSERT(entry.is_valid());
		return entry;
	}
}
