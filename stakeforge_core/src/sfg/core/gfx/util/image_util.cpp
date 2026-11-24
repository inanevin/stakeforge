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

#include "core/gfx/util/image_util.hpp"
#include "core/common/packing.hpp"
#include "core/data/ostream.hpp"
#include "core/data/parallel_util.hpp"
#include "core/io/log.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/math.hpp"
#include "core/gfx/common/texture_buffer.hpp"
#include "core/memory/memory.hpp"
#include "core/memory/memory_tracer.hpp"

#include <execution>

#define STBIDEF	 SFG_API
#define STBIWDEF extern "C" SFG_API
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "core/vendor/stb/stb_image.h"
#include "core/vendor/stb/stb_image_write.h"
#include "core/vendor/stb/stb_image_resize.h"
#include "core/vendor/um/umHalf.h"

#include <cmp_core.h>

namespace sfg
{
#define IMAGE_CUBEMAP_PIXELS_PER_CHUNK				4096
#define IMAGE_CONVERSION_PIXELS_PER_CHUNK			65536
#define IMAGE_BLOCK_COMPRESSION_QUALITY				0.25f
#define IMAGE_BLOCK_COMPRESSION_MAX_CHUNKS			128
#define IMAGE_BLOCK_COMPRESSION_PARALLEL_MIN_BLOCKS 256

	namespace
	{
		template <typename F> bool compress_block_rows(const texture_buffer_t& source, const char* format_name, const F& encode_row)
		{
			struct chunk_t
			{
				u32 begin = 0;
				u32 end	  = 0;
				i32 error = 0;
			};

			const u32 row_count									 = (static_cast<u32>(source.size.y) + 3) / 4;
			const u32 block_count								 = row_count * ((static_cast<u32>(source.size.x) + 3) / 4);
			const u32 chunk_count								 = block_count >= IMAGE_BLOCK_COMPRESSION_PARALLEL_MIN_BLOCKS ? math::min<u32>(row_count, IMAGE_BLOCK_COMPRESSION_MAX_CHUNKS) : 1;
			chunk_t	  chunks[IMAGE_BLOCK_COMPRESSION_MAX_CHUNKS] = {};

			for (u32 i = 0; i < chunk_count; ++i)
			{
				chunks[i].begin = row_count * i / chunk_count;
				chunks[i].end	= row_count * (i + 1) / chunk_count;
			}

			const auto encode_chunk = [&](chunk_t& chunk) {
				for (u32 row = chunk.begin; row < chunk.end; ++row)
				{
					chunk.error = encode_row(row * 4);

					if (chunk.error != 0)
						return;
				}
			};

			if (chunk_count == 1)
				encode_chunk(chunks[0]);
			else
				std::for_each(std::execution::par, chunks, chunks + chunk_count, encode_chunk);

			for (u32 i = 0; i < chunk_count; ++i)
			{
				if (chunks[i].error != 0)
				{
					SFG_ERR("failed to encode {0} block: {1}", format_name, chunks[i].error);
					return false;
				}
			}

			return true;
		}

		void write_png_data(void* context, void* data, int size)
		{
			static_cast<ostream_t*>(context)->write_raw(static_cast<const u8*>(data), static_cast<size_t>(size));
		}

		const u16* get_cubemap_pixel(span_t<const texture_buffer_t> source, u8 face, i32 x, i32 y)
		{
			const i32 size = source[face].size.x;
			if (x < 0 || y < 0 || x >= size || y >= size)
			{
				const vec3f_t direction = image_util_t::get_cubemap_direction(face, (x + 0.5f) / size, (y + 0.5f) / size);
				const vec3f_t absolute	= {math::abs(direction.x), math::abs(direction.y), math::abs(direction.z)};
				f32			  u			= 0.0f;
				f32			  v			= 0.0f;
				if (absolute.x >= absolute.y && absolute.x >= absolute.z)
				{
					face = direction.x >= 0.0f ? 0 : 1;
					u	 = (direction.x >= 0.0f ? -direction.z : direction.z) / absolute.x;
					v	 = -direction.y / absolute.x;
				}
				else if (absolute.y >= absolute.z)
				{
					face = direction.y >= 0.0f ? 2 : 3;
					u	 = direction.x / absolute.y;
					v	 = (direction.y >= 0.0f ? direction.z : -direction.z) / absolute.y;
				}
				else
				{
					face = direction.z >= 0.0f ? 4 : 5;
					u	 = (direction.z >= 0.0f ? direction.x : -direction.x) / absolute.z;
					v	 = -direction.y / absolute.z;
				}

				x = math::clamp(static_cast<i32>((u * 0.5f + 0.5f) * size), 0, size - 1);
				y = math::clamp(static_cast<i32>((v * 0.5f + 0.5f) * size), 0, size - 1);
			}

			const texture_buffer_t& buffer = source[face];
			return reinterpret_cast<const u16*>(buffer.pixels + static_cast<size_t>(y) * buffer.row_pitch) + x * 4;
		}
	}

