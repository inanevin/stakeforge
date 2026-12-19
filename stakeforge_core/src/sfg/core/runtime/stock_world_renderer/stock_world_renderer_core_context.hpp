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
#include "core/runtime/stock_world_renderer/stock_world_renderer_gi_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_post_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_reflection_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_shadow_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_ssao_context.hpp"
#include "core/runtime/world/world_debug_draw_config.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

namespace sfg
{
	namespace ui
	{
		class ui_renderer_t;
	}

	struct stock_world_renderer_snapshot_t;

	/// <summary>Screen-space pixel width and height of a clustered lighting tile.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE = 32;

	/// <summary>Number of logarithmic depth slices in the clustered lighting frustum grid.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT = 16;

	/// <summary>Maximum number of lights assigned to a single clustered lighting cell.</summary>
	static inline constexpr u32 STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY = 96;

	/// <summary>
	/// Owns core per-frame GPU command buffers, structured buffers, G-buffer/lighting/depth render targets, canvas renderers, and optional feature sub-contexts for <see cref="stock_world_renderer_t"/>.
	/// </summary>
	class SFG_API stock_world_renderer_core_context_t final
	{
	public:
		stock_world_renderer_core_context_t()															 = default;
		~stock_world_renderer_core_context_t()															 = default;
		stock_world_renderer_core_context_t(const stock_world_renderer_core_context_t& other)			 = delete;
		stock_world_renderer_core_context_t& operator=(const stock_world_renderer_core_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Allocates per-frame GPU buffers, render targets, command buffers, UI canvas renderers, and sub-contexts according to <paramref name="config"/> and <paramref name="debug_draw_config"/>.</summary>
		void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config);

		/// <summary>Destroys all GPU buffers, textures, command buffers, UI canvas renderers, and sub-contexts.</summary>
		void uninit();

		/// <summary>Recreates resolution-dependent G-buffer, depth, lighting, world, and active optional sub-context targets for <paramref name="size"/> (pixels).</summary>
		void resize(vec2u16_t size);

		/// <summary>Lazily creates or retires optional sub-context GPU resources (SSAO, GI, bloom, auto-exposure, SMAA) based on <paramref name="snapshot"/> settings.</summary>
		void tick_optional_contexts(const stock_world_renderer_snapshot_t& snapshot);

		/// <summary>Ensures the clustered lighting cell and light-index buffers for <paramref name="frame_index"/> can hold at least <paramref name="cluster_count"/> clusters.</summary>
		void ensure_light_cluster_capacity(u8 frame_index, u32 cluster_count);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the current render target resolution in pixels.</summary>
		inline vec2u16_t get_size() const
		{
			return _config.size;
		}

		/// <summary>Returns the debug draw capacity configuration used to initialize debug vertex/index buffers.</summary>
		inline const world_debug_draw_config_t& get_debug_draw_config() const
		{
			return _debug_draw_config;
		}

		/// <summary>Returns the configured maximum number of entities per frame.</summary>
		inline u32 get_entity_max() const
		{
			return _config.entity_max;
		}

		/// <summary>Returns the configured maximum number of skinning bones per frame.</summary>
		inline u32 get_bone_max() const
		{
			return _config.bone_max;
		}

		/// <summary>Returns the allocated GPU material buffer capacity.</summary>
		inline u32 get_material_max() const
		{
			return _material_max;
		}

		/// <summary>Returns the allocated GPU light buffer capacity.</summary>
		inline u32 get_light_max() const
		{
			return _light_max;
		}

