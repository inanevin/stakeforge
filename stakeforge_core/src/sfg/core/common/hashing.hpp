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

namespace sfg
{
	/// <summary>
	/// Computes a compile-time string identifier (<see cref="sid_t"/>) from a string literal.
	/// </summary>
	constexpr sid_t operator"" _hs(const char* str, size_t len) noexcept;

	// FNV-1a: Glenn Fowler, Landon Curt Noll, Kiem-Phong Vo - https://github.com/lcn2/fnv/blob/master/hash_64a.c
	// SID hashing uses a different offset basis.

	/// <summary>
	/// 64-bit FNV-1a hashing, string identifier (<see cref="sid_t"/>) generation, and 64-bit GUID utilities.
	/// Note that <see cref="hash_u64"/> and <see cref="to_sid"/> use different offset bases and produce different values for the same input.
	/// </summary>
	class SFG_API hashing_t
	{
	public:
		/// <summary>
		/// Computes a 64-bit FNV-1a hash over a raw byte buffer.
		/// </summary>
		/// <param name="ptr">Pointer to the bytes to hash. Must be valid for <paramref name="len"/> bytes.</param>
		/// <param name="len">Number of bytes to hash.</param>
		/// <returns>64-bit FNV-1a hash value.</returns>
		static inline u64 hash_u64(const void* ptr, size_t len) noexcept
		{
			return hash_u64(FNV_OFFSET, ptr, len);
		}

		/// <summary>
		/// Continues a 64-bit FNV-1a hash over a raw byte buffer starting from an existing seed.
		/// </summary>
		/// <param name="seed">Initial hash state to extend.</param>
		/// <param name="ptr">Pointer to the bytes to hash. Must be valid for <paramref name="len"/> bytes.</param>
		/// <param name="len">Number of bytes to hash.</param>
		/// <returns>Updated 64-bit FNV-1a hash value.</returns>
		static inline u64 hash_u64(u64 seed, const void* ptr, size_t len) noexcept
		{
			const u8* bytes = static_cast<const u8*>(ptr);
			for (size_t i = 0; i < len; ++i)
				seed = (seed ^ bytes[i]) * FNV_PRIME;
			return seed;
		}

		/// <summary>
		/// Computes a 64-bit FNV-1a hash of a null-terminated C string.
		/// </summary>
		/// <param name="str">Null-terminated string to hash.</param>
		/// <returns>64-bit FNV-1a hash value.</returns>
		static constexpr u64 hash_u64(const char* str) noexcept
		{
			u64 hash = FNV_OFFSET;
			for (size_t i = 0; str[i] != '\0'; ++i)
				hash = (hash ^ static_cast<u8>(str[i])) * FNV_PRIME;
			return hash;
		}

		/// <summary>
		/// Combines the raw byte representations of one or more values into an existing 64-bit FNV-1a hash seed.
		/// Hashes <c>sizeof(arg)</c> bytes per argument directly, so avoid structs containing uninitialized padding bytes.
		/// </summary>
		/// <param name="seed">Initial hash seed.</param>
		/// <param name="args">Values whose raw bytes are folded into the hash in order.</param>
		/// <returns>Combined 64-bit FNV-1a hash value.</returns>
		template <typename... Args> static inline u64 hash_u64_combine(u64 seed, const Args&... args) noexcept
		{
			((seed = hash_u64(seed, &args, sizeof(args))), ...);
			return seed;
		}

		/// <summary>
		/// Computes a compile-time string identifier (<see cref="sid_t"/>) from a string literal, excluding its null terminator.
		/// </summary>
		/// <param name="lit">Null-terminated string literal.</param>
		/// <returns>64-bit string identifier.</returns>
		template <size_t N> static consteval sid_t to_sid(const char (&lit)[N]) noexcept
		{
			static_assert(N > 0);
			return hash_sid_bytes(lit, N - 1);
		}

		/// <summary>
		/// Computes a string identifier (<see cref="sid_t"/>) from a null-terminated C string.
		/// </summary>
		/// <param name="s">Null-terminated string to hash.</param>
		/// <returns>64-bit string identifier.</returns>
		static constexpr sid_t to_sid(const char* s) noexcept
		{
			sid_t h = SID_OFFSET;
			for (size_t i = 0; s[i] != '\0'; ++i)
				h = (h ^ static_cast<u8>(s[i])) * FNV_PRIME;
			return h;
		}

		/// <summary>
		/// Computes a string identifier (<see cref="sid_t"/>) from any contiguous string-like object exposing <c>data()</c> and <c>size()</c>.
		/// </summary>
		/// <param name="s">String-like container or view to hash.</param>
		/// <returns>64-bit string identifier.</returns>
		template <class S> static constexpr auto to_sid(const S& s) noexcept -> decltype(s.data(), s.size(), sid_t{})
		{
			return hash_sid_bytes(s.data(), static_cast<size_t>(s.size()));
		}

		/// <summary>
		/// Generates a thread-safe, non-zero, non-cryptographic 64-bit random identifier.
		/// </summary>
		/// <returns>Non-zero 64-bit identifier.</returns>
		static u64 generate_guid64();

	private:
		friend constexpr sid_t operator"" _hs(const char* str, size_t len) noexcept;

		static constexpr u64 FNV_OFFSET = 14695981039346656037ull;
		static constexpr u64 FNV_PRIME	= 1099511628211ull;
		static constexpr u64 SID_OFFSET = 1469598103934665603ull;

		static constexpr sid_t hash_sid_bytes(const char* str, size_t len) noexcept
		{
			sid_t h = SID_OFFSET;
			for (size_t i = 0; i < len; ++i)
				h = (h ^ static_cast<u8>(str[i])) * FNV_PRIME;
			return h;
		}
	};

	constexpr sid_t operator"" _hs(const char* str, size_t len) noexcept
	{
		return hashing_t::hash_sid_bytes(str, len);
	}
}

/// <summary>Computes a <see cref="sfg::sid_t"/> from a string literal, C string, or string-like object.</summary>
#define TO_SID(X) ::sfg::hashing_t::to_sid((X))

/// <summary>Computes a compile-time <see cref="sfg::sid_t"/> from a string literal via the <c>_hs</c> literal suffix.</summary>
#define TO_SIDC(X) (X##_hs)
