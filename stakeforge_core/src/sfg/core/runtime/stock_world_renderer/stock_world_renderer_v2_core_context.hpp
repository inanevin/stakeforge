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
#include "core/gfx/buffer.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2u16.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

namespace sfg
{
	class SFG_API stock_world_renderer_v2_core_context_t final
	{
	public:
		stock_world_renderer_v2_core_context_t()															   = default;
		~stock_world_renderer_v2_core_context_t()															   = default;
		stock_world_renderer_v2_core_context_t(const stock_world_renderer_v2_core_context_t& other)			   = delete;
		stock_world_renderer_v2_core_context_t& operator=(const stock_world_renderer_v2_core_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(const world_render_context_config_t& config);
		void uninit();
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline vec2u16_t get_size() const
		{
			return _config.size;
		}

		inline u32 get_entity_max() const
		{
			return _config.entity_max;
		}

		inline u32 get_bone_max() const
		{
			return _config.bone_max;
		}

		inline u32 get_material_max() const
		{
			return _material_max;
		}

		inline u32 get_mesh_draw_max() const
		{
			return _mesh_draw_max;
		}

		inline u32 get_view_max() const
		{
			return _view_max;
		}

		inline gfx_handle_t get_mesh_indirect_signature() const
		{
			return _mesh_indirect_signature;
		}

		inline gfx_handle_t get_command_buffer_prepare(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_prepare;
		}

		inline gfx_handle_t get_command_buffer_depth(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_depth;
		}

		inline gfx_handle_t get_command_buffer_gbuffer(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_gbuffer;
		}

		inline buffer_gpu_t& get_scene_cbv(u8 frame_index)
		{
			return _pfd[frame_index].scene_cbv;
		}

		inline const buffer_gpu_t& get_scene_cbv(u8 frame_index) const
		{
			return _pfd[frame_index].scene_cbv;
		}

		inline buffer_t& get_views_buffer(u8 frame_index)
		{
			return _pfd[frame_index].views;
		}

		inline const buffer_t& get_views_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].views;
		}

		inline buffer_t& get_entities_buffer(u8 frame_index)
		{
			return _pfd[frame_index].entities;
		}

		inline const buffer_t& get_entities_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].entities;
		}

		inline buffer_t& get_previous_entities_buffer(u8 frame_index)
		{
			return _pfd[frame_index].previous_entities;
		}

		inline const buffer_t& get_previous_entities_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].previous_entities;
		}

		inline buffer_t& get_bones_buffer(u8 frame_index)
		{
			return _pfd[frame_index].bones;
		}

		inline const buffer_t& get_bones_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].bones;
		}

		inline buffer_t& get_previous_bones_buffer(u8 frame_index)
		{
			return _pfd[frame_index].previous_bones;
		}

		inline const buffer_t& get_previous_bones_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].previous_bones;
		}

		inline buffer_t& get_materials_buffer(u8 frame_index)
		{
			return _pfd[frame_index].materials;
		}

		inline const buffer_t& get_materials_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].materials;
		}

		inline buffer_t& get_cull_objects_buffer(u8 frame_index)
		{
			return _pfd[frame_index].cull_objects;
		}

		inline const buffer_t& get_cull_objects_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].cull_objects;
		}

		inline buffer_t& get_indirect_args_buffer(u8 frame_index)
		{
			return _pfd[frame_index].indirect_args;
		}

		inline const buffer_t& get_indirect_args_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].indirect_args;
		}

		inline gfx_handle_t get_mesh_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instances;
		}

		inline gpu_index_t get_mesh_instances_srv(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instances_srv;
		}

		inline gpu_index_t get_mesh_instances_uav(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instances_uav;
		}

		inline gfx_handle_t get_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture;
		}

		inline gpu_index_t get_depth_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture_index;
		}

		inline gfx_handle_t get_gbuffer_albedo(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_albedo;
		}

		inline gpu_index_t get_gbuffer_albedo_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_albedo_index;
		}

		inline gfx_handle_t get_gbuffer_normal(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_normal;
		}

		inline gpu_index_t get_gbuffer_normal_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_normal_index;
		}

		inline gfx_handle_t get_gbuffer_orm(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_orm;
		}

		inline gpu_index_t get_gbuffer_orm_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_orm_index;
		}

		inline gfx_handle_t get_gbuffer_emissive(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_emissive;
		}

		inline gpu_index_t get_gbuffer_emissive_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_emissive_index;
		}

	private:
		struct frame_data_t
		{
			gfx_handle_t cmd_prepare = {};
			gfx_handle_t cmd_depth	 = {};
			gfx_handle_t cmd_gbuffer = {};

			buffer_gpu_t scene_cbv		   = {};
			buffer_t	 views			   = {};
			buffer_t	 entities		   = {};
			buffer_t	 previous_entities = {};
			buffer_t	 bones			   = {};
			buffer_t	 previous_bones	   = {};
			buffer_t	 materials		   = {};
			buffer_t	 cull_objects	   = {};
			buffer_t	 indirect_args	   = {};

			gfx_handle_t mesh_instances		= {};
			gpu_index_t	 mesh_instances_srv = NULL_GPU_INDEX;
			gpu_index_t	 mesh_instances_uav = NULL_GPU_INDEX;

			gfx_handle_t depth_texture			= {};
			gfx_handle_t gbuffer_albedo			= {};
			gfx_handle_t gbuffer_normal			= {};
			gfx_handle_t gbuffer_orm			= {};
			gfx_handle_t gbuffer_emissive		= {};
			gpu_index_t	 depth_texture_index	= NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_albedo_index	= NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_normal_index	= NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_orm_index		= NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_emissive_index = NULL_GPU_INDEX;
		};

		void create_textures(vec2u16_t size);
		void destroy_textures();

		world_render_context_config_t _config				   = {};
		frame_data_t				  _pfd[BACK_BUFFER_COUNT]  = {};
		gfx_handle_t				  _mesh_indirect_signature = {};
		u32							  _material_max			   = 0;
		u32							  _mesh_draw_max		   = 0;
		u32							  _view_max				   = 0;
	};
}