		/// <summary>Returns the horizontal tile count of the main-view clustered lighting grid.</summary>
		inline u32 get_light_cluster_count_x() const
		{
			return (static_cast<u32>(_config.size.x) + STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE;
		}

		/// <summary>Returns the vertical tile count of the main-view clustered lighting grid.</summary>
		inline u32 get_light_cluster_count_y() const
		{
			return (static_cast<u32>(_config.size.y) + STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE;
		}

		/// <summary>Returns the total 3D cluster count for the main view.</summary>
		inline u32 get_light_cluster_count() const
		{
			return get_light_cluster_count_x() * get_light_cluster_count_y() * STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT;
		}

		/// <summary>Returns the configured maximum number of mesh draws per frame.</summary>
		inline u32 get_mesh_draw_max() const
		{
			return _mesh_draw_max;
		}

		/// <summary>Returns the allocated GPU mesh instance buffer capacity across all views.</summary>
		inline u32 get_mesh_instance_max() const
		{
			return _mesh_instance_max;
		}

		/// <summary>Returns the allocated GPU sprite instance buffer capacity.</summary>
		inline u32 get_sprite_instance_max() const
		{
			return _sprite_instance_max;
		}

		/// <summary>Returns the allocated GPU line buffer capacity.</summary>
		inline u32 get_line_max() const
		{
			return _line_max;
		}

		/// <summary>Returns the allocated GPU line instance buffer capacity.</summary>
		inline u32 get_line_instance_max() const
		{
			return _line_instance_max;
		}

		/// <summary>Returns the allocated GPU particle emitter buffer capacity.</summary>
		inline u32 get_particle_emitter_max() const
		{
			return _particle_emitter_max;
		}

		/// <summary>Returns the allocated GPU particle instance buffer capacity.</summary>
		inline u32 get_particle_instance_max() const
		{
			return _particle_instance_max;
		}

		/// <summary>Returns the allocated GPU views buffer capacity.</summary>
		inline u32 get_view_max() const
		{
			return _view_max;
		}

		/// <summary>Returns the command buffer used for GPU buffer uploads and prepare copies on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_prepare(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_prepare;
		}

		/// <summary>Returns the command buffer used for the main depth prepass on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_depth(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_depth;
		}

		/// <summary>Returns the command buffer used for G-buffer and decal rendering on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_gbuffer(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_gbuffer;
		}

