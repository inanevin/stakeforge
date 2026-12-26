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
#include "core/data/string_view.hpp"
#include "core/data/span.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>
	/// Target path and byte view pair passed to <see cref="serializer_t::write_files_transactional"/>.
	/// </summary>
	struct serialized_file_t
	{
		string_view_t contents = {};
		const char*	  path	   = nullptr;
	};

	/// <summary>
	/// File-level binary and text serialization helpers supporting atomic saves, transactional multi-file writes, sliced reads, and LZ4-compressed streams.
	/// </summary>
	class SFG_API serializer_t final
	{
	public:
		serializer_t() = delete;

		/// <summary>
		/// Writes raw bytes <paramref name="file_input"/> directly to <paramref name="target_path"/>, overwriting any existing file.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> on open or write failure.</returns>
		static bool write_to_file(const char* target_path, string_view_t file_input);

		/// <summary>
		/// Writes <paramref name="contents"/> to a unique sibling temporary file and atomically replaces <paramref name="path"/>.
		/// </summary>
		/// <returns>False if writing or replacing the file fails.</returns>
		static bool write_to_file_atomic(const char* path, string_view_t contents);

		/// <summary>
		/// Stages all entries in <paramref name="files"/> to temporary files, backs up existing targets, and replaces them atomically; rolls back already-committed files if any step fails.
		/// </summary>
		/// <returns><c>true</c> if all files were committed; <c>false</c> if any stage or commit step failed.</returns>
		static bool write_files_transactional(span_t<const serialized_file_t> files);

		/// <summary>
		/// Saves <paramref name="stream"/> to <paramref name="path"/> (deleting any existing file first).
		/// Prefer <see cref="save_to_file_atomic"/> when partial writes on crash would corrupt persistent data.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> on I/O failure.</returns>
		static bool save_to_file(const char* path, const ostream_t& stream);

		/// <summary>
		/// Writes <paramref name="stream"/> to a unique sibling temporary file and atomically replaces <paramref name="path"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> on write or replace failure.</returns>
		static bool save_to_file_atomic(const char* path, const ostream_t& stream);

		/// <summary>
		/// Compresses <paramref name="stream"/> via <see cref="compressor_t::compress"/> and writes it to <paramref name="path"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if compression or writing fails.</returns>
		static bool save_to_file_compressed(const char* path, const ostream_t& stream);

		/// <summary>
		/// Loads the entire binary contents of <paramref name="path"/> into a newly owned <see cref="istream_t"/>.
		/// </summary>
		/// <returns>Populated stream, or an empty stream if the file does not exist or reading fails.</returns>
		static istream_t load_from_file(const char* path);

		/// <summary>
		/// Loads <paramref name="size"/> bytes starting at byte <paramref name="offset"/> from <paramref name="path"/>.
		/// </summary>
		/// <returns>Populated stream, or an empty stream if the file is missing, the slice is out of bounds, <paramref name="size"/> is 0, or reading fails.</returns>
		static istream_t load_from_file_slice(const char* path, u64 offset, u64 size);

		/// <summary>
		/// Loads <paramref name="path"/> and decompresses it via <see cref="compressor_t::decompress"/>.
		/// </summary>
		/// <returns>Decompressed stream, or an empty stream on read or decompression failure.</returns>
		static istream_t load_from_file_compressed(const char* path);
	};

}
