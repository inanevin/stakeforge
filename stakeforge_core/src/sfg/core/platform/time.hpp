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

#ifdef SFG_PLATFORM_OSX
#include <mach/mach_time.h>
#endif

namespace sfg
{
	/// <summary>
	/// High-resolution monotonic CPU clock and thread-sleep utilities.
	/// Requires <see cref="init"/> to have been called by the engine runtime before querying timestamps or deltas.
	/// </summary>
	class SFG_API time_t final
	{
	public:
		time_t() = delete;

		/// <summary>[Engine Internal] Initializes high-resolution timer frequency and OS timer resolution (1 ms on Windows). Managed by the engine runtime.</summary>
		static void init();

		/// <summary>[Engine Internal] Restores OS timer resolution set by <see cref="init"/>. Managed by the engine runtime.</summary>
		static void uninit();

		/// <summary>Returns the current monotonic high-resolution clock timestamp in microseconds.</summary>
		static i64 get_cpu_microseconds();

		/// <summary>Returns the raw monotonic platform performance counter value (convert spans via <see cref="get_delta_seconds"/> or <see cref="get_delta_microseconds"/>).</summary>
		static i64 get_cpu_cycles();

		/// <summary>Returns the current monotonic high-resolution clock timestamp in seconds.</summary>
		static double get_cpu_seconds();

		/// <summary>Computes the elapsed time in seconds between two raw cycle counts returned by <see cref="get_cpu_cycles"/>.</summary>
		static double get_delta_seconds(i64 from_cycles, i64 to_cycles);

		/// <summary>Computes the elapsed time in microseconds between two raw cycle counts returned by <see cref="get_cpu_cycles"/>.</summary>
		static i64 get_delta_microseconds(i64 from_cycles, i64 to_cycles);

		/// <summary>
		/// Blocks the calling thread for <paramref name="microseconds"/> using OS sleep for coarse intervals (&gt;2 ms) followed by a spin-yield loop for precision.
		/// Returns immediately if <paramref name="microseconds"/> &lt; 0.
		/// </summary>
		static void throttle(i64 microseconds);

		/// <summary>
		/// Sleeps the calling thread for <paramref name="milliseconds"/>, or hints a processor pause/yield when <c>0</c>.
		/// </summary>
		static void go_to_sleep(u32 milliseconds);

		/// <summary>Emits a CPU pause/yield hint for spin-wait loops.</summary>
		static void yield_thread();

		/// <summary>Converts a duration in microseconds to milliseconds.</summary>
		static inline double micro_to_ms(i64 microseconds)
		{
			return static_cast<double>(microseconds) * 0.001;
		}

		/// <summary>Converts a duration in microseconds to seconds.</summary>
		static inline double micro_to_s(i64 microseconds)
		{
			return static_cast<double>(microseconds) * 0.000001;
		}

	private:
#ifdef SFG_PLATFORM_OSX
		static mach_timebase_info_data_t s_timebaseInfo;
#endif

#ifdef SFG_PLATFORM_WINDOWS
		static i64 s_frequency;
#endif
	};

} // namespace sfg
