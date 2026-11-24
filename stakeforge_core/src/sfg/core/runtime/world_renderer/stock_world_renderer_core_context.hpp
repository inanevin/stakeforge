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

#include "world_render_config.hpp"

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec4f.hpp"
#include "stock_world_renderer_gpu_cluster.hpp"
#include "stock_world_renderer_reflection_context.hpp"
#include "stock_world_renderer_shadow_context.hpp"
#include "core/runtime/world/world_debug_draw_config.hpp"

namespace sfg
{

	namespace ui
	{
		class ui_renderer_t;
	}

	enum stock_world_renderer_render_pass_view_flags_e : u32
	{
		stock_world_renderer_render_pass_view_flag_sample_reflections = 1 << 0,
		stock_world_renderer_render_pass_view_flag_sample_fog		  = 1 << 1,
	};

	struct stock_world_renderer_render_pass_data_view_gpu_t
	{
		mat4x4_t	view								= mat4x4_t::identity;
		mat4x4_t	view_proj							= mat4x4_t::identity;
		mat4x4_t	inv_view							= mat4x4_t::identity;
		mat4x4_t	inv_view_proj						= mat4x4_t::identity;
		vec4f_t		camera_pos							= vec4f_t::zero;
		vec4f_t		cluster_depth						= vec4f_t::zero;
		u32			cluster_dims[4]						= {};
		vec2f_t		viewport_size						= vec2f_t::zero;
		vec2f_t		inv_viewport_size					= vec2f_t::zero;
		f32			near_plane							= 0.0f;
		f32			far_plane							= 0.0f;
		gpu_index_t depth_texture_index					= NULL_GPU_INDEX;
		u32			cluster_buffer_offset				= 0;
		u32			cluster_light_indices_buffer_offset = 0;
		u32			cluster_light_capacity				= 0;
		u32			flags								= stock_world_renderer_render_pass_view_flag_sample_reflections | stock_world_renderer_render_pass_view_flag_sample_fog;
		u32			pad									= 0;
	};

	struct stock_world_renderer_render_pass_data_lighting_gpu_t
	{
		vec4f_t		ambient_color						   = vec4f_t::zero;
		u32			light_counts[4]						   = {};
		gpu_index_t light_buffer_index					   = NULL_GPU_INDEX;
		gpu_index_t shadow_buffer_index					   = NULL_GPU_INDEX;
		gpu_index_t reflection_probe_buffer_index		   = NULL_GPU_INDEX;
		gpu_index_t cluster_buffer_index				   = NULL_GPU_INDEX;
		gpu_index_t cluster_buffer_uav_index			   = NULL_GPU_INDEX;
		gpu_index_t cluster_light_indices_buffer_index	   = NULL_GPU_INDEX;
		gpu_index_t cluster_light_indices_buffer_uav_index = NULL_GPU_INDEX;
		u32			reflection_probe_count				   = 0;
		f32			environment_intensity				   = 1.0f;
		gpu_index_t brdf_lut_index						   = NULL_GPU_INDEX;
		u32			padding								   = 0;
		gpu_index_t main_view_data_index				   = NULL_GPU_INDEX;
	};

	struct stock_world_renderer_render_pass_data_fog_gpu_t
	{
		vec4f_t color_intensity = vec4f_t::zero;
		vec4f_t distance_height = vec4f_t::zero;
		f32		height_falloff	= 0.0f;
		f32		max_opacity		= 0.0f;
		u32		type			= 0;
		u32		pad				= 0;
	};

	struct stock_world_renderer_render_pass_data_deferred_lighting_gpu_t
	{
		vec4f_t		gi_ambient_color		= vec4f_t::zero;
		gpu_index_t gbuffer_albedo_index	= NULL_GPU_INDEX;
		gpu_index_t gbuffer_normal_index	= NULL_GPU_INDEX;
		gpu_index_t gbuffer_orm_index		= NULL_GPU_INDEX;
		gpu_index_t gbuffer_emissive_index	= NULL_GPU_INDEX;
		gpu_index_t ambient_occlusion_index = NULL_GPU_INDEX;
		gpu_index_t gi_diffuse_index		= NULL_GPU_INDEX;
		gpu_index_t gi_specular_index		= NULL_GPU_INDEX;
		u32			debug_view				= 0;
		f32			gi_diffuse_intensity	= 1.0f;
		f32			gi_specular_intensity	= 1.0f;
		f32			gi_probe_contribution	= 1.0f;
		gpu_index_t gi_motion_index			= NULL_GPU_INDEX;
	};

