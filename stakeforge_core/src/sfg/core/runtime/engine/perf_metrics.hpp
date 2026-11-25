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
#define SFG_PERF_METRIC_COUNT_MAX		  512
#define SFG_PERF_METRIC_ENGINE_MAIN_MAX	  63
#define SFG_PERF_METRIC_ENGINE_RENDER_MAX 63
#define SFG_PERF_METRIC_GAME_MAIN_MIN	  64
#define SFG_PERF_METRIC_GAME_RENDER_MIN	  64
#define SFG_PERF_METRIC_GAME_MAIN_MAX	  (SFG_PERF_METRIC_COUNT_MAX - 1)
#define SFG_PERF_METRIC_GAME_RENDER_MAX	  (SFG_PERF_METRIC_COUNT_MAX - 1)

#define SFG_PERF_METRIC_MAIN_THREAD_TIME		  0
#define SFG_PERF_METRIC_MAIN_THREAD_FPS			  1
#define SFG_PERF_METRIC_RENDER_THREAD_TIME		  0
#define SFG_PERF_METRIC_RENDER_THREAD_WORK_TIME	  1
#define SFG_PERF_METRIC_RENDER_THREAD_FPS		  2
#define SFG_PERF_METRIC_WORLD_DRAW_CALLS		  3
#define SFG_PERF_METRIC_WORLD_VISIBLE_RENDERABLES 4
#define SFG_PERF_METRIC_WORLD_BONES				  5
#define SFG_PERF_METRIC_WORLD_LIGHTS			  6
#define SFG_PERF_METRIC_WORLD_PROBES			  7
#define SFG_PERF_METRIC_GPU_PREPARE				  8
#define SFG_PERF_METRIC_GPU_DEPTH				  9
#define SFG_PERF_METRIC_GPU_GBUFFER				  10
#define SFG_PERF_METRIC_GPU_CLUSTERED_LIGHTING	  11
#define SFG_PERF_METRIC_GPU_LIGHTING			  12
#define SFG_PERF_METRIC_GPU_FORWARD				  13
#define SFG_PERF_METRIC_GPU_POST				  14
#define SFG_PERF_METRIC_GPU_FINALIZE			  15
#define SFG_PERF_METRIC_GPU_REFLECTION_GRAPHICS	  16
#define SFG_PERF_METRIC_GPU_REFLECTION_COMPUTE	  17
#define SFG_PERF_METRIC_GPU_SHADOWS				  18
#define SFG_PERF_METRIC_GPU_SSAO				  19
#define SFG_PERF_METRIC_GPU_BLOOM				  20
#define SFG_PERF_METRIC_GPU_GI					  21
#define SFG_PERF_METRIC_GPU_GI_HISTORY			  22
#define SFG_PERF_METRIC_GPU_GRAPHICS_TOTAL		  23

	class SFG_API perf_metrics_t final
	{
	public:
		perf_metrics_t()									   = default;
		~perf_metrics_t()									   = default;
		perf_metrics_t(const perf_metrics_t& other)			   = delete;
		perf_metrics_t& operator=(const perf_metrics_t& other) = delete;

		static perf_metrics_t& get();
		void				   add_metric_main(u32 index, const perf_metric_t& metric);
		void				   add_metric_render(u32 index, const perf_metric_t& metric);
		void				   publish_render_metrics();
		void				   acquire_render_metrics();

		void set_ram_usage_bytes(u64 value)
		{
			_ram_usage_bytes.store(value, std::memory_order_relaxed);
		}

		void add_ram_usage_bytes(u64 value)
		{
			_ram_usage_bytes.fetch_add(value, std::memory_order_relaxed);
		}

		void subtract_ram_usage_bytes(u64 value)
		{
			_ram_usage_bytes.fetch_sub(value, std::memory_order_relaxed);
		}

		u64 get_ram_usage_bytes() const
		{
			return _ram_usage_bytes.load(std::memory_order_relaxed);
		}

		void set_vram_usage_bytes(u64 value)
		{
			_vram_usage_bytes.store(value, std::memory_order_relaxed);
		}

		void add_vram_usage_bytes(u64 value)
		{
			_vram_usage_bytes.fetch_add(value, std::memory_order_relaxed);
		}

		void subtract_vram_usage_bytes(u64 value)
		{
			_vram_usage_bytes.fetch_sub(value, std::memory_order_relaxed);
		}

		u64 get_vram_usage_bytes() const
		{
			return _vram_usage_bytes.load(std::memory_order_relaxed);
		}

		void set_main_frame_count(u64 value)
		{
			_main_frame_count.store(value, std::memory_order_relaxed);
		}

		u64 get_main_frame_count() const
		{
			return _main_frame_count.load(std::memory_order_relaxed);
		}

		void set_render_frame_count(u64 value)
		{
			_render_frame_count.store(value, std::memory_order_relaxed);
		}

		u64 get_render_frame_count() const
		{
			return _render_frame_count.load(std::memory_order_relaxed);
		}

		void set_elapsed_time_microseconds(i64 value)
		{
			_elapsed_time_microseconds.store(value, std::memory_order_relaxed);
		}

		i64 get_elapsed_time_microseconds() const
		{
			return _elapsed_time_microseconds.load(std::memory_order_relaxed);
		}

		span_t<const perf_metric_t> get_main_metrics() const
		{
			return {.data = _main_thread_metrics, .size = _max_main_metric + 1};
		}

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
