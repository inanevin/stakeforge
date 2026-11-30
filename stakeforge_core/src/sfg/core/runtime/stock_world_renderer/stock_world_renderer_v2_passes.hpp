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
#include "core/gfx/common/gfx_constants.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	class stock_world_renderer_v2_core_context_t;
	class stock_world_renderer_v2_prepare_t;
	class stock_world_renderer_v2_shaders_t;
	struct stock_world_renderer_v2_snapshot_t;
	struct world_renderer_view_t;

	class SFG_API stock_world_renderer_v2_passes_t final
	{
	public:
		static void record_prepare(stock_world_renderer_v2_core_context_t& core, stock_world_renderer_v2_prepare_t& prepare, const stock_world_renderer_v2_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index);
		static void record_clustered_lighting(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, const stock_world_renderer_v2_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);
		static void record_ssao(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);
		static u32	record_shadows(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static u32	record_depth_prepass(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static u32	record_gbuffer(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static u32	record_reflection_capture(
			const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static void record_reflection_prefilter(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, const stock_world_renderer_v2_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);
		static u32	record_lighting(stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_shaders_t& shaders, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static u32	record_forward(const stock_world_renderer_v2_core_context_t& core,
								   const stock_world_renderer_v2_prepare_t&		 prepare,
								   const stock_world_renderer_v2_snapshot_t&	 snapshot,
								   const world_renderer_view_t&					 main_view,
								   u8											 frame_index,
								   gpu_index_t									 global_cbv_index,
								   gfx_handle_t									 global_layout);
		static void record_bloom(const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);
		static u32	record_post_process(
			const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_shaders_t& shaders, const stock_world_renderer_v2_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static u32 record_finalize(const stock_world_renderer_v2_core_context_t& core,
								   const stock_world_renderer_v2_prepare_t&		 prepare,
								   const stock_world_renderer_v2_shaders_t&		 shaders,
								   const stock_world_renderer_v2_snapshot_t&	 snapshot,
								   const world_renderer_view_t&					 main_view,
								   u8											 frame_index,
								   gpu_index_t									 global_cbv_index,
								   gfx_handle_t									 global_layout);
		static u32 record_selection(
			gfx_handle_t cmd, const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
		static u32 record_entity_ids(gfx_handle_t cmd, const stock_world_renderer_v2_core_context_t& core, const stock_world_renderer_v2_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
	};
}
