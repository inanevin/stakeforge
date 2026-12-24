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

#include "stock_world_renderer_gpu_data.hpp"

#include "core/common/sfg_exports.hpp"
#include "core/common/size_definitions.hpp"
#include "core/data/bitmask.hpp"
#include "core/data/fixed_vector.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/aabb.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/project/project_settings.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/resources/material_limits.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/shader_limits.hpp"
#include "core/runtime/world/directional_shadow_settings.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/environment_debug_view.hpp"
#include "core/runtime/world/post_process_settings.hpp"
#include "core/runtime/world/world_canvas_render_snapshot.hpp"
#include "core/runtime/world/world_debug_render_snapshot.hpp"
#include "core/runtime/world/world_gi_settings.hpp"
#include "core/runtime/world_renderer/world_renderer_camera.hpp"
#include "core/runtime/world_renderer/world_renderer_snapshot_timing.hpp"

namespace sfg
{
	class world_t;
	struct world_render_context_config_t;
	struct world_debug_draw_config_t;

	/// <summary>
	/// Bitmask specifying which stock renderer passes a material or draw item participates in.
	/// </summary>
	enum class stock_world_renderer_pass_flags_e : u8
	{
		none		= 0,
		gbuffer		= 1 << 0,
		forward		= 1 << 1,
		depth		= 1 << 2,
		shadow		= 1 << 3,
		id			= 1 << 4,
		reflections = 1 << 5,
	};

	/// <summary>
	/// Per-draw behavioral flags stored on snapshot draw items.
	/// </summary>
	enum class stock_world_renderer_renderable_flags_e : u8
	{
		none			 = 0,
		world_space_aabb = 1 << 0,
		view_model		 = 1 << 1,
		dynamic_gi		 = 1 << 2,
	};

	/// <summary>
	/// Distance and height attenuation model used by snapshot fog settings.
	/// </summary>
	enum class stock_world_renderer_fog_type_e : u32
	{
		linear,
		exponential,
		exponential_squared,
		exponential_height,
	};

	/// <summary>
	/// Snapshot copy of world fog parameters.
	/// </summary>
	struct stock_world_renderer_fog_t
	{
		vec4f_t							color		   = vec4f_t::zero;
		f32								intensity	   = 0.0f;
		f32								density		   = 0.01f;
		f32								start_distance = 0.0f;
		f32								end_distance   = 100.0f;
		f32								height		   = 0.0f;
		f32								height_falloff = 0.1f;
		f32								max_opacity	   = 1.0f;
		stock_world_renderer_fog_type_e type		   = stock_world_renderer_fog_type_e::exponential;
	};

	/// <summary>
	/// Snapshot copy of screen-space fade and letterbox overlay parameters.
	/// </summary>
	struct stock_world_renderer_screen_t
	{
		vec3f_t fade_color		  = vec3f_t::zero;
		f32		fade_opacity	  = 0.0f;
		vec3f_t letterbox_color	  = vec3f_t::zero;
		f32		letterbox_opacity = 0.0f;
		f32		letterbox_amount  = 1.0f;
		f32		letterbox_aspect  = 2.39f;
	};

	/// <summary>
	/// Snapshot copy of world environment lighting, skybox material, GI, and debug view settings.
	/// </summary>
	struct stock_world_renderer_environment_t
	{
		vec4f_t					 ambient_color			 = vec4f_t::zero;
		world_gi_settings_t		 gi						 = {};
		entity_id_t				 gi_environment_probe_id = NULL_ENTITY_ID;
		u32						 material_index			 = UINT32_MAX;
		f32						 intensity				 = 1.0f;
		environment_debug_view_e debug_view				 = environment_debug_view_e::none;
		bool					 wireframe				 = false;
	};

	/// <summary>
	/// Snapshot copy of screen-space ambient occlusion parameters.
	/// </summary>
	struct stock_world_renderer_ssao_t
	{
		f32 radius_world			 = 0.75f;
		f32 bias					 = 0.1f;
		f32 intensity				 = 1.0f;
		f32 power					 = 2.0f;
		f32 random_rotation_strength = 1.0f;
		f32 blur_sharpness			 = 16.0f;
		f32 small_scale				 = 1.0f;
		f32 large_scale				 = 1.0f;
		u32 direction_count			 = 8;
		u32 step_count				 = 4;
		u8	enabled					 = 0;
	};