	vec3f_t image_util_t::get_cubemap_direction(u8 face, f32 u, f32 v)
	{
		u = u * 2.0f - 1.0f;
		v = v * 2.0f - 1.0f;
		switch (face)
		{
		case 0:
			return vec3f_t(1.0f, -v, -u).normalized();
		case 1:
			return vec3f_t(-1.0f, -v, u).normalized();
		case 2:
			return vec3f_t(u, 1.0f, v).normalized();
		case 3:
			return vec3f_t(u, -1.0f, -v).normalized();
		case 4:
			return vec3f_t(u, -v, 1.0f).normalized();
		default:
			return vec3f_t(-u, -v, -1.0f).normalized();
		}
	}

	void image_util_t::downsample_cubemap_rgba16f(span_t<const texture_buffer_t> source, span_t<texture_buffer_t> destination)
	{
		SFG_ASSERT(source.size == 6 && destination.size == 6);
		const f32 scale = static_cast<f32>(source[0].size.x) / destination[0].size.x;

		for (u8 face = 0; face < 6; ++face)
		{
			const texture_buffer_t& buffer = destination[face];
			SFG_ASSERT(source[face].bpp == 8 && buffer.bpp == 8);
			SFG_ASSERT(source[face].size.x == source[face].size.y && buffer.size.x == buffer.size.y);
		}

		const u32 face_height	 = destination[0].size.y;
		const u32 rows_per_chunk = math::max<u32>(1, IMAGE_CUBEMAP_PIXELS_PER_CHUNK / destination[0].size.x);

		parallel_util::for_each_range(face_height * 6, rows_per_chunk, [&](u32 begin, u32 end) {
			for (u32 row = begin; row < end; ++row)
			{
				const u32		  face	   = row / face_height;
				const u32		  y		   = row % face_height;
				texture_buffer_t& buffer   = destination[face];
				const f32		  center_y = (y + 0.5f) * scale - 0.5f;

				for (u16 x = 0; x < buffer.size.x; ++x)
				{
					const f32 center_x	 = (x + 0.5f) * scale - 0.5f;
					f32		  color[4]	 = {};
					f32		  weight_sum = 0.0f;

					for (i32 sy = static_cast<i32>(math::floor(center_y - scale)) + 1; sy < center_y + scale; ++sy)
					{
						const f32 weight_y = 1.0f - math::abs(sy - center_y) / scale;

						for (i32 sx = static_cast<i32>(math::floor(center_x - scale)) + 1; sx < center_x + scale; ++sx)
						{
							const f32  weight = weight_y * (1.0f - math::abs(sx - center_x) / scale);
							const u16* pixel  = get_cubemap_pixel(source, face, sx, sy);

							for (u8 channel = 0; channel < 4; ++channel)
							{
								HalfFloat value = 0.0f;
								value.GetBits() = pixel[channel];
								color[channel] += static_cast<f32>(value) * weight;
							}

							weight_sum += weight;
						}
					}

					u16* pixel = reinterpret_cast<u16*>(buffer.pixels + static_cast<size_t>(y) * buffer.row_pitch) + x * 4;

					for (u8 channel = 0; channel < 4; ++channel)
						pixel[channel] = packing_t::float_to_half(color[channel] / weight_sum);
				}
			}
		});
	}

