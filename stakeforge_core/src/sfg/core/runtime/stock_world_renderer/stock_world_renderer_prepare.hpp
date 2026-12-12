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

	enum class stock_world_renderer_primitive_kind_e : u8
	{
		mesh = 0,
		sprite,
		line,
		particle,
	};

	struct stock_world_renderer_draw_batch_t
	{
		gfx_handle_t pipeline		= {};
		u32			 index_count	= 0;
		u32			 start_index	= 0;
		u32			 draw_id		= 0;
		u32			 instance_count = 0;
	};

	struct stock_world_renderer_primitive_batch_t
	{
		gfx_handle_t pipeline		= {};
		u32			 vertex_count	= 0;
		u32			 draw_id		= 0;
		u32			 instance_count = 0;
	};

	struct stock_world_renderer_forward_batch_t
	{
		gfx_handle_t						  pipeline		 = {};
		u32									  element_count	 = 0;
		u32									  start_index	 = 0;
		u32									  draw_id		 = 0;
		u32									  instance_count = 0;
		stock_world_renderer_primitive_kind_e kind			 = stock_world_renderer_primitive_kind_e::mesh;
	};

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

	struct stock_world_renderer_clustered_view_t
	{
		u32 gpu_view_index	= 0;
		u32 cluster_count_x = 0;
		u32 cluster_count_y = 0;
		u32 cluster_count_z = 0;
	};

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

		void init(const world_render_context_config_t& config);
		void uninit();
		void reset_history();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void prepare(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline span_t<const mat4x3_t> get_entity_models() const
		{
			return {.data = _entity_models.data(), .size = _entity_models.size()};
		}

		inline span_t<const stock_world_renderer_draw_batch_t> get_depth_batches() const
		{
			return {.data = _depth_batches.data(), .size = _depth_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_depth_sprite_batches() const
		{
			return {.data = _depth_sprite_batches.data(), .size = _depth_sprite_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_depth_line_batches() const
		{
			return {.data = _depth_line_batches.data(), .size = _depth_line_batches.size()};
		}

		inline span_t<const stock_world_renderer_draw_batch_t> get_gbuffer_batches() const
		{
			return {.data = _gbuffer_batches.data(), .size = _gbuffer_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_gbuffer_sprite_batches() const
		{
			return {.data = _gbuffer_sprite_batches.data(), .size = _gbuffer_sprite_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_gbuffer_line_batches() const
		{
			return {.data = _gbuffer_line_batches.data(), .size = _gbuffer_line_batches.size()};
		}

		inline span_t<const stock_world_renderer_forward_batch_t> get_forward_batches() const
		{
			return {.data = _forward_batches.data(), .size = _forward_batches.size()};
		}

		inline span_t<const stock_world_renderer_draw_batch_t> get_view_model_depth_batches() const
		{
			return {.data = _view_model_depth_batches.data(), .size = _view_model_depth_batches.size()};
		}

		inline span_t<const stock_world_renderer_draw_batch_t> get_view_model_forward_batches() const
		{
			return {.data = _view_model_forward_batches.data(), .size = _view_model_forward_batches.size()};
		}

		inline span_t<const stock_world_renderer_draw_batch_t> get_shadow_batches() const
		{
			return {.data = _shadow_batches.data(), .size = _shadow_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_shadow_sprite_batches() const
		{
			return {.data = _shadow_sprite_batches.data(), .size = _shadow_sprite_batches.size()};
		}

		inline span_t<const stock_world_renderer_shadow_view_t> get_shadow_views() const
		{
			return {.data = _shadow_views.data(), .size = _shadow_views.size()};
		}

		inline span_t<const stock_world_renderer_clustered_view_t> get_clustered_views() const
		{
			return {.data = _clustered_views.data(), .size = _clustered_views.size()};
		}

		inline span_t<const stock_world_renderer_draw_batch_t> get_reflection_depth_batches() const
		{
			return {.data = _reflection_depth_batches.data(), .size = _reflection_depth_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_reflection_depth_sprite_batches() const
		{
			return {.data = _reflection_depth_sprite_batches.data(), .size = _reflection_depth_sprite_batches.size()};
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_reflection_depth_line_batches() const
		{
			return {.data = _reflection_depth_line_batches.data(), .size = _reflection_depth_line_batches.size()};
		}

		inline span_t<const stock_world_renderer_forward_batch_t> get_reflection_forward_batches() const
		{
			return {.data = _reflection_forward_batches.data(), .size = _reflection_forward_batches.size()};
		}

		inline span_t<const stock_world_renderer_editor_item_t> get_editor_items() const
		{
			return {.data = _editor_items.data(), .size = _editor_items.size()};
		}

		inline const stock_world_renderer_reflection_capture_t& get_reflection_capture() const
		{
			return _reflection_capture;
		}

		inline u32 get_reflection_probe_count() const
		{
			return _reflection_probe_count;
		}

		inline u32 get_mesh_instance_count() const
		{
			return _mesh_instance_count;
		}

		inline u32 get_sprite_instance_count() const
		{
			return _sprite_instance_count;
		}

		inline u32 get_line_count() const
		{
			return _line_count;
		}

		inline u32 get_line_instance_count() const
		{
			return _line_instance_count;
		}

		inline u32 get_particle_emitter_count() const
		{
			return _particle_emitter_count;
		}

		inline u32 get_particle_instance_count() const
		{
			return _particle_instance_count;
		}

		inline span_t<const stock_world_renderer_primitive_batch_t> get_decal_batches() const
		{
			return {.data = _decal_batches.data(), .size = _decal_batches.size()};
		}

		inline u32 get_visible_renderables_count() const
		{
			return _visible_renderables_count;
		}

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
