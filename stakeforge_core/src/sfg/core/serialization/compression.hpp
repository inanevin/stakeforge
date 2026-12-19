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

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>
	/// LZ4 stream compression and decompression helpers for binary <see cref="ostream_t"/> / <see cref="istream_t"/> payloads.
	/// </summary>
	class SFG_API compressor_t
	{
	public:
		/// <summary>
		/// Wraps <paramref name="stream"/> with a 5-byte header (<c>u8 compressed_flag</c>, <c>u32 uncompressed_size</c>) and LZ4-compresses payloads strictly between 750 KB and 150 MB (other sizes are stored uncompressed behind the header).
		/// Streams exceeding 4 GB (<c>UINT32_MAX</c> bytes) are unsupported and log a warning while returning an empty stream.
		/// </summary>
		/// <returns>Header-prefixed output stream, or an empty stream if the stream exceeds 4 GB or LZ4 compression fails.</returns>
		static ostream_t compress(const ostream_t& stream);

		/// <summary>
		/// Reads the 5-byte compression header at <paramref name="stream"/>'s current cursor and returns the decompressed (or copied) payload.
		/// </summary>
		/// <returns>Decompressed input stream, or an empty stream if LZ4 decompression fails.</returns>
		static istream_t decompress(istream_t& stream);
	};
}