	static_assert(sizeof(stock_world_renderer_render_pass_data_view_gpu_t) == 352);
	static_assert(sizeof(stock_world_renderer_render_pass_data_lighting_gpu_t) == 80);
	static_assert(sizeof(stock_world_renderer_render_pass_data_fog_gpu_t) == 48);
	static_assert(sizeof(stock_world_renderer_render_pass_data_deferred_lighting_gpu_t) == 64);

	struct stock_world_renderer_render_pass_data_post_process_gpu_t
	{
		vec4f_t params0 = vec4f_t::zero;
		vec4f_t params1 = vec4f_t::zero;
		vec4f_t params2 = vec4f_t::zero;
	};

	static_assert(sizeof(stock_world_renderer_render_pass_data_post_process_gpu_t) == 48);

	struct stock_world_renderer_render_pass_data_debug_line_gpu_t
	{
		vec4f_t params = vec4f_t::zero;
	};

	struct stock_world_renderer_render_pass_data_debug_text_gpu_t
	{
		vec4f_t params = vec4f_t::zero;
	};

	class SFG_API stock_world_renderer_core_context_t final
	{
	public:
		stock_world_renderer_core_context_t();
		~stock_world_renderer_core_context_t();
		stock_world_renderer_core_context_t(const stock_world_renderer_core_context_t& other)			 = delete;
		stock_world_renderer_core_context_t& operator=(const stock_world_renderer_core_context_t& other) = delete;
		stock_world_renderer_core_context_t(stock_world_renderer_core_context_t&& other) noexcept;
		stock_world_renderer_core_context_t& operator=(stock_world_renderer_core_context_t&& other) noexcept;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config);
		void uninit();
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------
		void ensure_light_cluster_capacity(u8 frame_index, u32 cluster_count);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------
		inline gfx_handle_t get_command_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_post;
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

		inline ui::ui_renderer_t& get_canvas_before_renderer() const
		{
			return *_canvas_before_renderer;
		}

		inline ui::ui_renderer_t& get_canvas_after_renderer() const
		{
			return *_canvas_after_renderer;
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

		inline stock_world_renderer_shadow_context_t& get_shadow_context()
		{
			return _shadow_context;
		}

		inline const stock_world_renderer_shadow_context_t& get_shadow_context() const
		{
			return _shadow_context;
		}

		inline stock_world_renderer_reflection_context_t& get_reflection_context()
		{
			return _reflection_context;
		}

		inline const stock_world_renderer_reflection_context_t& get_reflection_context() const
		{
			return _reflection_context;
		}

		inline u32 get_entity_max() const
		{
			return _config.entity_max;
		}

		inline u32 get_bone_max() const
		{
			return _config.bone_max;
		}

		inline u64 get_mesh_instance_max() const
		{
			return _config.mesh_draw_max == 0 ? 1 : static_cast<u64>(_config.mesh_draw_max) * (4 + _config.shadow_view_max + (_config.reflection_probe_max == 0 ? 0 : STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT * 3));
		}

		inline u32 get_sprite_max() const
		{
			return _config.sprite_max;
		}

		inline u32 get_sprite_instance_max() const
		{
			return _config.sprite_max == 0 ? 1 : _config.sprite_max * (4 + _config.shadow_view_max + STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT * 3);
		}

		inline u32 get_line_instance_max() const
		{
			return _config.line_max == 0 ? 1 : _config.line_max * (4 + STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT * 3);
		}

		inline u8* get_mapped_line_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_line_buffer;
		}

		inline gfx_handle_t get_line_staging(u8 frame_index) const
		{
			return _pfd[frame_index].line_staging;
		}

