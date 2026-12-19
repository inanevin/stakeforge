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
#include "core/data/hash_map.hpp"
#include "core/data/string.hpp"

namespace sfg
{
	class ostream_t;

	/// <summary>
	/// Reference origin for seeking within a <see cref="resource_stream_t"/>.
	/// </summary>
	enum class resource_seek_origin_e : u8
	{
		start,
		current,
		end,
	};

	/// <summary>
	/// Byte range locating a packed resource inside a binary filepack archive.
	/// </summary>
	struct resource_map_info_t
	{
		size_t offset = 0;
		size_t size	  = 0;
	};

	/// <summary>
	/// Bounded read-only binary stream over a file or sub-range within a resource pack.
	/// </summary>
	class SFG_API resource_stream_t final
	{
	public:
		resource_stream_t() = default;
		~resource_stream_t();
		resource_stream_t(const resource_stream_t&)			   = delete;
		resource_stream_t& operator=(const resource_stream_t&) = delete;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Opens the file at <paramref name="path"/> bounded to <paramref name="size"/> bytes starting at <paramref name="offset"/> (or to end-of-file when <paramref name="size"/> is <c>0</c>).</summary>
		bool open(const char* path, u64 offset = 0, u64 size = 0);

		/// <summary>Closes the underlying OS file handle and resets cursor state.</summary>
		void close();

		/// <summary>Reads up to <paramref name="size"/> bytes into <paramref name="destination"/>, writing the actual byte count to <paramref name="out_read"/>.</summary>
		bool read(void* destination, size_t size, size_t& out_read);

		/// <summary>Reads exactly <paramref name="size"/> bytes into <paramref name="destination"/>, failing if fewer bytes remain.</summary>
		bool read_exact(void* destination, size_t size);

		/// <summary>Moves the read cursor relative to <paramref name="origin"/> within the stream's bounded range.</summary>
		bool seek(i64 offset, resource_seek_origin_e origin);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the current read position in bytes relative to the start of the bounded range.</summary>
		inline u64 get_cursor() const
		{
			return _cursor;
		}

		/// <summary>Returns the total readable size of the bounded stream in bytes.</summary>
		inline u64 get_size() const
		{
			return _size;
		}

		/// <summary>Returns <c>true</c> if a file handle is currently open.</summary>
		inline bool is_open() const
		{
			return _stream != nullptr;
		}

	private:
		friend class resource_file_system_t;

		void* _stream	   = nullptr;
		u64	  _base_offset = 0;
		u64	  _size		   = 0;
		u64	  _cursor	   = 0;
	};

	/// <summary>
	/// Abstraction layer resolving hashed resource IDs to cooked binary files on disk (directory mode) or packed byte ranges (filepack mode).
	/// </summary>
	class SFG_API resource_file_system_t final
	{
	public:
		resource_file_system_t()										 = default;
		~resource_file_system_t()										 = default;
		resource_file_system_t(const resource_file_system_t&)			 = delete;
		resource_file_system_t& operator=(const resource_file_system_t&) = delete;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Configures lookup from loose cooked cache directories (<paramref name="directory_path"/> with fallback to <paramref name="engine_cache"/>).</summary>
		void set_mode_directory(const char* directory_path, const char* engine_cache);

		/// <summary>[Engine Internal] Configures lookup from a single packaged archive at <paramref name="path_to_file_pack"/> indexed by <paramref name="resource_map"/>.</summary>
		void set_mode_filepack(const char* path_to_file_pack, const hash_map_t<u64, resource_map_info_t>& resource_map);

		/// <summary>Reads a byte range (<paramref name="size"/> bytes from <paramref name="offset"/>, or remaining bytes if <paramref name="size"/> is <c>0</c>) of resource <paramref name="hash"/> into <paramref name="out"/>.</summary>
		bool read_resource(u64 hash, size_t offset, size_t size, ostream_t& out);

		/// <summary>Opens a bounded <see cref="resource_stream_t"/> over resource <paramref name="hash"/> starting at <paramref name="offset"/>.</summary>
		bool open_resource_stream(u64 hash, size_t offset, size_t size, resource_stream_t& out) const;

	private:
		enum class mode_e : u8
		{
			none,
			directory,
			filepack,
		};

		bool read_file_range(const char* path, size_t offset, size_t size, ostream_t& out);
		bool resolve_resource_range(u64 hash, size_t offset, size_t size, string_t& out_path, u64& out_offset, u64& out_size) const;

	private:
		hash_map_t<u64, resource_map_info_t> _resource_map;
		string_t							 _directory_path;
		string_t							 _engine_cache;
		string_t							 _file_pack_path;
		mode_e								 _mode = mode_e::none;
	};
}
