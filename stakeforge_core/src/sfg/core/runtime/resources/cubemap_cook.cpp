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

#include "core/runtime/resources/cubemap_cook.hpp"
#include "core/runtime/resources/cubemap_data.hpp"

#include "core/common/packing.hpp"
#include "core/data/ostream.hpp"
#include "core/gfx/common/format.hpp"
#include "core/gfx/util/image_util.hpp"
#include "core/io/file_system.hpp"
#include "core/io/log.hpp"
#include "core/math/math.hpp"
#include "core/math/vec3f.hpp"
#include "core/memory/memory.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/serialization/compression.hpp"
#include "core/vendor/stb/stb_image.h"

namespace sfg
{
	cubemap_cook_config_reflection_t g_reflect_cubemap_cook_config = {};

#define CUBEMAP_MIN_RESOLUTION 16.0f
#define CUBEMAP_MAX_RESOLUTION 8192.0f

	namespace
	{
		struct hdr_source_t
		{
			float* data	  = nullptr;
			i32	   width  = 0;
			i32	   height = 0;
		};

		vec3f_t get_source_pixel(const hdr_source_t& source, i32 x, i32 y)
		{
			if (x < 0)
				x = (x % source.width) + source.width;

			if (x >= source.width)
				x = x % source.width;

			y				   = static_cast<i32>(math::clamp(static_cast<f32>(y), 0.0f, static_cast<f32>(source.height - 1)));
			const size_t pixel = (static_cast<size_t>(y) * static_cast<size_t>(source.width) + static_cast<size_t>(x)) * 3;
			return {source.data[pixel], source.data[pixel + 1], source.data[pixel + 2]};
		}

		vec3f_t sample_equirect(const hdr_source_t& source, const vec3f_t& direction)
		{
			const f32	  u	  = static_cast<f32>(std::atan2(direction.z, direction.x)) * MATH_R_TWO_PI + 0.5f;
			const f32	  v	  = math::acos(math::clamp(direction.y, -1.0f, 1.0f)) * MATH_R_PI;
			const f32	  x	  = u * static_cast<f32>(source.width) - 0.5f;
			const f32	  y	  = v * static_cast<f32>(source.height) - 0.5f;
			const i32	  x0  = static_cast<i32>(math::floor(x));
			const i32	  y0  = static_cast<i32>(math::floor(y));
			const i32	  x1  = x0 + 1;
			const i32	  y1  = y0 + 1;
			const f32	  tx  = x - static_cast<f32>(x0);
			const f32	  ty  = y - static_cast<f32>(y0);
			const vec3f_t c00 = get_source_pixel(source, x0, y0);
			const vec3f_t c10 = get_source_pixel(source, x1, y0);
			const vec3f_t c01 = get_source_pixel(source, x0, y1);
			const vec3f_t c11 = get_source_pixel(source, x1, y1);
			const vec3f_t cx0 = c00 * (1.0f - tx) + c10 * tx;
			const vec3f_t cx1 = c01 * (1.0f - tx) + c11 * tx;
			return cx0 * (1.0f - ty) + cx1 * ty;
		}

		bool make_buffer(vec2u16_t size, texture_buffer_t& buffer)
		{
			buffer				   = {};
			buffer.size			   = size;
			buffer.bpp			   = format_get_bpp(format_e::r16g16b16a16_sfloat);
			const size_t row_pitch = static_cast<size_t>(size.x) * buffer.bpp;
			const size_t data_size = row_pitch * size.y;

			if (row_pitch > UINT32_MAX || data_size > UINT32_MAX)
				return false;

			buffer.row_pitch = static_cast<u32>(row_pitch);
			buffer.data_size = static_cast<u32>(data_size);
			buffer.pixels	 = static_cast<u8*>(SFG_MALLOC(buffer.data_size));
			return buffer.pixels != nullptr;
		}