	/// <summary>
	/// Snapshot copy of bloom parameters.
	/// </summary>
	struct stock_world_renderer_bloom_t
	{
		f32 strength	  = 0.04f;
		f32 filter_radius = 0.01f;
		u8	enabled		  = 0;
	};

	/// <summary>
	/// Snapshot copy of SMAA anti-aliasing parameters.
	/// </summary>
	struct stock_world_renderer_smaa_t
	{
		f32 threshold = 0.1f;
		u8	enabled	  = 0;
	};

	/// <summary>
	/// Snapshot copy of the selected volume's post-processing, exposure, tonemapping, LUT, SSAO, bloom, and SMAA settings.
	/// </summary>
	struct stock_world_renderer_post_process_t
	{
		render_resource_handle_t	 lut_texture		  = {};
		entity_id_t					 volume_id			  = NULL_ENTITY_ID;
		post_process_auto_exposure_t auto_exposure		  = {};
		post_process_lpm_t			 lpm				  = {};
		f32							 lut_strength		  = 1.0f;
		stock_world_renderer_ssao_t	 ssao				  = {};
		stock_world_renderer_smaa_t	 smaa				  = {};
		stock_world_renderer_bloom_t bloom				  = {};
		f32							 exposure_ev		  = 0.0f;
		f32							 saturation			  = 1.0f;
		f32							 temperature		  = 0.0f;
		f32							 tint				  = 0.0f;
		f32							 reinhard_white_point = 6.0f;
		exposure_mode_e				 exposure_mode		  = exposure_mode_e::fixed;
		tonemap_mode_e				 tonemap_mode		  = tonemap_mode_e::reinhard;
	};

	/// <summary>
	/// Snapshot shader entry storing resolved pipeline state variants and their bitmask flags.
	/// </summary>
	struct stock_world_renderer_shader_t
	{
		render_resource_handle_t psos[SFG_SHADER_MAX_PSO_VARIANTS]		= {};
		u32						 pso_flags[SFG_SHADER_MAX_PSO_VARIANTS] = {};
		u32						 pso_count								= 0;

		/// <summary>Finds the pipeline state variant matching <paramref name="flags"/>, or returns an empty handle if not present.</summary>
		inline render_resource_handle_t find_pso(bitmask_t<u32> flags) const
		{
			const u32 want = flags.value();

			for (u32 i = 0; i < pso_count; ++i)
			{
				if (pso_flags[i] == want)
					return psos[i];
			}

			return {};
		}
	};

	/// <summary>
	/// Snapshot material entry referencing render-thread texture, sampler, and per-frame parameter buffer handles.
	/// </summary>
	struct stock_world_renderer_material_t
	{
		render_resource_handle_t material_textures[SFG_MATERIAL_MAX_TEXTURES] = {};
		render_resource_handle_t material_samplers[SFG_MATERIAL_MAX_TEXTURES] = {};
		render_resource_handle_t material_buffers[BACK_BUFFER_COUNT]		  = {};
		u32						 shader_index								  = UINT32_MAX;
		u32						 texture_count								  = 0;
		u32						 particle_variant_flags						  = 0;
		u8						 pass_mask									  = static_cast<u8>(stock_world_renderer_pass_flags_e::none);
		u8						 double_sided								  = 0;
		u8						 use_alpha_cutoff							  = 0;
	};

	/// <summary>
	/// Snapshot entity transform pair (previous and current poses) for render-time interpolation.
	/// </summary>
	struct stock_world_renderer_entity_t
	{
		entity_guid_t guid		 = NULL_ENTITY_GUID;
		quat_t		  prev_rot	 = quat_t::identity;
		quat_t		  rot		 = quat_t::identity;
		vec3f_t		  prev_pos	 = vec3f_t::zero;
		vec3f_t		  pos		 = vec3f_t::zero;
		vec3f_t		  prev_scale = vec3f_t::one;
		vec3f_t		  scale		 = vec3f_t::one;
		entity_id_t	  entity_id	 = NULL_ENTITY_ID;
	};