	void* image_util_t::load_from_file_ch(const char* file, u8 force_channels)
	{
		int		 x = 0, y = 0, comp = 0;
		stbi_uc* data = stbi_load(file, &x, &y, &comp, static_cast<int>(force_channels));

		if (data == nullptr)
		{
			SFG_ERR("Failed loading image from file! {0}", file);
			return nullptr;
		}
		SFG_MEMTRACE_ALLOC(data, x * y * (force_channels == 0 ? comp : force_channels));

		return data;
	}

	void* image_util_t::load_from_file_ch(const char* file, vec2u16_t& out_size, u8 force_channels)
	{
		int		 x = 0, y = 0, comp = 0;
		stbi_uc* data = stbi_load(file, &x, &y, &comp, static_cast<int>(force_channels));

		if (data == nullptr)
		{
			SFG_ERR("Failed loading image from file! {0}", file);
			return nullptr;
		}

		out_size = vec2u16_t(static_cast<u16>(x), static_cast<u16>(y));
		SFG_MEMTRACE_ALLOC(data, x * y * (force_channels == 0 ? comp : force_channels));

		return data;
	}

	void* image_util_t::load_from_file(const char* file, u8& out_channels)
	{
		int		 x = 0, y = 0, comp = 0;
		stbi_uc* data = stbi_load(file, &x, &y, &comp, 0);

		if (data == nullptr)
		{
			SFG_ERR("Failed loading image from file! {0}", file);
			return nullptr;
		}

		out_channels = static_cast<int>(comp);
		SFG_MEMTRACE_ALLOC(data, x * y * comp);
		return data;
	}

	void* image_util_t::load_from_file(const char* file, vec2u16_t& out_size, u8& out_channels)
	{
		int		 x = 0, y = 0, comp = 0;
		stbi_uc* data = stbi_load(file, &x, &y, &comp, 0);

		if (data == nullptr)
		{
			SFG_ERR("Failed loading image from file! {0}", file);
			return nullptr;
		}

		out_channels = static_cast<int>(comp);
		out_size	 = vec2u16_t(static_cast<u16>(x), static_cast<u16>(y));
		SFG_MEMTRACE_ALLOC(data, x * y * comp);
		return data;
	}

	void image_util_t::generate_mips(texture_buffer_t* out_buffers, u8 target_levels, mip_gen_filter filter, u8 channels, bool is_linear, bool premultiplied_alpha)
	{
		const texture_buffer_t& buf			= out_buffers[0];
		u8*						last_pixels = buf.pixels;
		u16						last_w		= buf.size.x;
		u16						last_h		= buf.size.y;

		for (u8 i = 0; i < target_levels - 1; i++)
		{
			u16 w = last_w / 2;
			u16 h = last_h / 2;

			if (w < 1)
				w = 1;

			if (h < 1)
				h = 1;

			texture_buffer_t mip	  = {};
			mip.size				  = vec2u16_t(w, h);
			mip.pixels				  = (u8*)SFG_MALLOC(w * h * buf.bpp);
			mip.bpp					  = buf.bpp;
			mip.row_pitch			  = static_cast<u32>(w) * static_cast<u32>(mip.bpp);
			mip.data_size			  = mip.row_pitch * h;
			const stbir_colorspace cs = is_linear ? stbir_colorspace::STBIR_COLORSPACE_LINEAR : stbir_colorspace::STBIR_COLORSPACE_SRGB;

			int ret = 0;

			const i32 alpha_ch = channels == 4 ? 3 : STBIR_ALPHA_CHANNEL_NONE;

			u32 flags = premultiplied_alpha ? STBIR_FLAG_ALPHA_PREMULTIPLIED : 0;

			if (mip.bpp <= 4)
				ret = stbir_resize_uint8_generic(last_pixels, last_w, last_h, 0, mip.pixels, w, h, 0, channels, alpha_ch, flags, stbir_edge::STBIR_EDGE_CLAMP, static_cast<stbir_filter>(filter), cs, 0);
			else
				ret = stbir_resize_uint16_generic((u16*)last_pixels, last_w, last_h, 0, (u16*)mip.pixels, w, h, 0, channels, alpha_ch, flags, stbir_edge::STBIR_EDGE_CLAMP, static_cast<stbir_filter>(filter), cs, 0);

			last_w			   = w;
			last_h			   = h;
			last_pixels		   = mip.pixels;
			out_buffers[i + 1] = mip;
		}
	}