		/// <summary>Returns the command buffer used for deferred lighting on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_lighting(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_lighting;
		}

		/// <summary>Returns the command buffer used for forward/transparent rendering on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_forward(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_forward;
		}

		/// <summary>Returns the command buffer used for post-processing on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_post(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_post;
		}

		/// <summary>Returns the command buffer used for final UI and debug overlay compositing on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_finalize(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_finalize;
		}

		/// <summary>Returns the compute command buffer used for clustered light culling on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_command_buffer_clustered_lighting(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_clustered_lighting;
		}

		/// <summary>Returns the synchronization semaphore for clustered light culling completion on <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_clustered_lighting_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].clustered_lighting_semaphore;
		}

		/// <summary>Increments and returns the next signal value for the clustered lighting semaphore on <paramref name="frame_index"/>.</summary>
		inline u64 next_clustered_lighting_semaphore_value(u8 frame_index)
		{
			return ++_pfd[frame_index].clustered_lighting_semaphore_value;
		}

		/// <summary>Returns the mutable per-frame <see cref="stock_world_renderer_gpu_scene_t"/> constant buffer.</summary>
		inline buffer_gpu_t& get_scene_cbv(u8 frame_index)
		{
			return _pfd[frame_index].scene_cbv;
		}

		/// <summary>Returns the const per-frame <see cref="stock_world_renderer_gpu_scene_t"/> constant buffer.</summary>
		inline const buffer_gpu_t& get_scene_cbv(u8 frame_index) const
		{
			return _pfd[frame_index].scene_cbv;
		}

		/// <summary>Returns the mutable per-frame GPU views structured buffer.</summary>
		inline buffer_t& get_views_buffer(u8 frame_index)
		{
			return _pfd[frame_index].views;
		}

		/// <summary>Returns the const per-frame GPU views structured buffer.</summary>
		inline const buffer_t& get_views_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].views;
		}

		/// <summary>Returns the mutable per-frame GPU entities structured buffer.</summary>
		inline buffer_t& get_entities_buffer(u8 frame_index)
		{
			return _pfd[frame_index].entities;
		}

		/// <summary>Returns the const per-frame GPU entities structured buffer.</summary>
		inline const buffer_t& get_entities_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].entities;
		}

		/// <summary>Returns the mutable per-frame previous-frame entity transforms buffer (for motion vectors).</summary>
		inline buffer_t& get_previous_entities_buffer(u8 frame_index)
		{
			return _pfd[frame_index].previous_entities;
		}

		/// <summary>Returns the const per-frame previous-frame entity transforms buffer.</summary>
		inline const buffer_t& get_previous_entities_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].previous_entities;
		}

		/// <summary>Returns the mutable per-frame skinning bone matrices buffer.</summary>
		inline buffer_t& get_bones_buffer(u8 frame_index)
		{
			return _pfd[frame_index].bones;
		}

		/// <summary>Returns the const per-frame skinning bone matrices buffer.</summary>
		inline const buffer_t& get_bones_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].bones;
		}

		/// <summary>Returns the mutable per-frame previous-frame skinning bone matrices buffer.</summary>
		inline buffer_t& get_previous_bones_buffer(u8 frame_index)
		{
			return _pfd[frame_index].previous_bones;
		}

		/// <summary>Returns the const per-frame previous-frame skinning bone matrices buffer.</summary>
		inline const buffer_t& get_previous_bones_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].previous_bones;
		}

		/// <summary>Returns the mutable per-frame GPU materials structured buffer.</summary>
		inline buffer_t& get_materials_buffer(u8 frame_index)
		{
			return _pfd[frame_index].materials;
		}

		/// <summary>Returns the const per-frame GPU materials structured buffer.</summary>
		inline const buffer_t& get_materials_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].materials;
		}

		/// <summary>Returns the mutable per-frame mesh instance structured buffer.</summary>
		inline buffer_t& get_mesh_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].mesh_instances;
		}

		/// <summary>Returns the const per-frame mesh instance structured buffer.</summary>
		inline const buffer_t& get_mesh_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].mesh_instances;
		}

		/// <summary>Returns the mutable per-frame sprite instance structured buffer.</summary>
		inline buffer_t& get_sprite_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].sprite_instances;
		}

		/// <summary>Returns the const per-frame sprite instance structured buffer.</summary>
		inline const buffer_t& get_sprite_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].sprite_instances;
		}

		/// <summary>Returns the mutable per-frame deferred decals structured buffer.</summary>
		inline buffer_t& get_decals_buffer(u8 frame_index)
		{
			return _pfd[frame_index].decals;
		}

		/// <summary>Returns the const per-frame deferred decals structured buffer.</summary>
		inline const buffer_t& get_decals_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].decals;
		}

		/// <summary>Returns the mutable per-frame polyline data structured buffer.</summary>
		inline buffer_t& get_lines_buffer(u8 frame_index)
		{
			return _pfd[frame_index].lines;
		}

		/// <summary>Returns the const per-frame polyline data structured buffer.</summary>
		inline const buffer_t& get_lines_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].lines;
		}

		/// <summary>Returns the mutable per-frame polyline instance structured buffer.</summary>
		inline buffer_t& get_line_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].line_instances;
		}

		/// <summary>Returns the const per-frame polyline instance structured buffer.</summary>
		inline const buffer_t& get_line_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].line_instances;
		}

		/// <summary>Returns the mutable per-frame particle emitter structured buffer.</summary>
		inline buffer_t& get_particle_emitters_buffer(u8 frame_index)
		{
			return _pfd[frame_index].particle_emitters;
		}

		/// <summary>Returns the const per-frame particle emitter structured buffer.</summary>
		inline const buffer_t& get_particle_emitters_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].particle_emitters;
		}

		/// <summary>Returns the mutable per-frame particle instance structured buffer.</summary>
		inline buffer_t& get_particle_instances_buffer(u8 frame_index)
		{
			return _pfd[frame_index].particle_instances;
		}

		/// <summary>Returns the const per-frame particle instance structured buffer.</summary>
		inline const buffer_t& get_particle_instances_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].particle_instances;
		}

		/// <summary>Returns the mutable per-frame lights structured buffer.</summary>
		inline buffer_t& get_lights_buffer(u8 frame_index)
		{
			return _pfd[frame_index].lights;
		}

		/// <summary>Returns the const per-frame lights structured buffer.</summary>
		inline const buffer_t& get_lights_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].lights;
		}

		/// <summary>Returns the mutable per-frame debug billboard textures GPU buffer.</summary>
		inline buffer_gpu_t& get_debug_textures_buffer(u8 frame_index)
		{
			return _pfd[frame_index].debug_textures;
		}

		/// <summary>Returns the const per-frame debug billboard textures GPU buffer.</summary>
		inline const buffer_gpu_t& get_debug_textures_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].debug_textures;
		}

		/// <summary>Returns the mutable per-frame debug line vertex buffer.</summary>
		inline buffer_gpu_t& get_debug_line_vb(u8 frame_index)
		{
			return _pfd[frame_index].debug_line_vb;
		}

		/// <summary>Returns the const per-frame debug line vertex buffer.</summary>
		inline const buffer_gpu_t& get_debug_line_vb(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_vb;
		}

		/// <summary>Returns the mutable per-frame debug line index buffer.</summary>
		inline buffer_gpu_t& get_debug_line_ib(u8 frame_index)
		{
			return _pfd[frame_index].debug_line_ib;
		}

		/// <summary>Returns the const per-frame debug line index buffer.</summary>
		inline const buffer_gpu_t& get_debug_line_ib(u8 frame_index) const
		{
			return _pfd[frame_index].debug_line_ib;
		}

		/// <summary>Returns the mutable per-frame debug triangle vertex buffer.</summary>
		inline buffer_gpu_t& get_debug_triangle_vb(u8 frame_index)
		{
			return _pfd[frame_index].debug_triangle_vb;
		}

		/// <summary>Returns the const per-frame debug triangle vertex buffer.</summary>
		inline const buffer_gpu_t& get_debug_triangle_vb(u8 frame_index) const
		{
			return _pfd[frame_index].debug_triangle_vb;
		}

		/// <summary>Returns the mutable per-frame debug triangle index buffer.</summary>
		inline buffer_gpu_t& get_debug_triangle_ib(u8 frame_index)
		{
			return _pfd[frame_index].debug_triangle_ib;
		}

		/// <summary>Returns the const per-frame debug triangle index buffer.</summary>
		inline const buffer_gpu_t& get_debug_triangle_ib(u8 frame_index) const
		{
			return _pfd[frame_index].debug_triangle_ib;
		}

		/// <summary>Returns the mutable per-frame debug text vertex buffer.</summary>
		inline buffer_gpu_t& get_debug_text_vb(u8 frame_index)
		{
			return _pfd[frame_index].debug_text_vb;
		}

		/// <summary>Returns the const per-frame debug text vertex buffer.</summary>
		inline const buffer_gpu_t& get_debug_text_vb(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_vb;
		}

		/// <summary>Returns the mutable per-frame debug text index buffer.</summary>
		inline buffer_gpu_t& get_debug_text_ib(u8 frame_index)
		{
			return _pfd[frame_index].debug_text_ib;
		}

		/// <summary>Returns the const per-frame debug text index buffer.</summary>
		inline const buffer_gpu_t& get_debug_text_ib(u8 frame_index) const
		{
			return _pfd[frame_index].debug_text_ib;
		}

		/// <summary>Returns the GPU handle of the clustered lighting cell buffer for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_light_cluster_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer;
		}

		/// <summary>Returns the SRV bindless index of the clustered lighting cell buffer.</summary>
		inline gpu_index_t get_light_cluster_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer_index;
		}

		/// <summary>Returns the UAV bindless index of the clustered lighting cell buffer.</summary>
		inline gpu_index_t get_light_cluster_buffer_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_buffer_uav_index;
		}

		/// <summary>Returns the GPU handle of the clustered lighting light-index list buffer.</summary>
		inline gfx_handle_t get_light_cluster_indices_buffer(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer;
		}

		/// <summary>Returns the SRV bindless index of the clustered lighting light-index list buffer.</summary>
		inline gpu_index_t get_light_cluster_indices_buffer_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer_index;
		}

		/// <summary>Returns the UAV bindless index of the clustered lighting light-index list buffer.</summary>
		inline gpu_index_t get_light_cluster_indices_buffer_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].light_cluster_indices_buffer_uav_index;
		}

		/// <summary>Returns the main depth buffer texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture;
		}

		/// <summary>Returns the SRV bindless index of the main depth buffer for <paramref name="frame_index"/>.</summary>
		inline gpu_index_t get_depth_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].depth_texture_index;
		}

		/// <summary>Returns the dedicated depth buffer handle used for first-person view-model rendering.</summary>
		inline gfx_handle_t get_view_model_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].view_model_depth_texture;
		}

		/// <summary>Returns the G-buffer albedo texture handle for <paramref name="frame_index"/>.</summary>
		inline gfx_handle_t get_gbuffer_albedo(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_albedo;
		}

		/// <summary>Returns the SRV bindless index of the G-buffer albedo texture.</summary>
		inline gpu_index_t get_gbuffer_albedo_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_albedo_index;
		}

		/// <summary>Returns the G-buffer encoded world-normal texture handle.</summary>
		inline gfx_handle_t get_gbuffer_normal(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_normal;
		}

		/// <summary>Returns the SRV bindless index of the G-buffer world-normal texture.</summary>
		inline gpu_index_t get_gbuffer_normal_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_normal_index;
		}

		/// <summary>Returns the G-buffer occlusion/roughness/metallic (ORM) texture handle.</summary>
		inline gfx_handle_t get_gbuffer_orm(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_orm;
		}

		/// <summary>Returns the SRV bindless index of the G-buffer ORM texture.</summary>
		inline gpu_index_t get_gbuffer_orm_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_orm_index;
		}

		/// <summary>Returns the G-buffer emissive radiance texture handle.</summary>
		inline gfx_handle_t get_gbuffer_emissive(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_emissive;
		}

		/// <summary>Returns the SRV bindless index of the G-buffer emissive texture.</summary>
		inline gpu_index_t get_gbuffer_emissive_index(u8 frame_index) const
		{
			return _pfd[frame_index].gbuffer_emissive_index;
		}

		/// <summary>Returns the HDR lighting accumulation texture handle.</summary>
		inline gfx_handle_t get_lighting_texture(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_texture;
		}

		/// <summary>Returns the SRV bindless index of the HDR lighting accumulation texture.</summary>
		inline gpu_index_t get_lighting_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].lighting_texture_index;
		}

		/// <summary>Returns the final LDR composited world output texture handle.</summary>
		inline gfx_handle_t get_world_texture(u8 frame_index) const
		{
			return _pfd[frame_index].world_texture;
		}

		/// <summary>Returns the SRV bindless index of the final composited world output texture.</summary>
		inline gpu_index_t get_world_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].world_texture_index;
		}

		/// <summary>Returns the mutable shadow-map sub-context.</summary>
		inline stock_world_renderer_shadow_context_t& get_shadow_context()
		{
			return _shadow_context;
		}

		/// <summary>Returns the const shadow-map sub-context.</summary>
		inline const stock_world_renderer_shadow_context_t& get_shadow_context() const
		{
			return _shadow_context;
		}

		/// <summary>Returns the mutable reflection-probe sub-context.</summary>
		inline stock_world_renderer_reflection_context_t& get_reflection_context()
		{
			return _reflection_context;
		}

		/// <summary>Returns the const reflection-probe sub-context.</summary>
		inline const stock_world_renderer_reflection_context_t& get_reflection_context() const
		{
			return _reflection_context;
		}

		/// <summary>Returns the mutable SSAO sub-context.</summary>
		inline stock_world_renderer_ssao_context_t& get_ssao_context()
		{
			return _ssao_context;
		}

		/// <summary>Returns the const SSAO sub-context.</summary>
		inline const stock_world_renderer_ssao_context_t& get_ssao_context() const
		{
			return _ssao_context;
		}

		/// <summary>Returns the mutable Brixelizer GI sub-context.</summary>
		inline stock_world_renderer_gi_context_t& get_gi_context()
		{
			return _gi_context;
		}

		/// <summary>Returns the const Brixelizer GI sub-context.</summary>
		inline const stock_world_renderer_gi_context_t& get_gi_context() const
		{
			return _gi_context;
		}

		/// <summary>Returns the mutable post-processing sub-context.</summary>
		inline stock_world_renderer_post_context_t& get_post_context()
		{
			return _post_context;
		}

		/// <summary>Returns the const post-processing sub-context.</summary>
		inline const stock_world_renderer_post_context_t& get_post_context() const
		{
			return _post_context;
		}

		/// <summary>Returns the UI renderer used to draw pre-post-process world canvases.</summary>
		inline ui::ui_renderer_t& get_canvas_before_renderer()
		{
			return *_canvas_before_renderer;
		}

		/// <summary>Returns the const UI renderer used to draw pre-post-process world canvases.</summary>
		inline const ui::ui_renderer_t& get_canvas_before_renderer() const
		{
			return *_canvas_before_renderer;
		}

		/// <summary>Returns the UI renderer used to draw post-process world canvases.</summary>
		inline ui::ui_renderer_t& get_canvas_after_renderer()
		{
			return *_canvas_after_renderer;
		}

		/// <summary>Returns the const UI renderer used to draw post-process world canvases.</summary>
		inline const ui::ui_renderer_t& get_canvas_after_renderer() const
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
			u64			 clustered_lighting_semaphore_value = 0;

			buffer_gpu_t scene_cbv			= {};
			buffer_t	 views				= {};
			buffer_t	 entities			= {};
			buffer_t	 previous_entities	= {};
			buffer_t	 bones				= {};
			buffer_t	 previous_bones		= {};
			buffer_t	 materials			= {};
			buffer_t	 mesh_instances		= {};
			buffer_t	 sprite_instances	= {};
			buffer_t	 decals				= {};
			buffer_t	 lines				= {};
			buffer_t	 line_instances		= {};
			buffer_t	 particle_emitters	= {};
			buffer_t	 particle_instances = {};
			buffer_t	 lights				= {};
			buffer_gpu_t debug_textures		= {};
			buffer_gpu_t debug_line_vb		= {};
			buffer_gpu_t debug_line_ib		= {};
			buffer_gpu_t debug_triangle_vb	= {};
			buffer_gpu_t debug_triangle_ib	= {};
			buffer_gpu_t debug_text_vb		= {};
			buffer_gpu_t debug_text_ib		= {};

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

		world_render_context_config_t			  _config				  = {};
		world_debug_draw_config_t				  _debug_draw_config	  = {};
		frame_data_t							  _pfd[BACK_BUFFER_COUNT] = {};
		stock_world_renderer_shadow_context_t	  _shadow_context		  = {};
		stock_world_renderer_reflection_context_t _reflection_context	  = {};
		stock_world_renderer_ssao_context_t		  _ssao_context			  = {};
		stock_world_renderer_gi_context_t		  _gi_context			  = {};
		stock_world_renderer_post_context_t		  _post_context			  = {};
		ui::ui_renderer_t*						  _canvas_before_renderer = nullptr;
		ui::ui_renderer_t*						  _canvas_after_renderer  = nullptr;
		gfx_handle_t							  _retire_semaphore		  = {};
		u64										  _retire_value			  = 0;
		u64										  _retire_values[5]		  = {};
		u32										  _material_max			  = 0;
		u32										  _light_max			  = 0;
		u32										  _mesh_draw_max		  = 0;
		u32										  _mesh_instance_max	  = 0;
		u32										  _sprite_instance_max	  = 0;
		u32										  _line_max				  = 0;
		u32										  _line_instance_max	  = 0;
		u32										  _particle_emitter_max	  = 0;
		u32										  _particle_instance_max  = 0;
		u32										  _view_max				  = 0;
	};
}