		void write_pixel(texture_buffer_t& buffer, u16 x, u16 y, const vec3f_t& color)
		{
			u16* pixel = reinterpret_cast<u16*>(buffer.pixels + static_cast<size_t>(y) * buffer.row_pitch + static_cast<size_t>(x) * buffer.bpp);
			pixel[0]   = packing_t::float_to_half(math::max(color.x, 0.0f));
			pixel[1]   = packing_t::float_to_half(math::max(color.y, 0.0f));
			pixel[2]   = packing_t::float_to_half(math::max(color.z, 0.0f));
			pixel[3]   = packing_t::float_to_half(1.0f);
		}

		void free_texture_block(cubemap_texture_block_t& block)
		{
			for (u8 face = 0; face < cubemap_loader_t::FACE_COUNT; ++face)
			{
				for (u8 mip = 0; mip < block.mip_count; ++mip)
				{
					texture_buffer_t& buffer = block.buffers[face * cubemap_loader_t::MAX_MIPS + mip];
					SFG_FREE(buffer.pixels);
					buffer.pixels = nullptr;
				}
			}
		}

		bool build_cubemap(const hdr_source_t& source, vec2u16_t size, bool generate_mipmaps, cubemap_texture_block_t& block)
		{
			block			= {};
			block.format	= format_e::r16g16b16a16_sfloat;
			block.size		= size;
			block.mip_count = generate_mipmaps ? image_util_t::calculate_mip_levels(size.x, size.y) : 1;

			for (u8 face = 0; face < cubemap_loader_t::FACE_COUNT; ++face)
			{
				texture_buffer_t& buffer = block.buffers[face * cubemap_loader_t::MAX_MIPS];

				if (!make_buffer(size, buffer))
				{
					free_texture_block(block);
					return false;
				}

				for (u16 y = 0; y < size.y; ++y)
				{
					for (u16 x = 0; x < size.x; ++x)
						write_pixel(buffer, x, y, sample_equirect(source, image_util_t::get_cubemap_direction(face, (x + 0.5f) / size.x, (y + 0.5f) / size.y)));
				}
			}

			for (u8 mip = 1; mip < block.mip_count; ++mip)
			{
				const u16		 resolution										 = math::max<u16>(1, size.x >> mip);
				const vec2u16_t	 mip_size										 = {resolution, resolution};
				texture_buffer_t source_faces[cubemap_loader_t::FACE_COUNT]		 = {};
				texture_buffer_t destination_faces[cubemap_loader_t::FACE_COUNT] = {};
				for (u8 face = 0; face < cubemap_loader_t::FACE_COUNT; ++face)
				{
					texture_buffer_t& buffer	= block.buffers[face * cubemap_loader_t::MAX_MIPS + mip];
					const bool		  allocated = make_buffer(mip_size, buffer);
					if (!allocated)
					{
						free_texture_block(block);
						return false;
					}

					source_faces[face]		= block.buffers[face * cubemap_loader_t::MAX_MIPS + mip - 1];
					destination_faces[face] = buffer;
				}

				image_util_t::downsample_cubemap_rgba16f({.data = source_faces, .size = cubemap_loader_t::FACE_COUNT}, {.data = destination_faces, .size = cubemap_loader_t::FACE_COUNT});
			}

			return true;
		}

		void write_texture_block(const cubemap_texture_block_t& block, ostream_t& stream)
		{
			stream << block.format;
			stream << block.size;
			stream << block.mip_count;

			for (u8 face = 0; face < cubemap_loader_t::FACE_COUNT; ++face)
			{
				for (u8 mip = 0; mip < block.mip_count; ++mip)
				{
					const texture_buffer_t& buffer = block.buffers[face * cubemap_loader_t::MAX_MIPS + mip];
					stream << buffer.size;
					stream << buffer.row_pitch;
					stream << buffer.data_size;
					stream.write_raw(buffer.pixels, buffer.data_size);
				}
			}
		}
	}

