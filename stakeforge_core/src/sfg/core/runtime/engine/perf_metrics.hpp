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
#include "core/common/perf_metric.hpp"
#include "core/data/atomic.hpp"
#include "core/data/span.hpp"

namespace sfg
{
	inline constexpr u32 SFG_PERF_METRIC_COUNT_MAX		   = 512;
	inline constexpr u32 SFG_PERF_METRIC_ENGINE_MAIN_MAX   = 63;
	inline constexpr u32 SFG_PERF_METRIC_ENGINE_RENDER_MAX = 63;
	inline constexpr u32 SFG_PERF_METRIC_GAME_MAIN_MIN	   = 64;
	inline constexpr u32 SFG_PERF_METRIC_GAME_RENDER_MIN   = 64;
	inline constexpr u32 SFG_PERF_METRIC_GAME_MAIN_MAX	   = SFG_PERF_METRIC_COUNT_MAX - 1;
	inline constexpr u32 SFG_PERF_METRIC_GAME_RENDER_MAX   = SFG_PERF_METRIC_COUNT_MAX - 1;

	inline constexpr u32 SFG_PERF_METRIC_MAIN_THREAD_TIME		   = 0;
	inline constexpr u32 SFG_PERF_METRIC_MAIN_THREAD_FPS		   = 1;
	inline constexpr u32 SFG_PERF_METRIC_RENDER_THREAD_TIME		   = 0;
	inline constexpr u32 SFG_PERF_METRIC_RENDER_THREAD_WORK_TIME   = 1;
	inline constexpr u32 SFG_PERF_METRIC_RENDER_THREAD_FPS		   = 2;
	inline constexpr u32 SFG_PERF_METRIC_WORLD_DRAW_CALLS		   = 3;
	inline constexpr u32 SFG_PERF_METRIC_WORLD_VISIBLE_RENDERABLES = 4;
	inline constexpr u32 SFG_PERF_METRIC_WORLD_BONES			   = 5;
	inline constexpr u32 SFG_PERF_METRIC_WORLD_LIGHTS			   = 6;
	inline constexpr u32 SFG_PERF_METRIC_WORLD_PROBES			   = 7;
	inline constexpr u32 SFG_PERF_METRIC_GPU_PREPARE			   = 8;
	inline constexpr u32 SFG_PERF_METRIC_GPU_DEPTH				   = 9;
	inline constexpr u32 SFG_PERF_METRIC_GPU_GBUFFER			   = 10;
	inline constexpr u32 SFG_PERF_METRIC_GPU_CLUSTERED_LIGHTING	   = 11;
	inline constexpr u32 SFG_PERF_METRIC_GPU_LIGHTING			   = 12;
	inline constexpr u32 SFG_PERF_METRIC_GPU_FORWARD			   = 13;
	inline constexpr u32 SFG_PERF_METRIC_GPU_POST				   = 14;
	inline constexpr u32 SFG_PERF_METRIC_GPU_FINALIZE			   = 15;
	inline constexpr u32 SFG_PERF_METRIC_GPU_REFLECTION_GRAPHICS   = 16;
	inline constexpr u32 SFG_PERF_METRIC_GPU_REFLECTION_COMPUTE	   = 17;
	inline constexpr u32 SFG_PERF_METRIC_GPU_SHADOWS			   = 18;
	inline constexpr u32 SFG_PERF_METRIC_GPU_SSAO				   = 19;
	inline constexpr u32 SFG_PERF_METRIC_GPU_BLOOM				   = 20;
	inline constexpr u32 SFG_PERF_METRIC_GPU_GI					   = 21;
	inline constexpr u32 SFG_PERF_METRIC_GPU_GI_HISTORY			   = 22;
	inline constexpr u32 SFG_PERF_METRIC_GPU_GRAPHICS_TOTAL		   = 23;

	/// <summary>
	/// Lock-free performance telemetry hub collecting main-thread metrics, triple-buffered render-thread metrics, frame counters, and RAM/VRAM usage.
	/// Engine metrics occupy indices <c>0..63</c>; game plugins may publish custom metrics in <c>SFG_PERF_METRIC_GAME_MAIN_MIN..MAX</c> and <c>SFG_PERF_METRIC_GAME_RENDER_MIN..MAX</c>.
	/// </summary>
	class SFG_API perf_metrics_t final
	{
	public:
		perf_metrics_t()									   = default;
		~perf_metrics_t()									   = default;
		perf_metrics_t(const perf_metrics_t& other)			   = delete;
		perf_metrics_t& operator=(const perf_metrics_t& other) = delete;

		/// <summary>Returns the process-wide <see cref="perf_metrics_t"/> singleton instance.</summary>
		static perf_metrics_t& get();

		/// <summary>Records <paramref name="metric"/> at slot <paramref name="index"/> (<c>&lt; SFG_PERF_METRIC_COUNT_MAX</c>). Main-thread only.</summary>
		void add_metric_main(u32 index, const perf_metric_t& metric);

