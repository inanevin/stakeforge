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

#include "editor/editor_exports.hpp"

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/atomic.hpp>
#include <sfg/core/data/mutex.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>

#include <condition_variable>
#include <thread>

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Embedded local Named Pipe JSON-RPC server hosted by the running editor for the Stakeforge MCP bridge.
	/// Accepts length-prefixed JSON requests on a background I/O thread and executes them safely on the main editor thread during <see cref="tick"/>.
	/// </summary>
	class SFG_EDITOR_API editor_mcp_server_t final
	{
	public:
		editor_mcp_server_t()									   = default;
		~editor_mcp_server_t()									   = default;
		editor_mcp_server_t(const editor_mcp_server_t&)			   = delete;
		editor_mcp_server_t& operator=(const editor_mcp_server_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Starts the Named Pipe listener and writes the project discovery file under <c>Intermediate/editor_mcp.json</c>.</summary>
		bool init();

		/// <summary>[Engine Internal] Stops the Named Pipe listener, joins the background I/O thread, and removes the project discovery file.</summary>
		void uninit();

		/// <summary>[Engine Internal] Dispatches pending MCP requests and advances in-flight async operations on the main editor thread.</summary>
		void tick();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline bool is_running() const
		{
			return _running.load(std::memory_order_acquire);
		}

		inline const string_t& get_pipe_name() const
		{
			return _pipe_name;
		}

		inline const string_t& get_discovery_path() const
		{
			return _discovery_path;
		}

		inline u64 get_request_count() const
		{
			return _request_count.load(std::memory_order_acquire);
		}

		inline i64 get_last_request_us() const
		{
			return _last_request_us.load(std::memory_order_acquire);
		}

	private:
		enum class async_operation_e : u8
		{
			none,
			plugin_compile,
			plugin_reload,
			asset_import,
			project_cook,
		};

		struct pending_request_t
		{
			string_t request_json  = {};
			string_t response_json = {};
			bool	 active		   = false;
			bool	 completed	   = false;
		};

		void server_thread_main();
		bool handle_pipe_client(void* pipe_handle);
		bool read_frame(void* pipe_handle, string_t& out_payload);
		bool write_frame(void* pipe_handle, const string_t& payload);
		bool wait_overlapped(void* pipe_handle, void* overlapped_ptr, u32& out_bytes);
		bool write_discovery_file();
		void remove_discovery_file();
		void dispatch_request(const string_t& request_json);
		void complete_request(const string_t& response_json);
		void poll_async_operation();

	private:
		std::thread				_thread				 = {};
		std::condition_variable _reply_cv			 = {};
		mutex_t					_mutex				 = {};
		pending_request_t		_pending			 = {};
		string_t				_pipe_name			 = {};
		string_t				_discovery_path		 = {};
		string_t				_token				 = {};
		vector_t<sid_t>			_import_before_guids = {};
		void*					_stop_event			 = nullptr;
		atomic_t<u64>			_request_count		 = 0;
		atomic_t<i64>			_last_request_us	 = 0;
		i64						_async_deadline_us	 = 0;
		atomic_t<bool>			_running			 = false;
		atomic_t<bool>			_stopping			 = false;
		async_operation_e		_async_operation	 = async_operation_e::none;
		bool					_async_seen_busy	 = false;
	};
}