	bool image_util_t::resize_rgba8(span_t<const u8> src, const vec2u16_t& src_size, span_t<u8> dst, const vec2u16_t& dst_size)
	{
		SFG_ASSERT(src.data != nullptr);
		SFG_ASSERT(dst.data != nullptr);
		SFG_ASSERT(src_size.x != 0);
		SFG_ASSERT(src_size.y != 0);
		SFG_ASSERT(dst_size.x != 0);
		SFG_ASSERT(dst_size.y != 0);
		SFG_ASSERT(src.size == static_cast<size_t>(src_size.x) * static_cast<size_t>(src_size.y) * 4);
		SFG_ASSERT(dst.size == static_cast<size_t>(dst_size.x) * static_cast<size_t>(dst_size.y) * 4);

		const int result = stbir_resize_uint8_generic(src.data, src_size.x, src_size.y, 0, dst.data, dst_size.x, dst_size.y, 0, 4, 3, 0, stbir_edge::STBIR_EDGE_CLAMP, stbir_filter::STBIR_FILTER_DEFAULT, stbir_colorspace::STBIR_COLORSPACE_SRGB, nullptr);
		return result != 0;
	}

	bool image_util_t::write_png(const texture_buffer_t& buffer, u8 channels, ostream_t& stream)
	{
		return stbi_write_png_to_func(write_png_data, &stream, buffer.size.x, buffer.size.y, channels, buffer.pixels, buffer.row_pitch) != 0 && stream.get_size() != 0;
	}

	u8 image_util_t::calculate_mip_levels(u16 width, u16 height)
	{
		return static_cast<u8>(math::floor_log2(math::max(width, height))) + 1;
	}

	void image_util_t::convert_rgba16f_to_r11g11b10f(const texture_buffer_t& source, texture_buffer_t& destination)
	{
		SFG_ASSERT(source.bpp == 8);
		SFG_ASSERT(destination.bpp == 4);
		SFG_ASSERT(source.size == destination.size);

		const u32 rows_per_chunk = math::max<u32>(1, IMAGE_CONVERSION_PIXELS_PER_CHUNK / source.size.x);

		parallel_util::for_each_range(source.size.y, rows_per_chunk, [&](u32 begin, u32 end) {
			for (u32 y = begin; y < end; ++y)
			{
				const u16* source_row	   = reinterpret_cast<const u16*>(source.pixels + static_cast<size_t>(y) * source.row_pitch);
				u32*	   destination_row = reinterpret_cast<u32*>(destination.pixels + static_cast<size_t>(y) * destination.row_pitch);

				for (u16 x = 0; x < source.size.x; ++x)
				{
					const u16* pixel   = source_row + static_cast<size_t>(x) * 4;
					const u32  red	   = math::min<u32>((pixel[0] + 7u + ((pixel[0] >> 4) & 1u)) >> 4, 0x7bfu);
					const u32  green   = math::min<u32>((pixel[1] + 7u + ((pixel[1] >> 4) & 1u)) >> 4, 0x7bfu);
					const u32  blue	   = math::min<u32>((pixel[2] + 15u + ((pixel[2] >> 5) & 1u)) >> 5, 0x3dfu);
					destination_row[x] = red | (green << 11) | (blue << 22);
				}
			}
		});
	}

