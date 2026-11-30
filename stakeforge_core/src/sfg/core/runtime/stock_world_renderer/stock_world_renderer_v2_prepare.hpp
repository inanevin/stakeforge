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
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_gpu_data.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_snapshot.hpp"

namespace sfg
{
	class stock_world_renderer_v2_core_context_t;
	struct world_render_context_config_t;
	struct world_renderer_view_t;

	struct stock_world_renderer_v2_draw_batch_t
	{
		gfx_handle_t pipeline		= {};
		u32			 index_count	= 0;
		u32			 start_index	= 0;
		u32			 draw_id		= 0;
		u32			 instance_count = 0;
	};

	struct stock_world_renderer_v2_shadow_view_t
	{
		gfx_handle_t texture		= {};
		gpu_index_t	 texture_index	= NULL_GPU_INDEX;
		u32			 light_index	= UINT32_MAX;
		u32			 gpu_view_index = 0;
		u32			 batch_offset	= 0;
		u32			 batch_count	= 0;
		vec2u16_t	 resolution		= vec2u16_t::zero;
		u8			 layer_index	= 0;
		u8			 light_type		= 0;
	};

	class SFG_API stock_world_renderer_v2_prepare_t final
	{
	public:
		stock_world_renderer_v2_prepare_t()															 = default;
		~stock_world_renderer_v2_prepare_t()														 = default;
		stock_world_renderer_v2_prepare_t(const stock_world_renderer_v2_prepare_t& other)			 = delete;
		stock_world_renderer_v2_prepare_t& operator=(const stock_world_renderer_v2_prepare_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(const world_render_context_config_t& config);
		void uninit();
		void reset_history();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void prepare(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline span_t<const stock_world_renderer_v2_draw_batch_t> get_depth_batches() const
		{
			return {.data = _depth_batches.data(), .size = _depth_batches.size()};
		}

		inline span_t<const stock_world_renderer_v2_draw_batch_t> get_gbuffer_batches() const
		{
			return {.data = _gbuffer_batches.data(), .size = _gbuffer_batches.size()};
		}

		inline span_t<const stock_world_renderer_v2_draw_batch_t> get_shadow_batches() const
		{
			return {.data = _shadow_batches.data(), .size = _shadow_batches.size()};
		}

		inline span_t<const stock_world_renderer_v2_shadow_view_t> get_shadow_views() const
		{
			return {.data = _shadow_views.data(), .size = _shadow_views.size()};
		}

		inline u32 get_mesh_instance_count() const
		{
			return _mesh_instance_count;
		}

		inline bool is_motion_off() const
		{
			return _motion_off;
		}

	private:
		struct entity_history_t
		{
			entity_guid_t								  guid		= NULL_ENTITY_GUID;
			stock_world_renderer_v2_gpu_entity_previous_t gpu		= {};
			stock_world_renderer_v2_skin_t				  skin		= {};
			u32											  seen		= UINT32_MAX;
			u32											  skin_seen = UINT32_MAX;
		};

		struct shadow_cull_view_t
		{
			frustum_t frustum = {};
		};

		struct shadow_light_group_t
		{
			vec3f_t pos			   = vec3f_t::zero;
			f32		range		   = 0.0f;
			u16		view_offset	   = 0;
			u8		view_count	   = 0;
			u8		is_directional = 0;
		};

		void prepare_views_and_shadows(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_entities_and_bones(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_materials(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd);
		void prepare_draws(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index, gfx_handle_t cmd);
		void prepare_scene_cbv(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index);

		vector_t<entity_history_t>							  _entity_history	   = {};
		vector_t<stock_world_renderer_v2_gpu_bone_previous_t> _bone_history		   = {};
		vector_t<mat4x3_t>									  _entity_models	   = {};
		vector_t<stock_world_renderer_v2_draw_batch_t>		  _depth_batches	   = {};
		vector_t<stock_world_renderer_v2_draw_batch_t>		  _gbuffer_batches	   = {};
		vector_t<stock_world_renderer_v2_draw_batch_t>		  _shadow_batches	   = {};
		vector_t<stock_world_renderer_v2_shadow_view_t>		  _shadow_views		   = {};
		vector_t<shadow_cull_view_t>						  _shadow_cull_views   = {};
		vector_t<shadow_light_group_t>						  _shadow_light_groups = {};
		mat4x4_t											  _previous_view_proj  = mat4x4_t::identity;
		u32													  _mesh_instance_count = 0;
		u32													  _frame			   = 0;
		bool												  _history_valid	   = false;
		bool												  _motion_off		   = true;
	};
}
