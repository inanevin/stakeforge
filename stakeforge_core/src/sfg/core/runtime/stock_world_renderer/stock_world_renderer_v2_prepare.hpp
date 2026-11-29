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
#include "core/math/mat4x4.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_gpu_data.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_v2_snapshot.hpp"

namespace sfg
{
	class stock_world_renderer_v2_core_context_t;
	struct world_render_context_config_t;
	struct world_renderer_view_t;

	struct stock_world_renderer_v2_pso_bucket_t
	{
		u32 shader_index	   = UINT32_MAX;
		u32 base_variant_flags = 0;
		u32 batch_offset	   = 0;
		u32 batch_count		   = 0;
		u8	pass_mask		   = stock_world_renderer_v2_pass_flag_none;
		u8	flags			   = stock_world_renderer_v2_renderable_flag_none;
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

		inline span_t<const stock_world_renderer_v2_pso_bucket_t> get_pso_buckets() const
		{
			return {.data = _pso_buckets.data(), .size = _pso_buckets.size()};
		}

		inline u32 get_batch_count() const
		{
			return _batch_count;
		}

		inline u32 get_cull_object_count() const
		{
			return _cull_object_count;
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

		void prepare_views(stock_world_renderer_v2_core_context_t& core, const world_renderer_view_t& main_view, u8 frame_index, gfx_handle_t cmd);
		void prepare_entities_and_bones(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd);
		void prepare_materials(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd);
		void prepare_meshes(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd);
		void prepare_scene_cbv(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index);

		vector_t<entity_history_t>							  _entity_history	  = {};
		vector_t<stock_world_renderer_v2_gpu_bone_previous_t> _bone_history		  = {};
		vector_t<stock_world_renderer_v2_pso_bucket_t>		  _pso_buckets		  = {};
		mat4x4_t											  _previous_view_proj = mat4x4_t::identity;
		u32													  _batch_count		  = 0;
		u32													  _cull_object_count  = 0;
		u32													  _frame			  = 0;
		bool												  _history_valid	  = false;
		bool												  _motion_off		  = true;
	};
}
