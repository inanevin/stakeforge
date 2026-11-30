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
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_gi_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_post_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_reflection_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_shadow_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_ssao_context.hpp"
#include "core/runtime/world/world_debug_draw_config.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

namespace sfg
{
	namespace ui
	{
		class ui_renderer_t;
	}

	struct stock_world_renderer_v2_snapshot_t;

	static constexpr u32 STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE		   = 32;
	static constexpr u32 STOCK_WORLD_RENDERER_V2_CLUSTER_DEPTH_SLICE_COUNT = 16;
	static constexpr u32 STOCK_WORLD_RENDERER_V2_CLUSTER_LIGHT_CAPACITY	   = 96;
	static constexpr u32 STOCK_WORLD_RENDERER_V2_WORLD_CANVAS_ENTITY_MAX   = 256;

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

		void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config);
		void uninit();
		void resize(vec2u16_t size);
		void tick_optional_contexts(const stock_world_renderer_v2_snapshot_t& snapshot);
		void ensure_light_cluster_capacity(u8 frame_index, u32 cluster_count);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline vec2u16_t get_size() const
		{
			return _config.size;
		}

		inline const world_debug_draw_config_t& get_debug_draw_config() const
		{
			return _debug_draw_config;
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

		inline u32 get_light_max() const
		{
			return _light_max;
		}

		inline u32 get_light_cluster_count_x() const
		{
			return (static_cast<u32>(_config.size.x) + STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE;
		}

		inline u32 get_light_cluster_count_y() const
		{
			return (static_cast<u32>(_config.size.y) + STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE;
		}

		inline u32 get_light_cluster_count() const
		{
			return get_light_cluster_count_x() * get_light_cluster_count_y() * STOCK_WORLD_RENDERER_V2_CLUSTER_DEPTH_SLICE_COUNT;
		}

		inline u32 get_mesh_draw_max() const
		{
			return _mesh_draw_max;
		}

		inline u32 get_mesh_instance_max() const
		{
			return _mesh_instance_max;
		}

		inline u32 get_sprite_instance_max() const
		{
			return _sprite_instance_max;
		}

		inline u32 get_line_max() const
		{
			return _line_max;
		}

		inline u32 get_line_instance_max() const
		{
			return _line_instance_max;
		}

		inline u32 get_particle_emitter_max() const
		{
			return _particle_emitter_max;
		}

		inline u32 get_particle_instance_max() const
		{
			return _particle_instance_max;
		}

		inline u32 get_view_max() const
		{
			return _view_max;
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

		inline gfx_handle_t get_command_buffer_lighting(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_lighting;
		}

		inline gfx_handle_t get_command_buffer_forward(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_forward;
		}

		inline gfx_handle_t get_command_buffer_post(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_post;
		}

		inline gfx_handle_t get_command_buffer_finalize(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_finalize;
		}

		inline gfx_handle_t get_command_buffer_clustered_lighting(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_clustered_lighting;
		}

		inline gfx_handle_t get_clustered_lighting_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].clustered_lighting_semaphore;
		}

		inline u64 next_clustered_lighting_semaphore_value(u8 frame_index) const
		{
			return ++_pfd[frame_index].clustered_lighting_semaphore_value;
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

		inline buffer_t& get_mesh_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].mesh_instances;
		}

		inline const buffer_t& get_mesh_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instances;
		}

		inline buffer_t& get_sprite_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].sprite_instances;
		}

		inline const buffer_t& get_sprite_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].sprite_instances;
		}

		inline buffer_t& get_lines_buffer(u8 frame_index)
		{
			return _pfd[frame_index].lines;
		}

		inline const buffer_t& get_lines_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].lines;
		}

		inline buffer_t& get_line_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].line_instances;
		}

		inline const buffer_t& get_line_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].line_instances;
		}

		inline buffer_t& get_particle_emitters_buffer(u8 frame_index)
		{
			return _pfd[frame_index].particle_emitters;
		}

		inline const buffer_t& get_particle_emitters_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].particle_emitters;
		}

		inline buffer_t& get_particle_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].particle_instances;
		}

		inline const buffer_t& get_particle_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].particle_instances;
		}

		inline buffer_t& get_lights_buffer(u8 frame_index)
		{
			return _pfd[frame_index].lights;
		}

		inline const buffer_t& get_lights_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].lights;
		}

		inline buffer_gpu_t& get_debug_textures_buffer(u8 frame_index)
		{
			return _pfd[frame_index].debug_textures;
		}

		inline const buffer_gpu_t& get_debug_textures_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_textures;
		}

		inline buffer_gpu_t& get_debug_line_vb(u8 frame_index)
		{
			return _pfd[frame_index].debug_line_vb;
		}

		inline const buffer_gpu_t& get_debug_line_vb(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_vb;
		}

		inline buffer_gpu_t& get_debug_line_ib(u8 frame_index)
		{
			return _pfd[frame_index].debug_line_ib;
		}

		inline const buffer_gpu_t& get_debug_line_ib(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_ib;
		}

		inline buffer_gpu_t& get_debug_triangle_vb(u8 frame_index)
		{
			return _pfd[frame_index].debug_triangle_vb;
		}

		inline const buffer_gpu_t& get_debug_triangle_vb(u8 frame_index) const
		{
			return _pfd[frame_index].debug_triangle_vb;
		}

		inline buffer_gpu_t& get_debug_triangle_ib(u8 frame_index)
		{
			return _pfd[frame_index].debug_triangle_ib;
		}

		inline const buffer_gpu_t& get_debug_triangle_ib(u8 frame_index) const
		{
			return _pfd[frame_index].debug_triangle_ib;
		}

		inline buffer_gpu_t& get_debug_text_vb(u8 frame_index)
		{
			return _pfd[frame_index].debug_text_vb;
		}

		inline const buffer_gpu_t& get_debug_text_vb(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_vb;
		}

		inline buffer_gpu_t& get_debug_text_ib(u8 frame_index)
		{
			return _pfd[frame_index].debug_text_ib;
		}

		inline const buffer_gpu_t& get_debug_text_ib(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_ib;
		}

		inline buffer_gpu_t& get_world_canvas_view_cbv(u8 frame_index) const
		{
			return _pfd[frame_index].world_canvas_view_cbv;
		}

		inline buffer_gpu_t& get_world_canvas_entities_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].world_canvas_entities;
		}

		inline gfx_handle_t get_light_cluster_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer;
		}

		inline gpu_index_t get_light_cluster_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer_index;
		}

		inline gpu_index_t get_light_cluster_buffer_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer_uav_index;
		}

		inline gfx_handle_t get_light_cluster_indices_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer;
		}

		inline gpu_index_t get_light_cluster_indices_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer_index;
		}

		inline gpu_index_t get_light_cluster_indices_buffer_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer_uav_index;
		}

		inline gfx_handle_t get_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture;
		}

		inline gpu_index_t get_depth_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture_index;
		}

		inline gfx_handle_t get_view_model_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].view_model_depth_texture;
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

		inline gfx_handle_t get_lighting_texture(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_texture;
		}

		inline gpu_index_t get_lighting_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_texture_index;
		}

		inline gfx_handle_t get_world_texture(u8 frame_index) const
		{
			return _pfd[frame_index].world_texture;
		}

		inline gpu_index_t get_world_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].world_texture_index;
		}

		inline stock_world_renderer_v2_shadow_context_t& get_shadow_context()
		{
			return _shadow_context;
		}

		inline const stock_world_renderer_v2_shadow_context_t& get_shadow_context() const
		{
			return _shadow_context;
		}

		inline stock_world_renderer_v2_reflection_context_t& get_reflection_context()
		{
			return _reflection_context;
		}

		inline const stock_world_renderer_v2_reflection_context_t& get_reflection_context() const
		{
			return _reflection_context;
		}

		inline stock_world_renderer_v2_ssao_context_t& get_ssao_context()
		{
			return _ssao_context;
		}

		inline const stock_world_renderer_v2_ssao_context_t& get_ssao_context() const
		{
			return _ssao_context;
		}

		inline stock_world_renderer_v2_gi_context_t& get_gi_context()
		{
			return _gi_context;
		}

		inline const stock_world_renderer_v2_gi_context_t& get_gi_context() const
		{
			return _gi_context;
		}

		inline stock_world_renderer_v2_post_context_t& get_post_context()
		{
			return _post_context;
		}

		inline const stock_world_renderer_v2_post_context_t& get_post_context() const
		{
			return _post_context;
		}

		inline ui::ui_renderer_t& get_canvas_before_renderer() const
		{
			return *_canvas_before_renderer;
		}

		inline ui::ui_renderer_t& get_canvas_after_renderer() const
		{
			return *_canvas_after_renderer;
		}

	private:
		struct frame_data_t
		{
			gfx_handle_t cmd_prepare						= {};
			gfx_handle_t cmd_depth							= {};
			gfx_handle_t cmd_gbuffer						= {};
			gfx_handle_t cmd_lighting						= {};
			gfx_handle_t cmd_forward						= {};
			gfx_handle_t cmd_post							= {};
			gfx_handle_t cmd_finalize						= {};
			gfx_handle_t cmd_clustered_lighting				= {};
			gfx_handle_t clustered_lighting_semaphore		= {};
			mutable u64	 clustered_lighting_semaphore_value = 0;

			buffer_gpu_t		 scene_cbv			   = {};
			buffer_t			 views				   = {};
			buffer_t			 entities			   = {};
			buffer_t			 previous_entities	   = {};
			buffer_t			 bones				   = {};
			buffer_t			 previous_bones		   = {};
			buffer_t			 materials			   = {};
			buffer_t			 mesh_instances		   = {};
			buffer_t			 sprite_instances	   = {};
			buffer_t			 lines				   = {};
			buffer_t			 line_instances		   = {};
			buffer_t			 particle_emitters	   = {};
			buffer_t			 particle_instances	   = {};
			buffer_t			 lights				   = {};
			buffer_gpu_t		 debug_textures		   = {};
			buffer_gpu_t		 debug_line_vb		   = {};
			buffer_gpu_t		 debug_line_ib		   = {};
			buffer_gpu_t		 debug_triangle_vb	   = {};
			buffer_gpu_t		 debug_triangle_ib	   = {};
			buffer_gpu_t		 debug_text_vb		   = {};
			buffer_gpu_t		 debug_text_ib		   = {};
			mutable buffer_gpu_t world_canvas_view_cbv = {};
			mutable buffer_gpu_t world_canvas_entities = {};

			gfx_handle_t light_cluster_buffer					= {};
			gfx_handle_t light_cluster_indices_buffer			= {};
			gpu_index_t	 light_cluster_buffer_index				= NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_buffer_uav_index			= NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_indices_buffer_index		= NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_indices_buffer_uav_index = NULL_GPU_INDEX;
			u32			 light_cluster_capacity					= 0;

			gfx_handle_t depth_texture			  = {};
			gfx_handle_t view_model_depth_texture = {};
			gfx_handle_t gbuffer_albedo			  = {};
			gfx_handle_t gbuffer_normal			  = {};
			gfx_handle_t gbuffer_orm			  = {};
			gfx_handle_t gbuffer_emissive		  = {};
			gfx_handle_t lighting_texture		  = {};
			gfx_handle_t world_texture			  = {};
			gpu_index_t	 depth_texture_index	  = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_albedo_index	  = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_normal_index	  = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_orm_index		  = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_emissive_index	  = NULL_GPU_INDEX;
			gpu_index_t	 lighting_texture_index	  = NULL_GPU_INDEX;
			gpu_index_t	 world_texture_index	  = NULL_GPU_INDEX;
		};

		void create_textures(vec2u16_t size);
		void destroy_textures();
		void create_light_cluster_buffers(u8 frame_index, u32 cluster_count);
		void destroy_light_cluster_buffers(u8 frame_index);

		world_render_context_config_t				 _config				 = {};
		world_debug_draw_config_t					 _debug_draw_config		 = {};
		frame_data_t								 _pfd[BACK_BUFFER_COUNT] = {};
		stock_world_renderer_v2_shadow_context_t	 _shadow_context		 = {};
		stock_world_renderer_v2_reflection_context_t _reflection_context	 = {};
		stock_world_renderer_v2_ssao_context_t		 _ssao_context			 = {};
		stock_world_renderer_v2_gi_context_t		 _gi_context			 = {};
		stock_world_renderer_v2_post_context_t		 _post_context			 = {};
		ui::ui_renderer_t*							 _canvas_before_renderer = nullptr;
		ui::ui_renderer_t*							 _canvas_after_renderer	 = nullptr;
		gfx_handle_t								 _retire_semaphore		 = {};
		u64											 _retire_value			 = 0;
		u64											 _retire_values[5]		 = {};
		u32											 _material_max			 = 0;
		u32											 _light_max				 = 0;
		u32											 _mesh_draw_max			 = 0;
		u32											 _mesh_instance_max		 = 0;
		u32											 _sprite_instance_max	 = 0;
		u32											 _line_max				 = 0;
		u32											 _line_instance_max		 = 0;
		u32											 _particle_emitter_max	 = 0;
		u32											 _particle_instance_max	 = 0;
		u32											 _view_max				 = 0;
	};
}
