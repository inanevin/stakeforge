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
#include "core/data/span.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/frustum.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec3f.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_gpu_data.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_reflection_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_snapshot.hpp"

namespace sfg
{
	class stock_world_renderer_core_context_t;
	struct world_render_context_config_t;
	struct world_renderer_view_t;

	/// <summary>
	/// Identifies the geometric primitive type of a batched forward or editor draw item.
	/// </summary>
	enum class stock_world_renderer_primitive_kind_e : u8
	{
		mesh = 0,
		sprite,
		line,
		particle,
	};

	/// <summary>
	/// Instanced indexed mesh draw batch sharing a pipeline state and index range.
	/// </summary>
	struct stock_world_renderer_draw_batch_t
	{
		gfx_handle_t pipeline		= {};
		u32			 index_count	= 0;
		u32			 start_index	= 0;
		u32			 draw_id		= 0;
		u32			 instance_count = 0;
	};

	/// <summary>
	/// Non-indexed instanced draw batch used for procedural primitives (sprites, lines, decals).
	/// </summary>
	struct stock_world_renderer_primitive_batch_t
	{
		gfx_handle_t pipeline		= {};
		u32			 vertex_count	= 0;
		u32			 draw_id		= 0;
		u32			 instance_count = 0;
	};

	/// <summary>
	/// Sorted forward-pass draw batch supporting meshes, sprites, lines, and particles.
	/// </summary>
	struct stock_world_renderer_forward_batch_t
	{
		gfx_handle_t						  pipeline		 = {};
		u32									  element_count	 = 0;
		u32									  start_index	 = 0;
		u32									  draw_id		 = 0;
		u32									  instance_count = 0;
		stock_world_renderer_primitive_kind_e kind			 = stock_world_renderer_primitive_kind_e::mesh;
	};

	/// <summary>
	/// Prepared draw record used by editor entity-ID picking and selection outline passes.
	/// </summary>
	struct stock_world_renderer_editor_item_t
	{
		gfx_handle_t						  id_pipeline		 = {};
		gfx_handle_t						  selection_pipeline = {};
		u32									  entity_id			 = UINT32_MAX;
		u32									  element_count		 = 0;
		u32									  start_index		 = 0;
		u32									  draw_id			 = 0;
		u32									  instance_count	 = 1;
		stock_world_renderer_primitive_kind_e kind				 = stock_world_renderer_primitive_kind_e::mesh;
		u8									  has_id_pass		 = 0;
	};

	/// <summary>
	/// Prepared shadow-map view slice referencing its culled mesh and sprite batch ranges.
	/// </summary>
	struct stock_world_renderer_shadow_view_t
	{
		gfx_handle_t texture			 = {};
		gpu_index_t	 texture_index		 = NULL_GPU_INDEX;
		u32			 light_index		 = UINT32_MAX;
		u32			 gpu_view_index		 = 0;
		u32			 batch_offset		 = 0;
		u32			 batch_count		 = 0;
		u32			 sprite_batch_offset = 0;
		u32			 sprite_batch_count	 = 0;
		vec2u16_t	 resolution			 = vec2u16_t::zero;
		u8			 layer_index		 = 0;
		u8			 light_type			 = 0;
	};

	/// <summary>
	/// View entry scheduled for clustered light culling with its 3D cluster grid dimensions.
	/// </summary>
	struct stock_world_renderer_clustered_view_t
	{
		u32 gpu_view_index	= 0;
		u32 cluster_count_x = 0;
		u32 cluster_count_y = 0;
		u32 cluster_count_z = 0;
	};

	/// <summary>
	/// Per-cubemap-face culling frustum and batch ranges for a reflection probe capture.
	/// </summary>
	struct stock_world_renderer_reflection_capture_face_t
	{
		frustum_t frustum					= {};
		u32		  gpu_view_index			= 0;
		u32		  depth_batch_offset		= 0;
		u32		  depth_batch_count			= 0;
		u32		  sprite_depth_batch_offset = 0;
		u32		  sprite_depth_batch_count	= 0;
		u32		  line_depth_batch_offset	= 0;
		u32		  line_depth_batch_count	= 0;
		u32		  forward_batch_offset		= 0;
		u32		  forward_batch_count		= 0;
	};

