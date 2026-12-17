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

#include "core/data/string.hpp"
#include "core/data/span.hpp"
#include "core/common/size_definitions.hpp"
#include "core/serialization/endianness.hpp"
#include "core/memory/memory.hpp"
#include "core/io/assert.hpp"
#include <type_traits>

namespace sfg
{
	/// <summary>
	/// Move-only growable binary output stream backed by a heap-allocated <c>u8[]</c> buffer.
	/// Automatically grows on writes and frees its storage on destruction.
	/// </summary>
	class SFG_API ostream_t
	{
	public:
		ostream_t() = default;
		~ostream_t()
		{
			destroy();
		}

		ostream_t(const ostream_t&)			   = delete;
		ostream_t& operator=(const ostream_t&) = delete;

		ostream_t(ostream_t&& other) noexcept
		{
			move_from(other);
		}

		ostream_t& operator=(ostream_t&& other) noexcept
		{
			if (this == &other)
				return *this;

			destroy();
			move_from(other);
			return *this;
		}

		/// <summary>Allocates a fresh backing buffer with initial capacity <paramref name="size"/> bytes (clamped up to at least 1 byte), discarding any previous contents.</summary>
		void create(size_t size);

		/// <summary>Frees the backing buffer and resets written size and capacity to 0.</summary>
		void destroy();

		/// <summary>Writes all <see cref="get_size"/> currently buffered bytes to <paramref name="stream"/>.</summary>
		void write_to_ofstream(std::ofstream& stream);

		/// <summary>Appends <paramref name="size"/> bytes from <paramref name="ptr"/>, reversing byte order on big-endian hosts.</summary>
		void write_raw_endian_safe(const u8* ptr, size_t size);

		/// <summary>Appends <paramref name="size"/> raw bytes from <paramref name="ptr"/> without endianness swapping.</summary>
		void write_raw(const u8* ptr, size_t size);

		/// <summary>Appends <c>sizeof(T)</c> raw bytes of trivially copyable <paramref name="t"/> without endianness swapping.</summary>
		template <typename T> std::enable_if_t<std::is_trivially_copyable_v<T>, void> write(const T& t)
		{
			if (_data == nullptr)
				create(sizeof(T));

			const u8* ptr  = reinterpret_cast<const u8*>(&t);
			size_t	  size = sizeof(T);

			check_grow(size);
			SFG_MEMCPY(&_data[_current_size], ptr, size);
			_current_size += size;
		}

		inline size_t get_size() const
		{
			return _current_size;
		}

		inline u8* get_raw() const
		{
			return _data;
		}

		/// <summary>Sets the current written byte length to <paramref name="size"/> (must be &lt;= allocated capacity) without reallocating.</summary>
		inline void shrink(size_t size)
		{
			SFG_ASSERT(size <= _total_size);
			_current_size = size;
		}

		/// <summary>Fills <paramref name="sz"/> bytes starting at byte offset <paramref name="pad"/> with <paramref name="val"/> inside the allocated buffer.</summary>
		inline void set(size_t pad, size_t sz, u8 val)
		{
			SFG_ASSERT(pad <= _total_size && sz <= _total_size - pad);
			SFG_MEMSET(_data + pad, val, sz);
		}

		/// <summary>
		/// Detaches and transfers ownership of the backing buffer to the caller, resetting this stream to empty.
		/// Caller must free <c>data</c> with <c>delete[]</c>. Note: the returned <c>size</c> is the total allocated capacity, not <see cref="get_size"/>.
		/// </summary>
		inline span_t<u8> evict()
		{
			span_t<u8> sp = {_data, _total_size};
			_data		  = nullptr;
			_current_size = _total_size = 0;
			return sp;
		}

	private:
		void check_grow(size_t sz);
		void move_from(ostream_t& other) noexcept;

	private:
		u8*	   _data		 = nullptr;
		size_t _current_size = 0;
		size_t _total_size	 = 0;
	};

	/// <summary>Writes a little-endian arithmetic value to <paramref name="stream"/>.</summary>
	template <typename T> std::enable_if_t<std::is_arithmetic_v<std::remove_reference_t<T>>, ostream_t&> operator<<(ostream_t& stream, T&& val)
	{
		using U = std::remove_cv_t<std::remove_reference_t<T>>;
		U copy	= static_cast<U>(val);
		if (endianness::should_swap())
			endianness::swap_endian(copy);
		stream.write(copy);
		return stream;
	}

	/// <summary>Writes a <c>u32</c>-length-prefixed string to <paramref name="stream"/>.</summary>
	inline ostream_t& operator<<(ostream_t& stream, const string_t& val)
	{
		const u32 sz = static_cast<u32>(val.size());
		stream << sz;
		stream.write_raw(reinterpret_cast<const u8*>(val.data()), val.size());
		return stream;
	}

	/// <summary>Writes an enum value truncated to 1 byte (<c>u8</c>) to <paramref name="stream"/>.</summary>
	template <typename T> std::enable_if_t<std::is_enum_v<std::remove_reference_t<T>>, ostream_t&> operator<<(ostream_t& stream, T&& val)
	{
		const u8 u = static_cast<u8>(val);
		stream << u;
		return stream;
	}

	// classes with serialize()
	template <typename T> auto operator<<(ostream_t& stream, T&& val) -> decltype(val.serialize(stream), stream)
	{
		val.serialize(stream);
		return stream;
	}

}
