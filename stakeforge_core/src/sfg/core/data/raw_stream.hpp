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

#include "core/data/span.hpp"
#include "core/common/size_definitions.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>
	/// Owning, move-only heap byte buffer (<c>u8[]</c>) that can be serialized to/from <see cref="ostream_t"/> and <see cref="istream_t"/> with a 32-bit length prefix.
	/// Automatically frees its storage on destruction.
	/// </summary>
	class SFG_API raw_stream_t
	{
	public:
		raw_stream_t() : _data({}) {};
		~raw_stream_t()
		{
			destroy();
		}

		raw_stream_t(const raw_stream_t& other)			   = delete;
		raw_stream_t& operator=(const raw_stream_t& other) = delete;

		raw_stream_t(raw_stream_t&& other) noexcept
		{
			move_from(other);
		}

		raw_stream_t& operator=(raw_stream_t&& other) noexcept
		{
			if (this == &other)
				return *this;

			destroy();
			move_from(other);
			return *this;
		}

		/// <summary>Replaces any existing buffer with a copy of the bytes currently written to <paramref name="stream"/>.</summary>
		void create(ostream_t& stream);

		/// <summary>Replaces any existing buffer with a copy of <paramref name="size"/> bytes from <paramref name="data"/>.</summary>
		void create(u8* data, size_t size);

		/// <summary>Frees the owned byte buffer and resets size to 0. Safe to call when empty.</summary>
		void destroy();

		/// <summary>Writes a <c>u32</c> byte-length prefix followed by the raw buffer bytes to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Reads a <c>u32</c> byte-length prefix and raw bytes from <paramref name="stream"/>, replacing any existing contents.</summary>
		void deserialize(istream_t& stream);

		inline span_t<u8> get_span()
		{
			return _data;
		}

		inline u8* get_raw() const
		{
			return _data.data;
		}

		inline size_t get_size() const
		{
			return _data.size;
		}

		bool is_empty() const
		{
			return _data.size == 0;
		}

	private:
		void move_from(raw_stream_t& other) noexcept
		{
			_data		= other._data;
			other._data = {};
		}

	private:
		span_t<u8> _data;
	};

}
