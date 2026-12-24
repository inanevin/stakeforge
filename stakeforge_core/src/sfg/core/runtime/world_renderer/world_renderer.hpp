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
#include "core/gfx/common/gfx_constants.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	template <typename T> struct span_t;
	class world_t;
	struct vec2u16_t;
	struct project_settings_t;
	struct world_render_context_config_t;
	struct world_debug_draw_config_t;
	struct world_renderer_view_t;
	struct world_renderer_camera_t;
	struct world_renderer_snapshot_timing_t;

	/// <summary>
	/// Abstract renderer interface that turns a <see cref="world_t"/> into GPU output using triple-buffered snapshots.
	/// </summary>
	/// <remarks>Game plugins can supply a custom implementation via <see cref="game_plugin_callbacks_t::create_world_renderer"/> or use the built-in <see cref="stock_world_renderer_t"/>.</remarks>
	class SFG_API world_renderer_t
	{
	public:
		world_renderer_t() = default;
		virtual ~world_renderer_t();
		world_renderer_t(const world_renderer_t& other)			   = delete;
		world_renderer_t& operator=(const world_renderer_t& other) = delete;

		/// <summary>Number of snapshot mailbox slots used to decouple simulation snapshot production from render-thread consumption.</summary>
		static inline constexpr u8 SNAPSHOT_SLOT_COUNT = 3;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Initializes GPU resources, pipelines, and snapshot slots using <paramref name="config"/> and <paramref name="debug_draw_config"/>.</summary>
		virtual void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config) = 0;

		/// <summary>Releases all GPU resources and snapshot storage. Must be called when the render thread is idle.</summary>
		virtual void uninit() = 0;

		/// <summary>Resizes resolution-dependent render targets and resets temporal history to <paramref name="size"/> (pixels).</summary>
		virtual void resize(vec2u16_t size) = 0;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Reads back completed GPU pass timestamp queries for <paramref name="frame_index"/> and publishes them to performance metrics.</summary>
		virtual void collect_timings(u8 frame_index) = 0;

		/// <summary>Captures <paramref name="world"/> using the supplied view. A null camera entity indicates no resolved view.</summary>
		/// <returns>Index of the populated producer snapshot slot (<c>0</c> to <c>SNAPSHOT_SLOT_COUNT - 1</c>).</returns>
		virtual u8 produce_snapshot(world_t& world, const project_settings_t& project_settings, const world_renderer_snapshot_timing_t& timing, const world_renderer_camera_t& camera) = 0;

		/// <summary>Publishes the latest produced snapshot to the lock-free mailbox so the render thread can acquire it.</summary>
		virtual void publish_snapshot() = 0;

		/// <summary>Acquires the most recently published snapshot slot for consumption on the render thread.</summary>
		virtual void acquire_snapshot() = 0;

		/// <summary>Computes interpolated camera matrices and frustum planes in <paramref name="out_view"/> from <paramref name="camera"/>.</summary>
		/// <param name="interpolation_alpha">Normalized interpolation factor in <c>[0, 1]</c> between previous and current camera poses.</param>
		virtual void build_render_view(const world_renderer_camera_t& camera, const vec2u16_t& resolution, f32 interpolation_alpha, world_renderer_view_t& out_view) const = 0;

		/// <summary>Records and submits main scene passes (prepare, shadows, depth, G-buffer, lighting, reflections, GI, and forward) for <paramref name="frame_index"/>.</summary>
		virtual void render_scene(f32 interpolation_alpha, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) = 0;

		/// <summary>Records and submits post-processing passes (bloom, auto-exposure, tonemapping, and AA) for <paramref name="frame_index"/>.</summary>
		virtual void render_post_process(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) = 0;

		/// <summary>Records and submits final compositing passes (world UI canvases and debug draw overlays) for <paramref name="frame_index"/>.</summary>
		virtual void render_finalize(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) = 0;

		/// <summary>Records selection highlight geometry for <paramref name="selected_entities"/> onto <paramref name="cmd"/> (used by editor outline rendering).</summary>
		virtual void draw_selection(gfx_handle_t cmd, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const = 0;

		/// <summary>Records entity ID geometry onto <paramref name="cmd"/> for GPU viewport picking.</summary>
		virtual void draw_entity_ids(gfx_handle_t cmd, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const = 0;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the simulation timing metadata stored on the currently active render-thread snapshot.</summary>
		virtual const world_renderer_snapshot_timing_t& get_render_snapshot_timing() const = 0;

		/// <summary>Returns the current render target dimensions in pixels.</summary>
		virtual vec2u16_t get_size() const = 0;

		/// <summary>Returns the main camera <see cref="world_renderer_view_t"/> computed for <paramref name="frame_index"/>.</summary>
		virtual const world_renderer_view_t& get_render_view(u8 frame_index) const = 0;

		/// <summary>Returns the bindless SRV index of the final composited world output texture for <paramref name="frame_index"/>.</summary>
		virtual gpu_index_t get_world_texture_final(u8 frame_index) const = 0;

		/// <summary>Returns the bindless SRV index of the unlit albedo texture for <paramref name="frame_index"/>.</summary>
		virtual gpu_index_t get_world_texture_unlit(u8 frame_index) const = 0;

		/// <summary>Returns the backend handle of the main depth buffer texture for <paramref name="frame_index"/>.</summary>
		virtual gfx_handle_t get_depth_texture(u8 frame_index) const = 0;

		/// <summary>Returns the bindless SRV index of the main depth buffer texture for <paramref name="frame_index"/>.</summary>
		virtual gpu_index_t get_depth_texture_index(u8 frame_index) const = 0;

		/// <summary>Returns the index of the snapshot slot currently bound for rendering.</summary>
		virtual u8 get_render_snapshot_slot() const = 0;
	};
}
