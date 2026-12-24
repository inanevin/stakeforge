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

#include "core/data/atomic.hpp"
#include "core/math/vec2u16.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_core_context.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_prepare.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_shaders.hpp"
#include "core/runtime/stock_world_renderer/stock_world_renderer_snapshot.hpp"
#include "core/runtime/world_renderer/world_renderer.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

namespace sfg
{
	/// <summary>
	/// Built-in deferred/forward hybrid <see cref="world_renderer_t"/> implementation featuring clustered lighting, cascaded/cubemap shadows, reflection probes, SSAO, Brixelizer GI, bloom, auto-exposure, SMAA, world UI canvases, and debug overlays.
	/// </summary>
	/// <remarks>Custom <see cref="world_renderer_t"/> implementations can wrap an instance and inspect its core context, prepare state, shaders, and active snapshot to compose custom passes.</remarks>
	class SFG_API stock_world_renderer_t final : public world_renderer_t
	{
	public:
		stock_world_renderer_t()											   = default;
		~stock_world_renderer_t() override									   = default;
		stock_world_renderer_t(const stock_world_renderer_t& other)			   = delete;
		stock_world_renderer_t& operator=(const stock_world_renderer_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Initializes the core context, prepare state, built-in shaders, and triple-buffered snapshots.</summary>
		void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config) override;

		/// <summary>Destroys all GPU resources, pipelines, and snapshot slots. Must be called when rendering is stopped.</summary>
		void uninit() override;

		/// <summary>Resizes resolution-dependent render targets and resets temporal motion/GI history.</summary>
		void resize(vec2u16_t size) override;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Collects completed GPU pass timings for <paramref name="frame_index"/> into performance metrics.</summary>
		void collect_timings(u8 frame_index) override;

		/// <summary>Captures a complete scene snapshot from <paramref name="world"/> into the producer slot.</summary>
		u8 produce_snapshot(world_t& world, const project_settings_t& project_settings, const world_renderer_snapshot_timing_t& timing, const world_renderer_camera_t& camera) override;

		/// <summary>Publishes the latest producer snapshot to the lock-free render-thread mailbox.</summary>
		void publish_snapshot() override;

		/// <summary>Acquires the latest published snapshot slot on the render thread.</summary>
		void acquire_snapshot() override;

		/// <summary>Interpolates <paramref name="camera"/> at <paramref name="interpolation_alpha"/> and populates <paramref name="out_view"/>.</summary>
		void build_render_view(const world_renderer_camera_t& camera, const vec2u16_t& resolution, f32 interpolation_alpha, world_renderer_view_t& out_view) const override;

		/// <summary>Records and submits prepare, shadow, depth, G-buffer, SSAO, clustered lighting, reflection, GI, deferred lighting, and forward passes.</summary>
		void render_scene(f32 interpolation_alpha, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) override;

		/// <summary>Records and submits bloom, auto-exposure, tonemapping, and SMAA post-processing passes.</summary>
		void render_post_process(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) override;

		/// <summary>Records and submits final compositing passes (post-process UI canvases and debug draw overlays).</summary>
		void render_finalize(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) override;

		/// <summary>Records selection highlight draws for <paramref name="selected_entities"/> onto <paramref name="cmd"/>.</summary>
		void draw_selection(gfx_handle_t cmd, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const override;

		/// <summary>Records per-entity ID draws onto <paramref name="cmd"/> for viewport picking.</summary>
		void draw_entity_ids(gfx_handle_t cmd, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const override;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the snapshot timing metadata for the currently bound render snapshot.</summary>
		const world_renderer_snapshot_timing_t& get_render_snapshot_timing() const override
		{
			return _snapshot_slots[_consumer_slot].timing;
		}

		/// <summary>Returns the current render target dimensions in pixels.</summary>
		vec2u16_t get_size() const override
		{
			return _core_context.get_size();
		}

		/// <summary>Returns the evaluated main camera view for <paramref name="frame_index"/>.</summary>
		const world_renderer_view_t& get_render_view(u8 frame_index) const override
		{
			return _render_views[frame_index];
		}

		/// <summary>Returns the bindless SRV index of the final composited world texture for <paramref name="frame_index"/>.</summary>
		gpu_index_t get_world_texture_final(u8 frame_index) const override
		{
			return _core_context.get_world_texture_index(frame_index);
		}

		/// <summary>Returns the bindless SRV index of the G-buffer albedo texture for <paramref name="frame_index"/>.</summary>
		gpu_index_t get_world_texture_unlit(u8 frame_index) const override
		{
			return _core_context.get_gbuffer_albedo_index(frame_index);
		}

		/// <summary>Returns the backend handle of the main depth buffer for <paramref name="frame_index"/>.</summary>
		gfx_handle_t get_depth_texture(u8 frame_index) const override
		{
			return _core_context.get_depth_texture(frame_index);
		}

		/// <summary>Returns the bindless SRV index of the main depth buffer for <paramref name="frame_index"/>.</summary>
		gpu_index_t get_depth_texture_index(u8 frame_index) const override
		{
			return _core_context.get_depth_texture_index(frame_index);
		}

		/// <summary>Returns the consumer snapshot slot index currently active on the render thread.</summary>
		u8 get_render_snapshot_slot() const override
		{
			return _consumer_slot;
		}

		/// <summary>Returns the built-in shader pipeline table used by the stock renderer.</summary>
		inline const stock_world_renderer_shaders_t& get_shaders() const
		{
			return _shaders;
		}

		/// <summary>Returns the mutable core GPU context owning per-frame buffers, render targets, and sub-contexts.</summary>
		inline stock_world_renderer_core_context_t& get_core_context()
		{
			return _core_context;
		}

		/// <summary>Returns the const core GPU context owning per-frame buffers, render targets, and sub-contexts.</summary>
		inline const stock_world_renderer_core_context_t& get_core_context() const
		{
			return _core_context;
		}

		/// <summary>Returns the mutable prepare state holding culled draw batches and per-frame GPU upload metadata.</summary>
		inline stock_world_renderer_prepare_t& get_prepare()
		{
			return _prepare;
		}

		/// <summary>Returns the const prepare state holding culled draw batches and per-frame GPU upload metadata.</summary>
		inline const stock_world_renderer_prepare_t& get_prepare() const
		{
			return _prepare;
		}

		/// <summary>Returns the scene snapshot currently bound for rendering on the render thread.</summary>
		inline const stock_world_renderer_snapshot_t& get_render_snapshot() const
		{
			return _snapshot_slots[_consumer_slot];
		}

	private:
		stock_world_renderer_core_context_t _core_context						 = {};
		stock_world_renderer_prepare_t		_prepare							 = {};
		stock_world_renderer_shaders_t		_shaders							 = {};
		world_renderer_view_t				_render_views[BACK_BUFFER_COUNT]	 = {};
		stock_world_renderer_snapshot_t		_snapshot_slots[SNAPSHOT_SLOT_COUNT] = {};
		atomic_t<u8>						_snapshot_mailbox					 = {};
		mutable u32							_draw_call_count					 = 0;
		u8									_producer_slot						 = 0;
		u8									_consumer_slot						 = 0;
	};
}
