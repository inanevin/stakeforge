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

#pragma once

#include "core/common/sfg_exports.hpp"
#include "core/common/size_definitions.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/buffer.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	struct render_mesh_allocation_t
	{
		render_resource_handle_t render_handle = {};
		u32						 vertex_offset = UINT32_MAX;
		u32						 vertex_count  = 0;
		u32						 index_offset  = UINT32_MAX;
		u32						 index_count   = 0;
		u8						 is_skinned	   = 0;

		inline bool is_valid() const
		{
			return vertex_offset != UINT32_MAX && index_offset != UINT32_MAX;
		}
	};

	class SFG_API render_resources_mesh_context_t final
	{
	public:
		static constexpr u32 STATIC_VERTICES_BYTES	= 32u * 1024u * 1024u;
		static constexpr u32 SKINNED_VERTICES_BYTES = 16u * 1024u * 1024u;
		static constexpr u32 INDICES_BYTES			= 16u * 1024u * 1024u;

		render_resources_mesh_context_t()														 = default;
		~render_resources_mesh_context_t()														 = default;
		render_resources_mesh_context_t(const render_resources_mesh_context_t& other)			 = delete;
		render_resources_mesh_context_t& operator=(const render_resources_mesh_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init();
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void upload_mesh(render_resource_handle_t handle, const void* vertex_data, u32 vertex_data_size, const void* index_data, u32 index_data_size, bool is_skinned);
		void free_mesh(render_resource_handle_t handle);
		bool flush_uploads(gfx_handle_t command);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		const render_mesh_allocation_t& get_mesh(render_resource_handle_t handle) const;

		inline bool has_dirty_uploads() const
		{
			return !_dirty_static_copies.empty() || !_dirty_skinned_copies.empty() || !_dirty_index_copies.empty();
		}

		inline gfx_handle_t get_static_vertices_buffer() const
		{
			return _static_vertices.get_gpu();
		}

		inline gpu_index_t get_static_vertices_srv() const
		{
			return _static_vertices.get_index();
		}

		inline gfx_handle_t get_skinned_vertices_buffer() const
		{
			return _skinned_vertices.get_gpu();
		}

		inline gpu_index_t get_skinned_vertices_srv() const
		{
			return _skinned_vertices.get_index();
		}

		inline gfx_handle_t get_indices_buffer() const
		{
			return _indices.get_gpu();
		}

		inline gpu_index_t get_indices_srv() const
		{
			return _indices.get_index();
		}

	private:
		struct range_t
		{
			u32 offset = UINT32_MAX;
			u32 count  = 0;

			inline bool is_valid() const
			{
				return offset != UINT32_MAX && count != 0;
			}
		};

		struct copy_region_t
		{
			u32 offset = 0;
			u32 size   = 0;
		};

		struct range_allocator_t
		{
			vector_t<range_t> free_ranges = {};
			u32				  capacity	  = 0;

			void	init(u32 max_count);
			void	reset();
			range_t allocate(u32 count);
			void	free(range_t range);
		};

		buffer_t						   _static_vertices			   = {};
		buffer_t						   _skinned_vertices		   = {};
		buffer_t						   _indices					   = {};
		range_allocator_t				   _static_vertices_allocator  = {};
		range_allocator_t				   _skinned_vertices_allocator = {};
		range_allocator_t				   _indices_allocator		   = {};
		vector_t<render_mesh_allocation_t> _meshes					   = {};
		vector_t<copy_region_t>			   _dirty_static_copies		   = {};
		vector_t<copy_region_t>			   _dirty_skinned_copies	   = {};
		vector_t<copy_region_t>			   _dirty_index_copies		   = {};
	};
}