		inline gfx_handle_t get_line_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].line_buffer;
		}

		inline u8* get_mapped_line_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_line_instance_buffer;
		}

		inline gfx_handle_t get_line_instance_staging(u8 frame_index) const
		{
			return _pfd[frame_index].line_instance_staging;
		}

		inline gfx_handle_t get_line_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].line_instance_buffer;
		}

		inline gpu_index_t get_line_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].line_buffer_index;
		}

		inline gpu_index_t get_line_instance_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].line_instance_buffer_index;
		}

		inline u32 get_particle_max() const
		{
			return _config.particle_max;
		}

		inline u32 get_particle_instance_max() const
		{
			return _config.particle_max == 0 ? 1 : _config.particle_max * (2 + STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT);
		}

		inline u32 get_debug_texture_max() const
		{
			return _debug_draw_config.texture_max_count;
		}

		inline gfx_handle_t get_world_texture(u8 frame_index) const
		{
			return _pfd[frame_index].post_process_texture;
		}

		inline gfx_handle_t get_lighting_texture(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_texture;
		}

		inline gfx_handle_t get_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture;
		}

		inline gfx_handle_t get_view_model_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].view_model_depth_texture;
		}

		inline gfx_handle_t get_post_process_texture(u8 frame_index) const
		{
			return _pfd[frame_index].post_process_texture;
		}

		inline gfx_handle_t get_gbuffer_albedo_texture(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_albedo;
		}

		inline gfx_handle_t get_gbuffer_normal_texture(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_normal;
		}

		inline gfx_handle_t get_gbuffer_orm_texture(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_orm;
		}

		inline gfx_handle_t get_gbuffer_emissive_texture(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_emissive;
		}

		inline gfx_handle_t get_clustered_lighting_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].clustered_lighting_semaphore;
		}

		inline u64 next_clustered_lighting_semaphore_value(u8 frame_index) const
		{
			return ++_pfd[frame_index].clustered_lighting_semaphore_value;
		}

		inline gpu_index_t get_world_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].post_process_texture_index;
		}

		inline gpu_index_t get_lighting_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_texture_index;
		}

		inline gpu_index_t get_post_process_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].post_process_texture_index;
		}

		inline gpu_index_t get_view_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].view_render_pass_data_index;
		}

		inline gpu_index_t get_lighting_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_render_pass_data_index;
		}

		inline gpu_index_t get_deferred_lighting_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].deferred_lighting_render_pass_data_index;
		}

		inline gpu_index_t get_fog_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].fog_render_pass_data_index;
		}

		inline gpu_index_t get_post_process_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].post_process_render_pass_data_index;
		}

		inline gpu_index_t get_debug_line_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_data_index;
		}

		inline gpu_index_t get_debug_text_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_data_index;
		}

		inline gpu_index_t get_entity_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].entity_buffer_index;
		}

		inline gpu_index_t get_bone_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].bone_buffer_index;
		}

		inline gpu_index_t get_light_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_buffer_index;
		}

		inline gfx_handle_t get_light_cluster_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer;
		}

		inline gfx_handle_t get_light_cluster_indices_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer;
		}

		inline gpu_index_t get_light_cluster_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer_index;
		}

		inline gpu_index_t get_light_cluster_buffer_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer_uav_index;
		}

		inline gpu_index_t get_light_cluster_indices_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer_index;
		}

		inline gpu_index_t get_light_cluster_indices_buffer_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer_uav_index;
		}

		inline gpu_index_t get_gbuffer_albedo_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_albedo_index;
		}

		inline gpu_index_t get_gbuffer_normal_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_normal_index;
		}

		inline gpu_index_t get_gbuffer_orm_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_orm_index;
		}

		inline gpu_index_t get_gbuffer_emissive_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_emissive_index;
		}

		inline gpu_index_t get_depth_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture_index;
		}

		inline gfx_handle_t get_lighting_shader(bool gi_active) const
		{
			return _shaders.lighting[gi_active ? 1 : 0];
		}

		inline gfx_handle_t get_post_combiner_shader() const
		{
			return _shaders.post_combiner;
		}

		inline gfx_handle_t get_debug_line_shader() const
		{
			return _shaders.debug_line;
		}

		inline gfx_handle_t get_debug_triangle_shader() const
		{
			return _shaders.debug_triangle;
		}

		inline gfx_handle_t get_debug_text_shader() const
		{
			return _shaders.debug_text;
		}

		inline gfx_handle_t get_debug_texture_shader() const
		{
			return _shaders.debug_texture;
		}

		inline gfx_handle_t get_clustered_light_culling_shader() const
		{
			return _shaders.clustered_light_culling;
		}

		inline u8* get_mapped_view_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_view_render_pass_data;
		}

		inline u8* get_mapped_lighting_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_lighting_render_pass_data;
		}

		inline u8* get_mapped_deferred_lighting_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_deferred_lighting_render_pass_data;
		}

		inline u8* get_mapped_fog_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_fog_render_pass_data;
		}

		inline u8* get_mapped_post_process_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_post_process_render_pass_data;
		}

		inline u8* get_mapped_entity_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_entity_buffer;
		}

		inline gfx_handle_t get_entity_staging(u8 frame_index) const
		{
			return _pfd[frame_index].entity_staging;
		}

		inline gfx_handle_t get_entity_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].entity_buffer;
		}

		inline u8* get_mapped_mesh_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_mesh_instance_buffer;
		}

		inline gfx_handle_t get_mesh_instance_staging(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instance_staging;
		}

		inline gfx_handle_t get_mesh_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instance_buffer;
		}

		inline gpu_index_t get_mesh_instance_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instance_buffer_index;
		}

		inline u8* get_mapped_sprite_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_sprite_instance_buffer;
		}

		inline gfx_handle_t get_sprite_instance_staging(u8 frame_index) const
		{
			return _pfd[frame_index].sprite_instance_staging;
		}

		inline gfx_handle_t get_sprite_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].sprite_instance_buffer;
		}

		inline gpu_index_t get_sprite_instance_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].sprite_instance_buffer_index;
		}

		inline u8* get_mapped_particle_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_particle_instance_buffer;
		}

		inline gfx_handle_t get_particle_instance_staging(u8 frame_index) const
		{
			return _pfd[frame_index].particle_instance_staging;
		}

		inline gfx_handle_t get_particle_instance_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].particle_instance_buffer;
		}

		inline gpu_index_t get_particle_instance_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].particle_instance_buffer_index;
		}

		inline u8* get_mapped_debug_texture_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_texture_buffer;
		}

		inline gpu_index_t get_debug_texture_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].debug_texture_buffer_index;
		}

		inline u8* get_mapped_bone_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_bone_buffer;
		}

		inline gfx_handle_t get_bone_staging(u8 frame_index) const
		{
			return _pfd[frame_index].bone_staging;
		}

		inline gfx_handle_t get_bone_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].bone_buffer;
		}

		inline gfx_handle_t get_light_staging(u8 frame_index) const
		{
			return _pfd[frame_index].light_staging;
		}

		inline gfx_handle_t get_light_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_buffer;
		}

		inline u8* get_mapped_light_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_light_buffer;
		}

		inline u8* get_mapped_debug_line_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_line_data;
		}

		inline u8* get_mapped_debug_line_vertices(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_line_vertices;
		}

		inline u8* get_mapped_debug_line_indices(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_line_indices;
		}

		inline u8* get_mapped_debug_triangle_vertices(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_triangle_vertices;
		}

		inline u8* get_mapped_debug_triangle_indices(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_triangle_indices;
		}

		inline u8* get_mapped_debug_text_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_text_data;
		}

		inline u8* get_mapped_debug_text_vertices(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_text_vertices;
		}

		inline u8* get_mapped_debug_text_indices(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_debug_text_indices;
		}

		inline gfx_handle_t get_debug_line_vertex_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_vertex_buffer;
		}

		inline gfx_handle_t get_debug_line_index_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_index_buffer;
		}

		inline gfx_handle_t get_debug_triangle_vertex_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_triangle_vertex_buffer;
		}

		inline gfx_handle_t get_debug_triangle_index_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_triangle_index_buffer;
		}

		inline gfx_handle_t get_debug_text_vertex_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_vertex_buffer;
		}

		inline gfx_handle_t get_debug_text_index_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_index_buffer;
		}

		inline vec2u16_t get_size() const
		{
			return _config.size;
		}

		inline u32 get_light_max() const
		{
			return _config.light_max;
		}

		inline u32 get_light_cluster_count_x() const
		{
			return (static_cast<u32>(_config.size.x) + STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE - 1) / STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE;
		}

		inline u32 get_light_cluster_count_y() const
		{
			return (static_cast<u32>(_config.size.y) + STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE - 1) / STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE;
		}

		inline u32 get_light_cluster_count() const
		{
			return get_light_cluster_count_x() * get_light_cluster_count_y() * STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT;
		}

	private:
		void create_texture(vec2u16_t size);
		void destroy_texture();
		void create_light_cluster_buffers(u8 frame_index, u32 cluster_count);
		void destroy_light_cluster_buffers(u8 frame_index);

		struct stock_world_renderer_core_context_frame_data_t
		{
			u8*			 mapped_entity_buffer					   = nullptr;
			u8*			 mapped_mesh_instance_buffer			   = nullptr;
			u8*			 mapped_sprite_instance_buffer			   = nullptr;
			u8*			 mapped_particle_instance_buffer		   = nullptr;
			u8*			 mapped_line_buffer						   = nullptr;
			u8*			 mapped_line_instance_buffer			   = nullptr;
			u8*			 mapped_bone_buffer						   = nullptr;
			u8*			 mapped_debug_triangle_vertices			   = nullptr;
			u8*			 mapped_debug_triangle_indices			   = nullptr;
			gfx_handle_t debug_triangle_vertex_buffer			   = {};
			gfx_handle_t debug_triangle_index_buffer			   = {};
			u8*			 mapped_debug_line_vertices				   = nullptr;
			u8*			 mapped_debug_line_indices				   = nullptr;
			u8*			 mapped_debug_line_data					   = nullptr;
			u8*			 mapped_debug_text_vertices				   = nullptr;
			u8*			 mapped_debug_text_indices				   = nullptr;
			u8*			 mapped_debug_text_data					   = nullptr;
			u8*			 mapped_view_render_pass_data			   = nullptr;
			u8*			 mapped_lighting_render_pass_data		   = nullptr;
			u8*			 mapped_deferred_lighting_render_pass_data = nullptr;
			u8*			 mapped_fog_render_pass_data			   = nullptr;
			u8*			 mapped_post_process_render_pass_data	   = nullptr;
			u8*			 mapped_debug_texture_buffer			   = nullptr;
			u8*			 mapped_light_buffer					   = nullptr;
			gfx_handle_t entity_staging							   = {};
			gfx_handle_t mesh_instance_staging					   = {};
			gfx_handle_t sprite_instance_staging				   = {};
			gfx_handle_t particle_instance_staging				   = {};
			gfx_handle_t line_staging							   = {};
			gfx_handle_t line_instance_staging					   = {};
			gfx_handle_t bone_staging							   = {};
			gfx_handle_t cmd_prepare							   = {};
			gfx_handle_t cmd_depth								   = {};
			gfx_handle_t cmd_gbuffer							   = {};
			gfx_handle_t cmd_lighting							   = {};
			gfx_handle_t cmd_forward							   = {};
			gfx_handle_t cmd_post								   = {};
			gfx_handle_t cmd_finalize							   = {};
			gfx_handle_t cmd_clustered_lighting					   = {};
			gfx_handle_t view_render_pass_data					   = {};
			gfx_handle_t lighting_render_pass_data				   = {};
			gfx_handle_t deferred_lighting_render_pass_data		   = {};
			gfx_handle_t fog_render_pass_data					   = {};
			gfx_handle_t post_process_render_pass_data			   = {};
			gfx_handle_t entity_buffer							   = {};
			gfx_handle_t mesh_instance_buffer					   = {};
			gfx_handle_t sprite_instance_buffer					   = {};
			gfx_handle_t particle_instance_buffer				   = {};
			gfx_handle_t line_instance_buffer					   = {};
			gfx_handle_t line_buffer							   = {};
			gfx_handle_t debug_texture_buffer					   = {};
			gfx_handle_t bone_buffer							   = {};
			gfx_handle_t light_buffer							   = {};
			gfx_handle_t light_staging							   = {};
			gfx_handle_t light_cluster_buffer					   = {};
			gfx_handle_t light_cluster_indices_buffer			   = {};
			gfx_handle_t debug_line_data						   = {};
			gfx_handle_t debug_line_vertex_buffer				   = {};
			gfx_handle_t debug_line_index_buffer				   = {};
			gfx_handle_t debug_text_data						   = {};
			gfx_handle_t debug_text_vertex_buffer				   = {};
			gfx_handle_t debug_text_index_buffer				   = {};
			gfx_handle_t lighting_texture						   = {};
			gfx_handle_t post_process_texture					   = {};
			gfx_handle_t depth_texture							   = {};
			gfx_handle_t view_model_depth_texture				   = {};
			gfx_handle_t gbuffer_albedo							   = {};
			gfx_handle_t gbuffer_normal							   = {};
			gfx_handle_t gbuffer_orm							   = {};
			gfx_handle_t gbuffer_emissive						   = {};
			gfx_handle_t clustered_lighting_semaphore			   = {};
			mutable u64	 clustered_lighting_semaphore_value		   = 0;
			gpu_index_t	 lighting_texture_index					   = NULL_GPU_INDEX;
			gpu_index_t	 post_process_texture_index				   = NULL_GPU_INDEX;
			gpu_index_t	 depth_texture_index					   = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_albedo_index					   = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_normal_index					   = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_orm_index						   = NULL_GPU_INDEX;
			gpu_index_t	 gbuffer_emissive_index					   = NULL_GPU_INDEX;
			gpu_index_t	 view_render_pass_data_index			   = NULL_GPU_INDEX;
			gpu_index_t	 lighting_render_pass_data_index		   = NULL_GPU_INDEX;
			gpu_index_t	 deferred_lighting_render_pass_data_index  = NULL_GPU_INDEX;
			gpu_index_t	 fog_render_pass_data_index				   = NULL_GPU_INDEX;
			gpu_index_t	 post_process_render_pass_data_index	   = NULL_GPU_INDEX;
			gpu_index_t	 entity_buffer_index					   = NULL_GPU_INDEX;
			gpu_index_t	 mesh_instance_buffer_index				   = NULL_GPU_INDEX;
			gpu_index_t	 sprite_instance_buffer_index			   = NULL_GPU_INDEX;
			gpu_index_t	 particle_instance_buffer_index			   = NULL_GPU_INDEX;
			gpu_index_t	 line_instance_buffer_index				   = NULL_GPU_INDEX;
			gpu_index_t	 line_buffer_index						   = NULL_GPU_INDEX;
			gpu_index_t	 debug_texture_buffer_index				   = NULL_GPU_INDEX;
			gpu_index_t	 bone_buffer_index						   = NULL_GPU_INDEX;
			gpu_index_t	 light_buffer_index						   = NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_buffer_index				   = NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_buffer_uav_index			   = NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_indices_buffer_index		   = NULL_GPU_INDEX;
			gpu_index_t	 light_cluster_indices_buffer_uav_index	   = NULL_GPU_INDEX;
			gpu_index_t	 debug_line_data_index					   = NULL_GPU_INDEX;
			gpu_index_t	 debug_text_data_index					   = NULL_GPU_INDEX;
			u32			 light_cluster_capacity					   = 0;
		};

		struct stock_world_renderer_shaders_t
		{
			gfx_handle_t lighting[2]			 = {};
			gfx_handle_t post_combiner			 = {};
			gfx_handle_t debug_line				 = {};
			gfx_handle_t debug_triangle			 = {};
			gfx_handle_t debug_text				 = {};
			gfx_handle_t debug_texture			 = {};
			gfx_handle_t clustered_light_culling = {};
		};

	private:
		stock_world_renderer_core_context_frame_data_t _pfd[BACK_BUFFER_COUNT] = {};
		stock_world_renderer_reflection_context_t	   _reflection_context	   = {};
		stock_world_renderer_shadow_context_t		   _shadow_context		   = {};
		stock_world_renderer_shaders_t				   _shaders				   = {};
		world_render_context_config_t				   _config				   = {};
		world_debug_draw_config_t					   _debug_draw_config	   = {};
		ui::ui_renderer_t*							   _canvas_before_renderer = nullptr;
		ui::ui_renderer_t*							   _canvas_after_renderer  = nullptr;
	};
}
