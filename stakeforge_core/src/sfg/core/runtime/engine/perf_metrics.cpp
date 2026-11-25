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

#include "perf_metrics.hpp"
#include "engine_threads.hpp"
#include "core/io/assert.hpp"
#include "core/math/math.hpp"
#include "core/memory/memory.hpp"
#include "core/platform/time.hpp"

namespace sfg
{
#define PERF_METRIC_SNAPSHOT_FRESH_FLAG 0x80
#define PERF_METRIC_SNAPSHOT_SLOT_MASK	0x03

	perf_metrics_t& perf_metrics_t::get()
	{
		static perf_metrics_t instance{};
		return instance;
	}

	void perf_metrics_t::add_metric_main(u32 index, const perf_metric_t& metric)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		SFG_ASSERT(index < SFG_PERF_METRIC_COUNT_MAX);
		_main_thread_metrics[index]								  = metric;
		_main_thread_metrics[index]._last_update_cpu_microseconds = time_t::get_cpu_microseconds();
		_max_main_metric										  = math::max(_max_main_metric, index);
	}

	void perf_metrics_t::add_metric_render(u32 index, const perf_metric_t& metric)
	{
		SFG_ASSERT(SFG_IS_RENDER_THREAD());
		SFG_ASSERT(index < SFG_PERF_METRIC_COUNT_MAX);
		_render_thread_metrics[index]								= metric;
		_render_thread_metrics[index]._last_update_cpu_microseconds = time_t::get_cpu_microseconds();
		_max_render_metric											= math::max(_max_render_metric, index);
	}

	void perf_metrics_t::publish_render_metrics()
	{
		SFG_ASSERT(SFG_IS_RENDER_THREAD());
		render_snapshot_t& snapshot = _render_snapshots[_producer_slot];
		SFG_MEMCPY(snapshot.metrics, _render_thread_metrics, (_max_render_metric + 1) * sizeof(perf_metric_t));
		snapshot.max_metric = _max_render_metric;
		const u8 previous	= _render_mailbox.exchange(_producer_slot | PERF_METRIC_SNAPSHOT_FRESH_FLAG, std::memory_order_acq_rel);
		_producer_slot		= previous & PERF_METRIC_SNAPSHOT_SLOT_MASK;
	}

	void perf_metrics_t::acquire_render_metrics()
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		u8 current = _render_mailbox.load(std::memory_order_acquire);

		while (current & PERF_METRIC_SNAPSHOT_FRESH_FLAG)
		{
			if (_render_mailbox.compare_exchange_weak(current, _consumer_slot, std::memory_order_acq_rel, std::memory_order_acquire))
			{
				_consumer_slot = current & PERF_METRIC_SNAPSHOT_SLOT_MASK;
				break;
			}
		}
	}
}
