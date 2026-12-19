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
	class stock_world_renderer_core_context_t;
	class stock_world_renderer_prepare_t;
	class stock_world_renderer_shaders_t;
	struct stock_world_renderer_snapshot_t;
	struct world_renderer_view_t;

	/// <summary>
	/// Static command-recording entry points for each rendering stage of <see cref="stock_world_renderer_t"/>.
	/// </summary>
	/// <remarks>Each graphics pass returns the number of recorded draw calls; compute passes return <c>void</c>.</remarks>
	class SFG_API stock_world_renderer_passes_t final
	{
	public:
		stock_world_renderer_passes_t() = delete;

		/// <summary>Uploads interpolated transforms, lights, materials, draw instances, and scene CBVs on the prepare command buffer.</summary>
		static void record_prepare(stock_world_renderer_core_context_t& core, stock_world_renderer_prepare_t& prepare, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index);

		/// <summary>Records compute light-clustering dispatch for all clustered views in <paramref name="prepare"/>.</summary>
		static void record_clustered_lighting(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);

		/// <summary>Records the deinterleaved SSAO and bilateral blur compute passes.</summary>
		static void record_ssao(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);

		/// <summary>Records shadow-map depth draws for all active directional, point, spot, and area shadow views.</summary>
		static u32 record_shadows(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records the main-camera depth prepass (meshes, sprites, and lines).</summary>
		static u32 record_depth_prepass(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records deferred decal draws into the active G-buffer render pass on <paramref name="cmd"/>.</summary>
		static u32 record_decals(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index);

		/// <summary>Records opaque G-buffer geometry, deferred decals, and optional GI motion/feedback outputs.</summary>
		static u32 record_gbuffer(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records cubemap face draws for the reflection probe scheduled for capture this frame.</summary>
		static u32 record_reflection_capture(
			const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records diffuse spherical harmonics projection and specular GGX prefiltering compute passes for the captured reflection probe.</summary>
		static void record_reflection_prefilter(const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);

		/// <summary>Records the fullscreen deferred lighting pass combining G-buffer, clustered lights, shadows, SSAO, reflections, and GI.</summary>
		static u32 record_lighting(stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records transparent/forward primitives, skybox, view-model geometry, and pre-post-process UI canvases.</summary>
		static u32 record_forward(stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records the mip-chain bloom downsample and upsample compute passes.</summary>
		static void record_bloom(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, u8 frame_index, gpu_index_t global_cbv_index);

		/// <summary>Records auto-exposure histogram/reduction, bloom composition, tonemapping, color grading, and SMAA passes.</summary>
		static u32 record_post_process(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records post-process UI canvases and 3D/2D debug draw overlays onto the final world texture.</summary>
		static u32 record_finalize(stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records selection mask draws for <paramref name="selected_entities"/> onto <paramref name="cmd"/>.</summary>
		static u32 record_selection(
			gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		/// <summary>Records per-entity ID draws onto <paramref name="cmd"/> for GPU viewport picking.</summary>
		static u32 record_entity_ids(gfx_handle_t cmd, const stock_world_renderer_core_context_t& core, const stock_world_renderer_prepare_t& prepare, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);
	};
}
