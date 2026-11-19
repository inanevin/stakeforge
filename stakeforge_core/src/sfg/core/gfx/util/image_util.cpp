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
#include "core/io/log.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/math.hpp"
#include "core/gfx/common/texture_buffer.hpp"
#include "core/memory/memory.hpp"
#include "core/memory/memory_tracer.hpp"

#define STBIDEF	 SFG_API
#define STBIWDEF extern "C" SFG_API
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "core/vendor/stb/stb_image.h"
#include "core/vendor/stb/stb_image_write.h"
#include "core/vendor/stb/stb_image_resize.h"
#include "core/vendor/um/umHalf.h"

namespace sfg
{
	namespace
	{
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
			texture_buffer_t& buffer = destination[face];
			SFG_ASSERT(source[face].bpp == 8 && buffer.bpp == 8);
			SFG_ASSERT(source[face].size.x == source[face].size.y && buffer.size.x == buffer.size.y);
			for (u16 y = 0; y < buffer.size.y; ++y)
			{
				const f32 center_y = (y + 0.5f) * scale - 0.5f;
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
		}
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

	void image_util_t::free(void* data)
	{
		SFG_MEMTRACE_DEALLOC(data);
		::STBI_FREE(data);
	}

}
