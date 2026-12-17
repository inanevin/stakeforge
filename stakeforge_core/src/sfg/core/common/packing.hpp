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
#include "core/math/math.hpp"
#include "core/memory/memory.hpp"

namespace sfg
{
	/// <summary>
	/// Bit-packing and quantization helpers for GPU vertex, texture, and shader parameter data.
	/// </summary>
	class SFG_API packing_t
	{
	public:
		/// <summary>
		/// Packs a unit direction vector and handedness sign into a 10:10:10:2 unsigned integer.
		/// Each XYZ component in [-1, 1] is remapped to [0, 1] and quantized to 10-bit UNORM;
		/// bits 30..31 store 0 when <paramref name="sign"/> &lt; 0 or 3 otherwise.
		/// </summary>
		/// <param name="x">Direction X component in [-1, 1].</param>
		/// <param name="y">Direction Y component in [-1, 1].</param>
		/// <param name="z">Direction Z component in [-1, 1].</param>
		/// <param name="sign">Sign bit source (e.g., tangent handedness); negative packs as 0, non-negative as 3.</param>
		/// <returns>Packed 32-bit value (X in bits 0..9, Y in 10..19, Z in 20..29, sign in 30..31).</returns>
		static u32 pack_direction_10_10_10_2(f32 x, f32 y, f32 z, f32 sign);

		/// <summary>
		/// Converts an IEEE-754 32-bit float to a 16-bit half-precision float bit pattern.
		/// </summary>
		/// <param name="f">Single-precision floating-point value.</param>
		/// <returns>IEEE-754 binary16 representation stored in a <c>u16</c>.</returns>
		static inline u16 float_to_half(f32 f)
		{
			u32 x;
			SFG_MEMCPY(&x, &f, sizeof(x));
			u32 sign = (x >> 16) & 0x8000u;
			u32 mant = x & 0x007FFFFFu;
			i32 exp	 = i32((x >> 23) & 0xFF) - 127 + 15;

			if (exp <= 0)
			{
				if (exp < -10)
					return (u16)sign;
				mant |= 0x00800000u;
				u32 t = mant >> (1 - exp + 13);
				if ((mant >> (1 - exp + 12)) & 1u)
					t += 1;
				return (u16)(sign | t);
			}
			else if (exp >= 31)
			{
				if (mant == 0)
					return (u16)(sign | 0x7C00u);
				return (u16)(sign | 0x7C00u | (mant >> 13) | ((mant >> 13) == 0));
			}
			else
			{
				u32 h = (u32(exp) << 10) | (mant >> 13);
				if (mant & 0x00001000u)
					h += 1;
				return (u16)(sign | h);
			}
		}

		/// <summary>
		/// Packs two 32-bit floats as IEEE-754 half-precision floats into one 32-bit word.
		/// </summary>
		/// <param name="x">Value packed into the lower 16 bits.</param>
		/// <param name="y">Value packed into the upper 16 bits.</param>
		/// <returns>Packed 2x16-bit half-float word.</returns>
		static inline u32 pack_half2x16(f32 x, f32 y)
		{
			const u16 hx = float_to_half(x);
			const u16 hy = float_to_half(y);
			return (u32(hy) << 16) | u32(hx);
		}

		/// <summary>
		/// Quantizes a float in [0, <paramref name="range"/>] to an 8-bit unsigned normalized integer [0, 255].
		/// </summary>
		/// <param name="x">Input value (clamped after dividing by <paramref name="range"/>).</param>
		/// <param name="range">Non-zero maximum value mapped to 255.</param>
		/// <returns>8-bit UNORM value.</returns>
		static inline u8 pack_unorm8(f32 x, f32 range)
		{
			f32 u = math::clamp(x / range, 0.0f, 1.0f);
			return (u8)math::lround(u * 255.0f);
		}

		/// <summary>
		/// Quantizes a float in [-<paramref name="range"/>, <paramref name="range"/>] to an 8-bit signed normalized integer [-127, 127].
		/// </summary>
		/// <param name="x">Input value (clamped after dividing by <paramref name="range"/>).</param>
		/// <param name="range">Non-zero magnitude mapped to +/-127.</param>
		/// <returns>8-bit SNORM value.</returns>
		static inline int8_t pack_snorm8(f32 x, f32 range)
		{
			f32 s = math::clamp(x / range, -1.0f, 1.0f);
			int v = (int)math::lround(s * 127.0f);
			return (int8_t)math::clamp(v, -128, 127);
		}

		/// <summary>
		/// Packs four floats as 8-bit SNORM bytes into a 32-bit word (tx, ty scaled by <paramref name="tilingRange"/>; ox, oy by <paramref name="offsetRange"/>).
		/// </summary>
		static inline uint32_t pack4_snorm8(f32 tx, f32 ty, f32 ox, f32 oy, f32 tilingRange, f32 offsetRange)
		{
			uint32_t b0 = (u8)pack_snorm8(tx, tilingRange);
			uint32_t b1 = (u8)pack_snorm8(ty, tilingRange);
			uint32_t b2 = (u8)pack_snorm8(ox, offsetRange);
			uint32_t b3 = (u8)pack_snorm8(oy, offsetRange);
			return (b0) | (b1 << 8) | (b2 << 16) | (b3 << 24);
		}

		/// <summary>
		/// Packs four floats as 8-bit UNORM bytes into a 32-bit word (tx, ty scaled by <paramref name="tilingRange"/>; ox, oy by <paramref name="offsetRange"/>).
		/// </summary>
		static inline uint32_t pack4_unorm8(f32 tx, f32 ty, f32 ox, f32 oy, f32 tilingRange, f32 offsetRange)
		{
			uint32_t b0 = pack_unorm8(tx, tilingRange);
			uint32_t b1 = pack_unorm8(ty, tilingRange);
			uint32_t b2 = pack_unorm8(ox, offsetRange);
			uint32_t b3 = pack_unorm8(oy, offsetRange);
			return (b0) | (b1 << 8) | (b2 << 16) | (b3 << 24);
		}

		/// <summary>
		/// Packs four floats in [0, 1] as 8-bit UNORM bytes into a 32-bit word (tx in bits 0..7 through oy in bits 24..31).
		/// </summary>
		static inline uint32_t pack4_unorm8(f32 tx, f32 ty, f32 ox, f32 oy)
		{
			uint32_t b0 = pack_unorm8(tx, 1.0f);
			uint32_t b1 = pack_unorm8(ty, 1.0f);
			uint32_t b2 = pack_unorm8(ox, 1.0f);
			uint32_t b3 = pack_unorm8(oy, 1.0f);
			return (b0) | (b1 << 8) | (b2 << 16) | (b3 << 24);
		}
	};
}