	bool cubemap_cooker::cook_from_file(const cubemap_cook_config_t& config, const char* full_path, resource_header_t& out_header, ostream_t& stream)
	{
		if (math::is_nan(config.resolution) || config.resolution < CUBEMAP_MIN_RESOLUTION || config.resolution > CUBEMAP_MAX_RESOLUTION)
		{
			SFG_ERR("invalid cubemap cook config");
			return false;
		}

		const u16		resolution	 = static_cast<u16>(math::round(config.resolution));
		const vec2u16_t face_size	 = {resolution, resolution};
		const u8		mip_count	 = config.generate_mipmaps ? image_util_t::calculate_mip_levels(resolution, resolution) : 1;
		u64				payload_size = sizeof(format_e) + sizeof(vec2u16_t) + sizeof(u8);
		for (u8 mip = 0; mip < mip_count; ++mip)
		{
			const u64 mip_resolution = math::max<u16>(1, resolution >> mip);
			payload_size += cubemap_loader_t::FACE_COUNT * (sizeof(vec2u16_t) + sizeof(u32) * 2 + mip_resolution * mip_resolution * format_get_bpp(format_e::r16g16b16a16_sfloat));
		}
		if (payload_size > UINT32_MAX)
		{
			SFG_ERR("cubemap payload exceeds the 4 GiB storage limit for {0}; reduce resolution or disable mipmaps", full_path);
			return false;
		}

		int	   width	= 0;
		int	   height	= 0;
		int	   channels = 0;
		float* data		= stbi_loadf(full_path, &width, &height, &channels, 3);

		if (data == nullptr || width <= 0 || height <= 0)
		{
			if (data != nullptr)
				stbi_image_free(data);

			SFG_ERR("failed to load cubemap source {0}", full_path);
			return false;
		}

		const hdr_source_t		source = {.data = data, .width = width, .height = height};
		cubemap_texture_block_t block  = {};

		if (!build_cubemap(source, face_size, config.generate_mipmaps, block))
		{
			stbi_image_free(data);
			SFG_ERR("failed to allocate cubemap faces for {0}", full_path);
			return false;
		}

		stbi_image_free(data);

		out_header = {
			.type		 = resource_type_e::cubemap,
			.magic		 = cubemap_loader_t::WIRE_MAGIC,
			.version	 = cubemap_loader_t::WIRE_VERSION,
			.source_tick = file_system_t::get_last_modified_ticks(full_path),
		};

		ostream_t payload = {};
		write_texture_block(block, payload);

		stream = compressor_t::compress(payload);

		if (stream.get_size() == 0)
			SFG_ERR("failed to compress cubemap payload: {0}", full_path);

		free_texture_block(block);
		return stream.get_size() != 0;
	}

	cubemap_cook_config_reflection_t::cubemap_cook_config_reflection_t()
	{
		reflection_registry_t::get().register_type({
			.name		  = "cubemap_cook_config_t",
			.display_name = "Cubemap Cook Config",
			.fields =
				{
					{.name				= "resolution",
					 .display_name		= "Resolution",
					 .tooltip			= "Requested square width and height of each generated cubemap face.",
					 .offset			= offsetof(cubemap_cook_config_t, resolution),
					 .size				= sizeof(f32),
					 .flags				= reflected_field_flag_clamped,
					 .min_clamp			= CUBEMAP_MIN_RESOLUTION,
					 .max_clamp			= CUBEMAP_MAX_RESOLUTION,
					 .clamp_granularity = 16.0f,
					 .type				= reflected_value_type_e::f32},
					{
						.name		  = "generate_mipmaps",
						.display_name = "Generate Mipmaps",
						.tooltip	  = "Generates filtered cubemap levels for skybox blur, including samples across face edges.",
						.offset		  = offsetof(cubemap_cook_config_t, generate_mipmaps),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<cubemap_cook_config_t>::value,
			.size	   = sizeof(cubemap_cook_config_t),
			.alignment = alignof(cubemap_cook_config_t),
		});
	}
}