	/// <summary>
	/// Prepared reflection probe capture job describing the target allocation and all six cubemap faces.
	/// </summary>
	struct stock_world_renderer_reflection_capture_t
	{
		const stock_world_renderer_reflection_allocation_t*	 allocation										   = nullptr;
		vec3f_t												 pos											   = vec3f_t::zero;
		f32													 far_plane										   = 0.0f;
		u32													 probe_stable_id								   = UINT32_MAX;
		stock_world_renderer_reflection_probe_capture_mode_e capture_mode									   = stock_world_renderer_reflection_probe_capture_mode_e::manual;
		u8													 skybox_only									   = 0;
		stock_world_renderer_reflection_capture_face_t		 faces[STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT] = {};
	};

	/// <summary>
	/// Performs per-frame CPU culling, draw batching, temporal transform history tracking, and GPU buffer upload preparation for <see cref="stock_world_renderer_t"/>.
	/// </summary>
	class SFG_API stock_world_renderer_prepare_t final
	{
	public:
		stock_world_renderer_prepare_t()													   = default;
		~stock_world_renderer_prepare_t()													   = default;
		stock_world_renderer_prepare_t(const stock_world_renderer_prepare_t& other)			   = delete;
		stock_world_renderer_prepare_t& operator=(const stock_world_renderer_prepare_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Reserves CPU-side batch and history arrays according to <paramref name="config"/>.</summary>
		void init(const world_render_context_config_t& config);

		/// <summary>Clears and releases all CPU-side batch and history arrays.</summary>
		void uninit();

		/// <summary>Invalidates previous-frame entity, bone, and camera motion history (e.g. after a viewport resize or scene cut).</summary>
		void reset_history();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Interpolates snapshot state, culls views/shadows/reflections, builds draw batches, and records GPU buffer uploads onto <paramref name="cmd"/>.</summary>
		void prepare(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the interpolated world-space model matrices for all snapshot entities.</summary>
		inline span_t<const mat4x3_t> get_entity_models() const
		{
			return {.data = _entity_models.data(), .size = _entity_models.size()};
		}

		/// <summary>Returns the culled mesh draw batches for the main depth prepass.</summary>
		inline span_t<const stock_world_renderer_draw_batch_t> get_depth_batches() const
		{
			return {.data = _depth_batches.data(), .size = _depth_batches.size()};
		}

		/// <summary>Returns the culled sprite draw batches for the main depth prepass.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_depth_sprite_batches() const
		{
			return {.data = _depth_sprite_batches.data(), .size = _depth_sprite_batches.size()};
		}

		/// <summary>Returns the culled line draw batches for the main depth prepass.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_depth_line_batches() const
		{
			return {.data = _depth_line_batches.data(), .size = _depth_line_batches.size()};
		}

		/// <summary>Returns the culled opaque mesh draw batches for the G-buffer pass.</summary>
		inline span_t<const stock_world_renderer_draw_batch_t> get_gbuffer_batches() const
		{
			return {.data = _gbuffer_batches.data(), .size = _gbuffer_batches.size()};
		}

		/// <summary>Returns the culled opaque sprite draw batches for the G-buffer pass.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_gbuffer_sprite_batches() const
		{
			return {.data = _gbuffer_sprite_batches.data(), .size = _gbuffer_sprite_batches.size()};
		}

		/// <summary>Returns the culled opaque line draw batches for the G-buffer pass.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_gbuffer_line_batches() const
		{
			return {.data = _gbuffer_line_batches.data(), .size = _gbuffer_line_batches.size()};
		}

		/// <summary>Returns the sorted draw batches for the main forward/transparent pass.</summary>
		inline span_t<const stock_world_renderer_forward_batch_t> get_forward_batches() const
		{
			return {.data = _forward_batches.data(), .size = _forward_batches.size()};
		}

		/// <summary>Returns the depth prepass batches for first-person view-model meshes.</summary>
		inline span_t<const stock_world_renderer_draw_batch_t> get_view_model_depth_batches() const
		{
			return {.data = _view_model_depth_batches.data(), .size = _view_model_depth_batches.size()};
		}

		/// <summary>Returns the forward pass batches for first-person view-model meshes.</summary>
		inline span_t<const stock_world_renderer_draw_batch_t> get_view_model_forward_batches() const
		{
			return {.data = _view_model_forward_batches.data(), .size = _view_model_forward_batches.size()};
		}

		/// <summary>Returns the flattened mesh shadow draw batches indexed by <see cref="get_shadow_views"/>.</summary>
		inline span_t<const stock_world_renderer_draw_batch_t> get_shadow_batches() const
		{
			return {.data = _shadow_batches.data(), .size = _shadow_batches.size()};
		}

		/// <summary>Returns the flattened sprite shadow draw batches indexed by <see cref="get_shadow_views"/>.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_shadow_sprite_batches() const
		{
			return {.data = _shadow_sprite_batches.data(), .size = _shadow_sprite_batches.size()};
		}

		/// <summary>Returns all active shadow views prepared for the current frame.</summary>
		inline span_t<const stock_world_renderer_shadow_view_t> get_shadow_views() const
		{
			return {.data = _shadow_views.data(), .size = _shadow_views.size()};
		}

		/// <summary>Returns all views requiring clustered light-culling compute dispatch.</summary>
		inline span_t<const stock_world_renderer_clustered_view_t> get_clustered_views() const
		{
			return {.data = _clustered_views.data(), .size = _clustered_views.size()};
		}

		/// <summary>Returns the flattened mesh depth batches for reflection probe capture faces.</summary>
		inline span_t<const stock_world_renderer_draw_batch_t> get_reflection_depth_batches() const
		{
			return {.data = _reflection_depth_batches.data(), .size = _reflection_depth_batches.size()};
		}

		/// <summary>Returns the flattened sprite depth batches for reflection probe capture faces.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_reflection_depth_sprite_batches() const
		{
			return {.data = _reflection_depth_sprite_batches.data(), .size = _reflection_depth_sprite_batches.size()};
		}

		/// <summary>Returns the flattened line depth batches for reflection probe capture faces.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_reflection_depth_line_batches() const
		{
			return {.data = _reflection_depth_line_batches.data(), .size = _reflection_depth_line_batches.size()};
		}

		/// <summary>Returns the flattened forward draw batches for reflection probe capture faces.</summary>
		inline span_t<const stock_world_renderer_forward_batch_t> get_reflection_forward_batches() const
		{
			return {.data = _reflection_forward_batches.data(), .size = _reflection_forward_batches.size()};
		}

		/// <summary>Returns the visible draw items used for editor entity-ID and selection rendering.</summary>
		inline span_t<const stock_world_renderer_editor_item_t> get_editor_items() const
		{
			return {.data = _editor_items.data(), .size = _editor_items.size()};
		}

		/// <summary>Returns the reflection probe capture job scheduled for this frame (check <c>allocation != nullptr</c>).</summary>
		inline const stock_world_renderer_reflection_capture_t& get_reflection_capture() const
		{
			return _reflection_capture;
		}

		/// <summary>Returns the number of active reflection probes uploaded to the GPU this frame.</summary>
		inline u32 get_reflection_probe_count() const
		{
			return _reflection_probe_count;
		}

		/// <summary>Returns the total number of GPU mesh instance records uploaded this frame.</summary>
		inline u32 get_mesh_instance_count() const
		{
			return _mesh_instance_count;
		}

		/// <summary>Returns the total number of GPU sprite instance records uploaded this frame.</summary>
		inline u32 get_sprite_instance_count() const
		{
			return _sprite_instance_count;
		}

		/// <summary>Returns the number of GPU line buffers uploaded this frame.</summary>
		inline u32 get_line_count() const
		{
			return _line_count;
		}

		/// <summary>Returns the number of GPU line instance records uploaded this frame.</summary>
		inline u32 get_line_instance_count() const
		{
			return _line_instance_count;
		}

		/// <summary>Returns the number of GPU particle emitter records uploaded this frame.</summary>
		inline u32 get_particle_emitter_count() const
		{
			return _particle_emitter_count;
		}

		/// <summary>Returns the total number of GPU particle instance records uploaded this frame.</summary>
		inline u32 get_particle_instance_count() const
		{
			return _particle_instance_count;
		}

		/// <summary>Returns the culled deferred decal batches for the G-buffer pass.</summary>
		inline span_t<const stock_world_renderer_primitive_batch_t> get_decal_batches() const
		{
			return {.data = _decal_batches.data(), .size = _decal_batches.size()};
		}

		/// <summary>Returns the number of renderables that passed main-camera frustum culling this frame.</summary>
		inline u32 get_visible_renderables_count() const
		{
			return _visible_renderables_count;
		}

		/// <summary>Returns <c>true</c> if motion-vector generation is disabled for this frame (e.g. when GI is inactive).</summary>
		inline bool is_motion_off() const
		{
			return _motion_off;
		}

	private:
		struct entity_history_t
		{
			entity_guid_t							   guid		 = NULL_ENTITY_GUID;
			stock_world_renderer_gpu_entity_previous_t gpu		 = {};
			stock_world_renderer_skin_t				   skin		 = {};
			u32										   seen		 = UINT32_MAX;
			u32										   skin_seen = UINT32_MAX;
		};

		struct shadow_cull_view_t
		{
			frustum_t frustum = {};
		};

		struct shadow_light_group_t
		{
			vec3f_t pos			   = vec3f_t::zero;
			f32		range		   = 0.0f;
			u32		light_index	   = UINT32_MAX;
			u16		view_offset	   = 0;
			u8		view_count	   = 0;
			u8		is_directional = 0;
		};

		void prepare_views_and_shadows(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_reflection_probes(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_lights(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_entities_and_bones(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_materials(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd);
		void prepare_debug_draw(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index);
		void prepare_draws(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, bool gi_active, u8 frame_index, gfx_handle_t cmd);
		void prepare_decals(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index, gfx_handle_t cmd);
		void prepare_scene_cbv(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, bool gi_active, u8 frame_index);

		vector_t<stock_world_renderer_primitive_batch_t>   _decal_batches					= {};
		vector_t<entity_history_t>						   _entity_history					= {};
		vector_t<stock_world_renderer_gpu_bone_previous_t> _bone_history					= {};
		vector_t<mat4x3_t>								   _entity_models					= {};
		vector_t<stock_world_renderer_draw_batch_t>		   _depth_batches					= {};
		vector_t<stock_world_renderer_primitive_batch_t>   _depth_sprite_batches			= {};
		vector_t<stock_world_renderer_primitive_batch_t>   _depth_line_batches				= {};
		vector_t<stock_world_renderer_draw_batch_t>		   _gbuffer_batches					= {};
		vector_t<stock_world_renderer_primitive_batch_t>   _gbuffer_sprite_batches			= {};
		vector_t<stock_world_renderer_primitive_batch_t>   _gbuffer_line_batches			= {};
		vector_t<stock_world_renderer_forward_batch_t>	   _forward_batches					= {};
		vector_t<stock_world_renderer_draw_batch_t>		   _view_model_depth_batches		= {};
		vector_t<stock_world_renderer_draw_batch_t>		   _view_model_forward_batches		= {};
		vector_t<stock_world_renderer_draw_batch_t>		   _shadow_batches					= {};
		vector_t<stock_world_renderer_primitive_batch_t>   _shadow_sprite_batches			= {};
		vector_t<stock_world_renderer_draw_batch_t>		   _reflection_depth_batches		= {};
		vector_t<stock_world_renderer_primitive_batch_t>   _reflection_depth_sprite_batches = {};
		vector_t<stock_world_renderer_primitive_batch_t>   _reflection_depth_line_batches	= {};
		vector_t<stock_world_renderer_forward_batch_t>	   _reflection_forward_batches		= {};
		vector_t<stock_world_renderer_editor_item_t>	   _editor_items					= {};
		vector_t<stock_world_renderer_shadow_view_t>	   _shadow_views					= {};
		vector_t<stock_world_renderer_clustered_view_t>	   _clustered_views					= {};
		vector_t<shadow_cull_view_t>					   _shadow_cull_views				= {};
		vector_t<shadow_light_group_t>					   _shadow_light_groups				= {};
		stock_world_renderer_reflection_capture_t		   _reflection_capture				= {};
		mat4x4_t										   _previous_view_proj				= mat4x4_t::identity;
		u32												   _light_counts[4]					= {};
		u32												   _view_count						= 1;
		u32												   _reflection_probe_count			= 0;
		u32												   _mesh_instance_count				= 0;
		u32												   _sprite_instance_count			= 0;
		u32												   _line_count						= 0;
		u32												   _line_instance_count				= 0;
		u32												   _particle_emitter_count			= 0;
		u32												   _particle_instance_count			= 0;
		u32												   _visible_renderables_count		= 0;
		u32												   _frame							= 0;
		bool											   _history_valid					= false;
		bool											   _motion_off						= true;
	};
}