	/// <summary>
	/// Snapshot skinning palette range associating a skinned mesh draw with its bone slice in <see cref="stock_world_renderer_snapshot_t::bones"/>.
	/// </summary>
	struct stock_world_renderer_skin_t
	{
		render_resource_handle_t mesh_handle  = {};
		resource_handle_t		 skeleton	  = NULL_RESOURCE_HANDLE;
		u32						 entity_index = UINT32_MAX;
		u32						 bone_offset  = 0;
		u32						 bone_count	  = 0;
	};

	/// <summary>
	/// Snapshot entry wrapping a single GPU bone transform matrix.
	/// </summary>
	struct stock_world_renderer_bone_t
	{
		stock_world_renderer_gpu_bone_t gpu_bone = {};
	};

	/// <summary>
	/// Light emitter category used by snapshot and GPU light records.
	/// </summary>
	enum class stock_world_renderer_light_type_e : u32
	{
		directional,
		point,
		spot,
		area,
		count,
	};

	/// <summary>
	/// Snapshot light record carrying current/previous poses, photometry, cone/area geometry, and shadow settings.
	/// </summary>
	struct stock_world_renderer_light_t
	{
		quat_t							  prev_rot				  = {};
		quat_t							  rot					  = {};
		render_resource_handle_t		  cookie_texture		  = {};
		vec3f_t							  prev_pos				  = vec3f_t::zero;
		f32								  intensity				  = 1.0f;
		vec3f_t							  pos					  = vec3f_t::zero;
		f32								  range					  = 10.0f;
		vec3f_t							  color					  = vec3f_t::one;
		f32								  inner_cone_degrees	  = 30.0f;
		f32								  outer_cone_degrees	  = 45.0f;
		f32								  area_width			  = 1.0f;
		f32								  area_height			  = 1.0f;
		f32								  area_shadow_fov_degrees = 150.0f;
		directional_shadow_settings_t	  directional_shadows	  = {};
		f32								  shadow_near_plane		  = 0.1f;
		f32								  shadow_bias			  = 0.001f;
		f32								  shadow_normal_bias	  = 0.01f;
		stock_world_renderer_light_type_e type					  = stock_world_renderer_light_type_e::point;
		u32								  stable_id				  = UINT32_MAX;
		u16								  shadow_resolution		  = 1024;
		u8								  flags					  = 0;
		u8								  cast_shadows			  = 0;
	};

	/// <summary>
	/// Source content captured into a reflection probe cubemap.
	/// </summary>
	enum class stock_world_renderer_reflection_probe_capture_type_e : u8
	{
		skybox,
		scene,
	};

	/// <summary>
	/// Recapture cadence for a reflection probe.
	/// </summary>
	enum class stock_world_renderer_reflection_probe_capture_mode_e : u8
	{
		manual,
		realtime,
	};

	/// <summary>
	/// Snapshot reflection probe record carrying transform, capture parameters, and generation counter.
	/// </summary>
	struct stock_world_renderer_reflection_probe_t
	{
		quat_t												 prev_rot				= quat_t::identity;
		quat_t												 rot					= quat_t::identity;
		vec3f_t												 prev_pos				= vec3f_t::zero;
		f32													 diffuse_intensity		= 1.0f;
		vec3f_t												 pos					= vec3f_t::zero;
		f32													 specular_intensity		= 1.0f;
		vec3f_t												 prev_scale				= vec3f_t::one;
		vec3f_t												 scale					= vec3f_t::one;
		vec3f_t												 extents				= {5.0f, 5.0f, 5.0f};
		f32													 max_distance			= 0.0f;
		f32													 near_plane				= 0.1f;
		f32													 far_plane				= 1000.0f;
		u32													 stable_id				= UINT32_MAX;
		u32													 generation				= 0;
		u32													 realtime_tick_interval = 30;
		u16													 resolution				= 256;
		stock_world_renderer_reflection_probe_capture_type_e capture_type			= stock_world_renderer_reflection_probe_capture_type_e::scene;
		stock_world_renderer_reflection_probe_capture_mode_e capture_mode			= stock_world_renderer_reflection_probe_capture_mode_e::manual;
		u8													 is_global				= 0;
		u8													 disabled				= 0;
	};

