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

#include "core/common/type_id.hpp"

#include "core/common/size_definitions.hpp"

namespace sfg
{
	/// <summary>Pixel, depth-stencil, vertex attribute, and block-compressed texture formats supported by the graphics backend.</summary>
	enum class format_e : u8
	{
		undefined = 0,

		// 8 bit
		r8_sint,
		r8_uint,
		r8_unorm,
		r8_snorm,

		r8g8_sint,
		r8g8_uint,
		r8g8_unorm,
		r8g8_snorm,

		r8g8b8a8_sint,
		r8g8b8a8_uint,
		r8g8b8a8_unorm,
		r8g8b8a8_snorm,
		r8g8b8a8_srgb,

		b8g8r8a8_unorm,
		b8g8r8a8_srgb,

		// 16 bit
		r16_sint,
		r16_uint,
		r16_unorm,
		r16_snorm,
		r16_sfloat,

		r16g16_sint,
		r16g16_uint,
		r16g16_unorm,
		r16g16_snorm,
		r16g16_sfloat,

		r16g16b16a16_sint,
		r16g16b16a16_uint,
		r16g16b16a16_unorm,
		r16g16b16a16_snorm,
		r16g16b16a16_sfloat,

		// 32 bit
		r32_sint,
		r32_uint,
		r32_sfloat,

		r32g32_sint,
		r32g32_uint,
		r32g32_sfloat,

		r32g32b32_sfloat,
		r32g32b32_sint,
		r32g32b32_uint,

		r32g32b32a32_sint,
		r32g32b32a32_uint,
		r32g32b32a32_sfloat,

		// depth-stencil
		d32_sfloat,
		d24_unorm_s8_uint,
		d16_unorm,

		// misc
		r11g11b10_sfloat,
		r10g10b10a2_int,
		r10g10b10a2_unorm,
		bc3_block_srgb,
		bc3_block_unorm,
		bc7_block_srgb,
		bc7_block_unorm,
		bc6h_block_ufloat,
		format_max,
	};

	/// <summary>
	/// Returns bytes per pixel for common uncompressed texture formats.
	/// Asserts and returns 0 for block-compressed or unhandled formats.
	/// </summary>
	SFG_API u8 format_get_bpp(format_e fmt);

	/// <summary>
	/// Returns the color channel count (1–4) for supported texture formats.
	/// Asserts and returns 0 for unhandled formats.
	/// </summary>
	SFG_API u8 format_get_channels(format_e fmt);

	/// <summary>Returns true if <paramref name="fmt"/> is a 4x4 BC block-compressed format (BC3, BC6H, or BC7).</summary>
	SFG_API bool format_is_block_compressed(format_e fmt);

	/// <summary>Returns true if <paramref name="fmt"/> is stored in linear space (false for sRGB formats).</summary>
	SFG_API bool format_is_linear(format_e fmt);

	/// <summary>Returns the tight byte stride of a single pixel row (or 16-byte 4x4 block row for BC formats) for the given <paramref name="width"/>.</summary>
	SFG_API u32 format_get_row_pitch(format_e fmt, u16 width);

	/// <summary>Returns the number of pixel rows (or ceil(height / 4) block rows for BC formats) for the given <paramref name="height"/>.</summary>
	SFG_API u32 format_get_row_count(format_e fmt, u16 height);

	/// <summary>Returns the tightly packed byte size of a 2D image with dimensions <paramref name="width"/> x <paramref name="height"/>.</summary>
	SFG_API u32 format_get_data_size(format_e fmt, u16 width, u16 height);

	SFG_DEFINE_TYPE_ID(format_e);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="format_e"/>.</summary>
	struct format_reflection_t
	{
		format_reflection_t();
	};

}
