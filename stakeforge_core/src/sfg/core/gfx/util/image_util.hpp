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
#include "core/data/span.hpp"
#include "core/data/vector.hpp"

namespace sfg
{
	struct vec2u16_t;
	struct vec3f_t;
	struct texture_buffer_t;
	class ostream_t;

	/// <summary>CPU-side image loading, PNG encoding, resizing, mipmap generation, cubemap filtering, and BC6H/BC7 block compression helpers.</summary>
	class SFG_API image_util_t
	{
	public:
		/// <summary>Resampling filter kernel used when generating 2D mipmap chains.</summary>
		enum class mip_gen_filter_e : u8
		{
			def = 0,
			box,
			triangle,
			cubic_spline,
			catmullrom,
			mitchell,
		};

		/// <summary>
		/// Loads an 8-bit-per-channel image from <paramref name="file"/>, forcing the output channel count to <paramref name="force_channels"/> (0 keeps native channels).
		/// Returns nullptr on failure; caller must release non-null pointers via <see cref="free"/>.
		/// </summary>
		static void* load_from_file_ch(const char* file, u8 force_channels);

		/// <summary>
		/// Loads an 8-bit-per-channel image from <paramref name="file"/>, writing its dimensions to <paramref name="out_size"/> and forcing <paramref name="force_channels"/> channels (0 keeps native channels).
		/// Returns nullptr on failure; caller must release non-null pointers via <see cref="free"/>.
		/// </summary>
		static void* load_from_file_ch(const char* file, vec2u16_t& out_size, u8 force_channels);

		/// <summary>
		/// Loads an 8-bit-per-channel image from <paramref name="file"/> in its native channel layout, writing the channel count to <paramref name="out_channels"/>.
		/// Returns nullptr on failure; caller must release non-null pointers via <see cref="free"/>.
		/// </summary>
		static void* load_from_file(const char* file, u8& out_channels);

		/// <summary>
		/// Loads an 8-bit-per-channel image from <paramref name="file"/>, writing its dimensions to <paramref name="out_size"/> and native channel count to <paramref name="out_channels"/>.
		/// Returns nullptr on failure; caller must release non-null pointers via <see cref="free"/>.
		/// </summary>
		static void* load_from_file(const char* file, vec2u16_t& out_size, u8& out_channels);

		/// <summary>Encodes an 8-bit-per-channel image <paramref name="buffer"/> with <paramref name="channels"/> components as PNG bytes into <paramref name="stream"/>.</summary>
		/// <returns>True if encoding succeeded and wrote non-zero bytes.</returns>
		static bool write_png(const texture_buffer_t& buffer, u8 channels, ostream_t& stream);

		/// <summary>
		/// Resizes a tightly packed 4-channel RGBA8 image from <paramref name="src"/> (<paramref name="src_size"/>) into <paramref name="dst"/> (<paramref name="dst_size"/>) using sRGB-aware filtering and edge clamping.
		/// Asserts non-null spans, non-zero dimensions, and exact byte sizes (<c>width * height * 4</c>).
		/// </summary>
		static bool resize_rgba8(span_t<const u8> src, const vec2u16_t& src_size, span_t<u8> dst, const vec2u16_t& dst_size);

		/// <summary>
		/// Generates mip levels <c>1 .. target_levels - 1</c> from base mip <c>out_buffers[0]</c>.
		/// Allocates each generated mip's <c>pixels</c> buffer with <c>SFG_MALLOC</c>; caller is responsible for releasing levels <c>1 .. target_levels - 1</c> via <see cref="free"/> (or <c>SFG_FREE</c>).
		/// </summary>
		static void generate_mips(texture_buffer_t* out_buffers, u8 target_levels, mip_gen_filter_e filter, u8 channels, bool is_linear, bool premultiplied_alpha);

		/// <summary>Returns the full mip-chain count (<c>floor(log2(max(width, height))) + 1</c>) for a 2D image of the given dimensions.</summary>
		static u8 calculate_mip_levels(u16 width, u16 height);

		/// <summary>
		/// Maps a cubemap face index (0=+X, 1=-X, 2=+Y, 3=-Y, 4=+Z, 5=-Z) and normalized UV coordinates <paramref name="u"/>, <paramref name="v"/> in [0, 1] to a normalized 3D direction vector.
		/// </summary>
		static vec3f_t get_cubemap_direction(u8 face, f32 u, f32 v);

		/// <summary>
		/// Seam-aware parallel downsampling of a 6-face square RGBA16F cubemap (<c>bpp == 8</c>) from <paramref name="source"/> into pre-allocated <paramref name="destination"/> faces.
		/// </summary>
		static void downsample_cubemap_rgba16f(span_t<const texture_buffer_t> source, span_t<texture_buffer_t> destination);

		/// <summary>
		/// Converts an RGBA16F image (<c>bpp == 8</c>, non-negative values) into packed R11G11B10F (<c>bpp == 4</c>) in parallel into pre-allocated <paramref name="destination"/>.
		/// </summary>
		static void convert_rgba16f_to_r11g11b10f(const texture_buffer_t& source, texture_buffer_t& destination);

		/// <summary>
		/// Compresses an RGBA16F HDR image (<c>source.bpp == 8</c>) into BC6H 4x4 blocks in pre-allocated <paramref name="destination"/> (<c>destination.bpp == 0</c>, same dimensions, block-row <c>row_pitch</c>).
		/// </summary>
		/// <returns>True on success; false if encoder setup or block compression fails.</returns>
		static bool compress_rgba16f_bc6h(const texture_buffer_t& source, texture_buffer_t& destination);

		/// <summary>
		/// Compresses an RGBA8 image (<c>source.bpp == 4</c>) into BC7 4x4 blocks in pre-allocated <paramref name="destination"/> (<c>destination.bpp == 0</c>, same dimensions, block-row <c>row_pitch</c>).
		/// </summary>
		/// <returns>True on success; false if encoder setup or block compression fails.</returns>
		static bool compress_rgba8_bc7(const texture_buffer_t& source, texture_buffer_t& destination);

		/// <summary>Frees an image buffer allocated by <see cref="load_from_file"/>, <see cref="load_from_file_ch"/>, or <see cref="generate_mips"/> (equivalent to <c>SFG_FREE</c>).</summary>
		static void free(void* data);
	};
}