		/// <summary>Records <paramref name="metric"/> at slot <paramref name="index"/> (<c>&lt; SFG_PERF_METRIC_COUNT_MAX</c>). Render-thread only.</summary>
		void add_metric_render(u32 index, const perf_metric_t& metric);

		/// <summary>[Engine Internal] Snapshots render-thread metrics into the triple-buffered mailbox for main-thread consumption. Render-thread only.</summary>
		void publish_render_metrics();

		/// <summary>[Engine Internal] Swaps in the newest published render-thread metrics snapshot if available. Main-thread only.</summary>
		void acquire_render_metrics();

		/// <summary>[Engine Internal] Sets tracked process RAM usage in bytes.</summary>
		void set_ram_usage_bytes(u64 value)
		{
			_ram_usage_bytes.store(value, std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Increments tracked RAM usage by <paramref name="value"/> bytes.</summary>
		void add_ram_usage_bytes(u64 value)
		{
			_ram_usage_bytes.fetch_add(value, std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Decrements tracked RAM usage by <paramref name="value"/> bytes.</summary>
		void subtract_ram_usage_bytes(u64 value)
		{
			_ram_usage_bytes.fetch_sub(value, std::memory_order_relaxed);
		}

		/// <summary>Returns tracked RAM usage in bytes.</summary>
		u64 get_ram_usage_bytes() const
		{
			return _ram_usage_bytes.load(std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Increments tracked GPU VRAM usage by <paramref name="value"/> bytes.</summary>
		void add_vram_usage_bytes(u64 value)
		{
			_vram_usage_bytes.fetch_add(value, std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Decrements tracked GPU VRAM usage by <paramref name="value"/> bytes.</summary>
		void subtract_vram_usage_bytes(u64 value)
		{
			_vram_usage_bytes.fetch_sub(value, std::memory_order_relaxed);
		}

		/// <summary>Returns tracked GPU VRAM usage in bytes.</summary>
		u64 get_vram_usage_bytes() const
		{
			return _vram_usage_bytes.load(std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Updates the monotonic main-thread frame counter.</summary>
		void set_main_frame_count(u64 value)
		{
			_main_frame_count.store(value, std::memory_order_relaxed);
		}

		/// <summary>Returns the current main-thread frame count.</summary>
		u64 get_main_frame_count() const
		{
			return _main_frame_count.load(std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Updates the monotonic render-thread frame counter.</summary>
		void set_render_frame_count(u64 value)
		{
			_render_frame_count.store(value, std::memory_order_relaxed);
		}

		/// <summary>Returns the current render-thread frame count.</summary>
		u64 get_render_frame_count() const
		{
			return _render_frame_count.load(std::memory_order_relaxed);
		}

		/// <summary>[Engine Internal] Updates total elapsed application uptime in microseconds.</summary>
		void set_elapsed_time_microseconds(i64 value)
		{
			_elapsed_time_microseconds.store(value, std::memory_order_relaxed);
		}

		/// <summary>Returns total elapsed application uptime in microseconds.</summary>
		i64 get_elapsed_time_microseconds() const
		{
			return _elapsed_time_microseconds.load(std::memory_order_relaxed);
		}

		/// <summary>Returns a view of main-thread metrics up to the highest recorded slot. Main-thread only.</summary>
		span_t<const perf_metric_t> get_main_metrics() const
		{
			return {.data = _main_thread_metrics, .size = _max_main_metric + 1};
		}

		/// <summary>Returns a view of the most recently acquired render-thread metrics snapshot. Main-thread only (call after <see cref="acquire_render_metrics"/>).</summary>
		span_t<const perf_metric_t> get_render_metrics() const
		{
			const render_snapshot_t& snapshot = _render_snapshots[_consumer_slot];
			return {.data = snapshot.metrics, .size = snapshot.max_metric + 1};
		}

	private:
		struct alignas(64) render_snapshot_t
		{
			perf_metric_t metrics[SFG_PERF_METRIC_COUNT_MAX] = {};
			u32			  max_metric						 = 0;
		};

		alignas(64) perf_metric_t _main_thread_metrics[SFG_PERF_METRIC_COUNT_MAX] = {};
		atomic_t<u64> _ram_usage_bytes											  = 0;
		atomic_t<u64> _main_frame_count											  = 0;
		atomic_t<i64> _elapsed_time_microseconds								  = 0;
		u32			  _max_main_metric											  = 0;
		u8			  _consumer_slot											  = 1;

		alignas(64) perf_metric_t _render_thread_metrics[SFG_PERF_METRIC_COUNT_MAX] = {};
		atomic_t<u64> _vram_usage_bytes												= 0;
		atomic_t<u64> _render_frame_count											= 0;
		u32			  _max_render_metric											= 0;
		u8			  _producer_slot												= 0;

		render_snapshot_t _render_snapshots[3]	 = {};
		alignas(64) atomic_t<u8> _render_mailbox = 2;
	};
}