	/// <summary>
	/// Snapshot draw item for a static or skinned mesh submesh.
	/// </summary>
	struct stock_world_renderer_mesh_draw_t
	{
		aabb_t					 aabb			= {};
		render_resource_handle_t mesh_handle	= {};
		u32						 entity_index	= UINT32_MAX;
		u32						 material_index = UINT32_MAX;
		u32						 shader_index	= UINT32_MAX;
		u32						 skinning_index = UINT32_MAX;
		u32						 index_count	= 0;
		u32						 start_index	= 0;
		u32						 start_vertex	= 0;
		u8						 pass_mask		= static_cast<u8>(stock_world_renderer_pass_flags_e::none);
		u8						 flags			= static_cast<u8>(stock_world_renderer_renderable_flags_e::none);
		u8						 material_slot	= 0;
	};

	/// <summary>
	/// Snapshot draw item for a world-space sprite renderer.
	/// </summary>
	struct stock_world_renderer_sprite_draw_t
	{
		aabb_t					 aabb			  = {};
		render_resource_handle_t texture		  = {};
		vec2f_t					 uv_start		  = vec2f_t::zero;
		vec2f_t					 uv_size		  = vec2f_t::zero;
		vec2f_t					 size			  = vec2f_t::zero;
		u32						 entity_index	  = UINT32_MAX;
		u32						 material_index	  = UINT32_MAX;
		u32						 shader_index	  = UINT32_MAX;
		u8						 pass_mask		  = static_cast<u8>(stock_world_renderer_pass_flags_e::none);
		u8						 flags			  = static_cast<u8>(stock_world_renderer_renderable_flags_e::none);
		u8						 is_linear_sample = 0;
	};

	/// <summary>
	/// Snapshot record for a projected deferred decal.
	/// </summary>
	struct stock_world_renderer_decal_t
	{
		vec4f_t					 tint			= vec4f_t::one;
		vec4f_t					 uv_rect		= {0.0f, 0.0f, 1.0f, 1.0f};
		vec3f_t					 half_extents	= {0.5f, 0.5f, 0.1f};
		render_resource_handle_t texture		= {};
		f32						 opacity		= 1.0f;
		f32						 angle_fade_cos = 0.5f;
		i32						 sort_order		= 0;
		u32						 entity_index	= UINT32_MAX;
		u32						 material_index = UINT32_MAX;
	};

	/// <summary>
	/// Snapshot draw item for a polyline renderer referencing an entry in <see cref="stock_world_renderer_snapshot_t::lines"/>.
	/// </summary>
	struct stock_world_renderer_line_draw_t
	{
		static inline constexpr f32 MITER_LIMIT = 2.0f;

		aabb_t aabb			  = {};
		u32	   entity_index	  = UINT32_MAX;
		u32	   material_index = UINT32_MAX;
		u32	   shader_index	  = UINT32_MAX;
		u8	   pass_mask	  = static_cast<u8>(stock_world_renderer_pass_flags_e::none);
		u8	   flags		  = static_cast<u8>(stock_world_renderer_renderable_flags_e::none);
	};

	/// <summary>
	/// Snapshot state for a single live CPU particle with previous and current positions for interpolation.
	/// </summary>
	struct stock_world_renderer_particle_t
	{
		vec3f_t position		  = vec3f_t::zero;
		f32		rotation		  = 0.0f;
		vec3f_t previous_position = vec3f_t::zero;
		f32		size			  = 0.0f;
		vec3f_t velocity		  = vec3f_t::zero;
		f32		pad				  = 0.0f;
		vec4f_t color			  = vec4f_t::zero;
	};

