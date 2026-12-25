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

#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/mesh_def.hpp"

#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	/// <summary>
	/// Submesh draw range and material slot index within a loaded <see cref="mesh_runtime_t"/>.
	/// </summary>
	struct mesh_primitive_runtime_t
	{
		u32 material_index = UINT32_MAX;
		u32 start_index	   = 0;
		u32 start_vertex   = 0;
		u32 index_count	   = 0;
	};

	/// <summary>
	/// Runtime metadata and submesh table for a loaded <see cref="resource_type_e::mesh"/> asset.
	/// </summary>
	struct mesh_runtime_t
	{
		chunk_handle32_t vertex_data		  = {};
		chunk_handle32_t index_data			  = {};
		chunk_handle32_t primitives			  = {};
		u32				 vertex_data_size	  = 0;
		u32				 index_data_size	  = 0;
		u32				 primitive_count	  = 0;
		u32				 vertex_count		  = 0;
		u32				 index_count		  = 0;
		u32				 vertex_stride		  = 0;
		u32				 index_stride		  = 0;
		u32				 required_joint_count = 0;
		u8				 is_skinned			  = 0;
	};

	/// <summary>
	/// [Engine Internal] Render-thread GPU buffer handles and local bounding box owned by a loaded mesh resource.
	/// </summary>
	struct mesh_internals_t
	{
		render_resource_handle_t mesh_handle			   = {};
		render_resource_handle_t depth_vertex_buffer	   = {};
		render_resource_handle_t depth_alpha_vertex_buffer = {};
		render_resource_handle_t vertex_buffer			   = {};
		render_resource_handle_t index_buffer			   = {};
		aabb_t					 local_bounds			   = {};
		u32						 primitive_count		   = 0;
		u32						 vertex_count			   = 0;
		u32						 index_count			   = 0;
		u32						 vertex_stride			   = 0;
		u16						 depth_vertex_stride	   = 0;
		u16						 depth_alpha_vertex_stride = 0;
		u8						 is_skinned				   = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::mesh"/> assets.
	/// </summary>
	class SFG_API mesh_loader_t final
	{
	public:
		mesh_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('M', 'E', 'S', 'H');
		static constexpr u32 WIRE_VERSION = 2;

		/// <summary>[Engine Internal] Loads a cooked mesh resource from <paramref name="rfs"/> and queues GPU buffer uploads.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Loads a cooked mesh resource from an in-memory <paramref name="stream"/> (e.g. procedural primitives).</summary>
		static bool runtime_load(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream);

		/// <summary>[Engine Internal] Releases CPU chunks and queues destruction of GPU buffers owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for mesh resources.</summary>
	extern SFG_API const resource_type_desc_t mesh_resource_desc;
}
