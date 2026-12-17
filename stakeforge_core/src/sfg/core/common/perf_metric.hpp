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

#include "core/common/size_definitions.hpp"

namespace sfg
{
	/// <summary>
	/// Display unit for a <see cref="perf_metric_t"/> sample.
	/// </summary>
	enum class perf_metric_unit_e : u8
	{
		microseconds,
		milliseconds,
		count,
		byte,
		megabyte,
	};

	/// <summary>
	/// Short suffix strings indexed by <see cref="perf_metric_unit_e"/>.
	/// </summary>
	inline constexpr const char* PERF_METRIC_UNIT_LABELS[] = {"us", "ms", "", "B", "MB"};

	/// <summary>
	/// Subsystem grouping for a <see cref="perf_metric_t"/> entry.
	/// </summary>
	enum class perf_metric_category_e : u8
	{
		main_thread,
		render_thread,
		gpu,
		memory,
		draw,
		other,
	};

	/// <summary>
	/// Visibility level controlling whether a metric appears in summary or detailed profiling views.
	/// </summary>
	enum class perf_metric_detail_type_e : u8
	{
		light,
		detailed,
	};

	/// <summary>
	/// GPU command queue associated with a GPU timing metric.
	/// </summary>
	enum class gpu_timing_queue_e : u8
	{
		none,
		graphics,
		compute,
		transfer,
	};

	/// <summary>
	/// Fixed-size (128-byte) performance counter or timing sample published by engine subsystems and renderers.
	/// </summary>
	struct perf_metric_t
	{
		char name[100] = {};
		i64	 value	   = 0;
		/// <summary>[Engine Internal] CPU timestamp in microseconds when this metric was last updated.</summary>
		i64						  _last_update_cpu_microseconds = 0;
		gpu_timing_queue_e		  queue							= gpu_timing_queue_e::none;
		perf_metric_unit_e		  unit							= perf_metric_unit_e::count;
		perf_metric_category_e	  category						= perf_metric_category_e::other;
		perf_metric_detail_type_e detail_type					= perf_metric_detail_type_e::light;
	};

	static_assert(sizeof(perf_metric_t) == 128);
}
