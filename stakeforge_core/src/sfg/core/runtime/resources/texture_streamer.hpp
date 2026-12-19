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

#include "core/runtime/resources/texture.hpp"
#include "core/data/atomic.hpp"
#include "core/vendor/moodycamel/concurrentqueue.h"

#include <thread>

namespace sfg
{
	class resource_file_system_t;
	class resource_manager_t;
	struct resource_entry_t;

	/// <summary>
	/// Snapshot of background texture streaming queue progress (useful for loading screens and diagnostics).
	/// </summary>
	struct texture_stream_progress_t
	{
		/// <summary>Timestamp (in microseconds) when the current batch of streaming requests started.</summary>
		i64 started_us = 0;

		u32 requested = 0;
		u32 completed = 0;
	};

	/// <summary>
	/// [Engine Internal] Decoded texture header and mip buffers produced by the streaming worker thread.
	/// </summary>
	struct texture_stream_result_t
	{
		sid_t			 hash							  = 0;
		u64				 fingerprint					  = 0;
		texture_buffer_t mips[texture_loader_t::MAX_MIPS] = {};
		texture_header_t header							  = {};
		bool			 success						  = false;
	};

	/// <summary>
	/// Background worker thread that asynchronously reads and decodes streamed texture mips for <see cref="resource_manager_t"/>.
	/// </summary>
	class SFG_API texture_streamer_t final
	{
	public:
		texture_streamer_t()									 = default;
		~texture_streamer_t()									 = default;
		texture_streamer_t(const texture_streamer_t&)			 = delete;
		texture_streamer_t& operator=(const texture_streamer_t&) = delete;

		/// <summary>[Engine Internal] Binds <paramref name="resource_file_system"/> and spawns the texture streaming worker thread.</summary>
		void init(resource_file_system_t& resource_file_system);

		/// <summary>[Engine Internal] Stops and joins the worker thread and releases any unclaimed stream results.</summary>
		void uninit();

		/// <summary>[Engine Internal] Queues <paramref name="entry"/> for asynchronous mip loading from <paramref name="payload_offset"/>.</summary>
		void enqueue(resource_entry_t& entry, size_t payload_offset);

		/// <summary>[Engine Internal] Drains completed worker results on the main thread and promotes matching textures to resident GPU storage.</summary>
		void flush_completed(resource_manager_t& resource_manager);

		/// <summary>[Engine Internal] Synchronously reads and decodes all mip levels for <paramref name="hash"/> from <paramref name="rfs"/>.</summary>
		static texture_stream_result_t load_result(sid_t hash, u64 fingerprint, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Frees CPU mip buffers owned by <paramref name="result"/>.</summary>
		static void release_result(texture_stream_result_t& result);

		/// <summary>Returns the current background streaming progress counters.</summary>
		inline texture_stream_progress_t get_progress() const
		{
			return _progress;
		}

	private:
		enum class request_type_e : u8
		{
			load,
			stop,
		};

		struct request_t
		{
			size_t		   payload_offset = 0;
			sid_t		   hash			  = 0;
			u64			   fingerprint	  = 0;
			request_type_e type			  = request_type_e::load;
		};

		void worker_loop();

	private:
		moodycamel::ConcurrentQueue<request_t>				 _pending_requests;
		moodycamel::ConcurrentQueue<texture_stream_result_t> _results;
		texture_stream_progress_t							 _progress = {};
		std::thread											 _worker_thread;
		resource_file_system_t*								 _resource_file_system = nullptr;
		atomic_t<bool>										 _work_available	   = false;
	};
}