	bool image_util_t::compress_rgba16f_bc6h(const texture_buffer_t& source, texture_buffer_t& destination)
	{
		SFG_ASSERT(source.bpp == 8);
		SFG_ASSERT(destination.bpp == 0);
		SFG_ASSERT(source.size == destination.size);

		static const std::unique_ptr<void, decltype(&DestroyOptionsBC6)> options = []() {
			void*												value	= nullptr;
			const i32											created = CreateOptionsBC6(&value);
			std::unique_ptr<void, decltype(&DestroyOptionsBC6)> result(value, DestroyOptionsBC6);

			if (created != 0)
			{
				SFG_ERR("failed to create BC6 encoder options: {0}", created);
				return decltype(result)(nullptr, DestroyOptionsBC6);
			}

			const i32 configured = SetQualityBC6(value, IMAGE_BLOCK_COMPRESSION_QUALITY);

			if (configured != 0)
			{
				SFG_ERR("failed to configure BC6 encoder: {0}", configured);
				return decltype(result)(nullptr, DestroyOptionsBC6);
			}

			return result;
		}();

		if (options == nullptr)
			return false;

		return compress_block_rows(source, "BC6", [&](u32 y) -> i32 {
			u8* destination_row = destination.pixels + static_cast<size_t>(y / 4) * destination.row_pitch;

			for (u32 x = 0; x < source.size.x; x += 4)
			{
				u16 pixels[16][3] = {};

				for (u32 block_y = 0; block_y < 4; ++block_y)
				{
					const u32  source_y	  = math::min<u32>(y + block_y, source.size.y - 1);
					const u16* source_row = reinterpret_cast<const u16*>(source.pixels + static_cast<size_t>(source_y) * source.row_pitch);

					for (u32 block_x = 0; block_x < 4; ++block_x)
					{
						const u32 source_x = math::min<u32>(x + block_x, source.size.x - 1);
						SFG_MEMCPY(pixels[block_y * 4 + block_x], source_row + static_cast<size_t>(source_x) * 4, sizeof(u16) * 3);
					}
				}

				const i32 encoded = CompressBlockBC6(&pixels[0][0], 3 * 4, destination_row + static_cast<size_t>(x / 4) * 16, options.get());

				if (encoded != 0)
					return encoded;
			}

			return 0;
		});
	}

	bool image_util_t::compress_rgba8_bc7(const texture_buffer_t& source, texture_buffer_t& destination)
	{
		SFG_ASSERT(source.bpp == 4);
		SFG_ASSERT(destination.bpp == 0);
		SFG_ASSERT(source.size == destination.size);

		static const std::unique_ptr<void, decltype(&DestroyOptionsBC7)> options = []() {
			void*												value	= nullptr;
			const i32											created = CreateOptionsBC7(&value);
			std::unique_ptr<void, decltype(&DestroyOptionsBC7)> result(value, DestroyOptionsBC7);

			if (created != 0)
			{
				SFG_ERR("failed to create BC7 encoder options: {0}", created);
				return decltype(result)(nullptr, DestroyOptionsBC7);
			}

			const i32 configured = SetQualityBC7(value, IMAGE_BLOCK_COMPRESSION_QUALITY);

			if (configured != 0)
			{
				SFG_ERR("failed to configure BC7 encoder: {0}", configured);
				return decltype(result)(nullptr, DestroyOptionsBC7);
			}

			return result;
		}();

		if (options == nullptr)
			return false;

		return compress_block_rows(source, "BC7", [&](u32 y) -> i32 {
			u8* destination_row = destination.pixels + static_cast<size_t>(y / 4) * destination.row_pitch;

			for (u32 x = 0; x < source.size.x; x += 4)
			{
				u8 pixels[16][4] = {};

				for (u32 block_y = 0; block_y < 4; ++block_y)
				{
					const u32 source_y	 = math::min<u32>(y + block_y, source.size.y - 1);
					const u8* source_row = reinterpret_cast<const u8*>(source.pixels + static_cast<size_t>(source_y) * source.row_pitch);

					for (u32 block_x = 0; block_x < 4; ++block_x)
					{
						const u32 source_x = math::min<u32>(x + block_x, source.size.x - 1);
						SFG_MEMCPY(pixels[block_y * 4 + block_x], source_row + static_cast<size_t>(source_x) * 4, sizeof(u8) * 4);
					}
				}

				const i32 encoded = CompressBlockBC7(&pixels[0][0], 4 * 4, destination_row + static_cast<size_t>(x / 4) * 16, options.get());

				if (encoded != 0)
					return encoded;
			}

			return 0;
		});
	}

	void image_util_t::free(void* data)
	{
		SFG_MEMTRACE_DEALLOC(data);
		::STBI_FREE(data);
	}

}
