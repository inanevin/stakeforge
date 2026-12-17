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
#include "core/data/string.hpp"
#include "core/data/unique.hpp"
#include "core/data/vector.hpp"

namespace std
{
	namespace filesystem
	{
		class path;
	}
}

namespace sfg
{

	/// <summary>
	/// Callback invoked by <see cref="simple_file_watcher_t::tick"/> when a watched path's last-modified timestamp changes.
	/// </summary>
	/// <param name="p">Watched path string originally passed to <see cref="simple_file_watcher_t::add_path"/>.</param>
	/// <param name="last_modified">New last-modified timestamp in ticks (0 if the file became unavailable).</param>
	/// <param name="id">Optional caller-supplied identifier associated with the entry.</param>
	/// <param name="user_data">Opaque pointer passed to <see cref="simple_file_watcher_t::set_callback"/>.</param>
	typedef void (*simple_file_watcher_callback)(const char* p, u64 last_modified, u16 id, void* user_data);

	/// <summary>
	/// Polling-based file modification watcher that checks last-write timestamps every N calls to <see cref="tick"/>.
	/// </summary>
	class SFG_API simple_file_watcher_t final
	{
	public:
		simple_file_watcher_t();
		~simple_file_watcher_t();
		simple_file_watcher_t(const simple_file_watcher_t&)			   = delete;
		simple_file_watcher_t& operator=(const simple_file_watcher_t&) = delete;

	private:
		struct entry_t
		{
			unique_t<std::filesystem::path> path;
			string_t						str			  = "";
			u64								last_modified = 0;
			u16								id			  = 0;

			entry_t(unique_t<std::filesystem::path> p, const char* s, u64 lm, u16 i);
			~entry_t();
		};

	public:
		/// <summary>
		/// Begins watching <paramref name="path"/> if it currently exists on disk. Logs an error and ignores non-existent paths.
		/// </summary>
		/// <param name="path">Path to an existing file to watch.</param>
		/// <param name="optional_id">Optional identifier forwarded to the change callback.</param>
		void add_path(const char* path, u16 optional_id = 0);

		/// <summary>
		/// Stops watching the first registered entry whose path matches <paramref name="path"/> exactly.
		/// </summary>
		void remove_path(const char* path);

		/// <summary>
		/// Removes all watched paths and resets the tick counter.
		/// </summary>
		void clear();

		/// <summary>
		/// Advances the internal poll counter and inspects all watched paths once the counter exceeds the configured tick interval.
		/// </summary>
		void tick();

		/// <summary>
		/// Sets the number of <see cref="tick"/> calls skipped between filesystem polls (default is 1, polling every 2nd tick).
		/// </summary>
		inline void set_tick_interval(u16 interval)
		{
			_tick_interval = interval;
		}

		/// <summary>
		/// Sets the callback and user-data pointer invoked when a watched file's modification timestamp changes.
		/// </summary>
		inline void set_callback(simple_file_watcher_callback cb, void* user_data)
		{
			_callback	 = cb;
			_callback_ud = user_data;
		}

		/// <summary>
		/// Pre-allocates storage for at least <paramref name="count"/> watched paths.
		/// </summary>
		inline void reserve(int count)
		{
			_paths.reserve(count);
		}

	private:
		void watch();

	private:
		simple_file_watcher_callback _callback	  = nullptr;
		void*						 _callback_ud = nullptr;
		vector_t<unique_t<entry_t>>	 _paths;
		u16							 _tick_interval = 1;
		u16							 _ticks			= 0;
	};

}