	/// <summary>
	/// Snapshot draw item for a particle emitter referencing a contiguous slice in <see cref="stock_world_renderer_snapshot_t::particles"/>.
	/// </summary>
	struct stock_world_renderer_particle_draw_t
	{
		aabb_t					 aabb			  = {};
		render_resource_handle_t texture		  = {};
		vec2f_t					 uv_start		  = vec2f_t::zero;
		vec2f_t					 uv_size		  = vec2f_t::zero;
		u32						 entity_index	  = UINT32_MAX;
		u32						 material_index	  = UINT32_MAX;
		u32						 shader_index	  = UINT32_MAX;
		u32						 particle_start	  = 0;
		u32						 particle_count	  = 0;
		f32						 aspect			  = 1.0f;
		f32						 velocity_stretch = 0.0f;
		u8						 pass_mask		  = static_cast<u8>(stock_world_renderer_pass_flags_e::none);
		u8						 flags			  = static_cast<u8>(stock_world_renderer_renderable_flags_e::none);
		u8						 alignment		  = 0;
		u8						 is_linear_sample = 0;
	};

	/// <summary>
	/// Self-contained, render-thread-safe scene snapshot produced from a <see cref="world_t"/> and consumed by <see cref="stock_world_renderer_t"/>.
	/// </summary>
	struct SFG_API stock_world_renderer_snapshot_t
	{
		world_renderer_snapshot_timing_t						timing			  = {};
		engine_shadow_settings_t								shadows			  = {};
		world_renderer_camera_t									main_view		  = {};
		stock_world_renderer_environment_t						environment		  = {};
		stock_world_renderer_fog_t								fog				  = {};
		stock_world_renderer_screen_t							screen			  = {};
		stock_world_renderer_post_process_t						post_process	  = {};
		world_debug_render_snapshot_t							debug_draw		  = {};
		world_canvas_render_snapshot_t							canvas			  = {};
		fixed_vector_t<stock_world_renderer_shader_t>			shaders			  = {};
		fixed_vector_t<stock_world_renderer_material_t>			materials		  = {};
		fixed_vector_t<stock_world_renderer_entity_t>			entities		  = {};
		fixed_vector_t<stock_world_renderer_skin_t>				skins			  = {};
		fixed_vector_t<stock_world_renderer_bone_t>				bones			  = {};
		fixed_vector_t<stock_world_renderer_light_t>			lights			  = {};
		fixed_vector_t<stock_world_renderer_reflection_probe_t> reflection_probes = {};
		fixed_vector_t<stock_world_renderer_mesh_draw_t>		mesh_draws		  = {};
		fixed_vector_t<stock_world_renderer_sprite_draw_t>		sprite_draws	  = {};
		fixed_vector_t<stock_world_renderer_line_draw_t>		line_draws		  = {};
		fixed_vector_t<stock_world_renderer_gpu_line_t>			lines			  = {};
		fixed_vector_t<stock_world_renderer_particle_draw_t>	particle_draws	  = {};
		fixed_vector_t<stock_world_renderer_particle_t>			particles		  = {};

		fixed_vector_t<stock_world_renderer_decal_t> decals = {};

		bool resources_retained = false;

		/// <summary>Allocates all snapshot fixed vectors and nested debug/canvas snapshots according to <paramref name="config"/> and <paramref name="debug_draw_config"/>.</summary>
		void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config);

		/// <summary>Releases retained render resources and frees all snapshot buffers.</summary>
		void uninit();

		/// <summary>Retains reference counts on all <see cref="render_resource_handle_t"/> values referenced by this snapshot.</summary>
		void retain_resources();

		/// <summary>Releases reference counts acquired by <see cref="retain_resources"/>.</summary>
		void release_resources();

		/// <summary>Extracts entities, renderables, lights, probes, environment, post-processing, canvases, and debug draws from <paramref name="world"/> into <paramref name="snapshot"/>.</summary>
		static void produce(world_t& world, stock_world_renderer_snapshot_t& snapshot, const project_settings_t& project_settings, const world_renderer_camera_t& camera);
	};
}
