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

#include "core/runtime/resources/texture_cook.hpp"
#include "core/runtime/resources/texture.hpp"

#include "core/common/hashing.hpp"
#include "core/data/ostream.hpp"
#include "core/data/parallel_util.hpp"
#include "core/gfx/common/format.hpp"
#include "core/gfx/common/texture_buffer.hpp"
#include "core/gfx/util/image_util.hpp"
#include "core/io/assert.hpp"
#include "core/io/file_system.hpp"
#include "core/io/log.hpp"
#include "core/math/vec2u16.hpp"
#include "core/memory/memory.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/serialization/compression.hpp"

namespace sfg
{
	texture_cook_config_reflection_t g_reflect_texture_cook_config = {};

#define TEXTURE_AVERAGE_COLOR_SAMPLE_COUNT 1024
#define TEXTURE_PNG_PARALLEL_MIN_PIXELS	   65536

	namespace
	{
		vec4f_t sample_average_color(const texture_buffer_t& buffer)
		{
			const u32 pixel_count  = static_cast<u32>(buffer.size.x) * static_cast<u32>(buffer.size.y);
			const u32 sample_count = pixel_count < TEXTURE_AVERAGE_COLOR_SAMPLE_COUNT ? pixel_count : TEXTURE_AVERAGE_COLOR_SAMPLE_COUNT;
			u64		  state		   = (static_cast<u64>(buffer.size.x) << 32) ^ (static_cast<u64>(buffer.size.y) << 16) ^ buffer.bpp ^ 0x9e3779b97f4a7c15ull;
			vec4f_t	  sum		   = vec4f_t::zero;

			for (u32 i = 0; i < sample_count; ++i)
			{
				state				  = state * 6364136223846793005ull + 1442695040888963407ull;
				const u32 pixel_index = static_cast<u32>((state >> 32) % pixel_count);
				const u8* pixel		  = buffer.pixels + static_cast<size_t>(pixel_index) * buffer.bpp;
				const f32 r			  = static_cast<f32>(pixel[0]) / 255.0f;
				const f32 g			  = buffer.bpp > 2 ? static_cast<f32>(pixel[1]) / 255.0f : r;
				const f32 b			  = buffer.bpp > 2 ? static_cast<f32>(pixel[2]) / 255.0f : r;
				const f32 a			  = buffer.bpp == 2 ? static_cast<f32>(pixel[1]) / 255.0f : buffer.bpp > 3 ? static_cast<f32>(pixel[3]) / 255.0f : 1.0f;
				sum += {r, g, b, a};
			}

			return sum / static_cast<f32>(sample_count);
		}

		void free_texture_buffers(texture_buffer_t* buffers, u8 levels, bool base_from_image_util)
		{
			if (base_from_image_util)
				image_util_t::free(buffers[0].pixels);
			else
				SFG_FREE(buffers[0].pixels);

			for (u8 i = 1; i < levels; ++i)
				SFG_FREE(buffers[i].pixels);
		}

		u8 get_texture_cook_level_count(const texture_cook_config_t& cfg, const vec2u16_t& size)
		{
			if (!cfg.generate_mipmaps)
				return 1;

			u8 levels = image_util_t::calculate_mip_levels(size.x, size.y);
			if (levels > texture_loader_t::MAX_MIPS)
				levels = texture_loader_t::MAX_MIPS;
			return levels;
		}

		bool cook_from_buffers(const texture_cook_config_t& cfg, texture_buffer_t* buffers, const vec2u16_t& size, u8 channels, u64 source_tick, const char* source_name, resource_header_t& out_header, ostream_t& stream)
		{
			if (cfg.compression > texture_compression_e::block)
			{
				SFG_ERR("invalid texture compression for {0}", source_name);
				return false;
			}

			const u8 levels = get_texture_cook_level_count(cfg, size);

			if (levels > 1)
				image_util_t::generate_mips(buffers, levels, image_util_t::mip_gen_filter::def, channels, cfg.is_linear, false);

			const u8		 is_linear_u8	= cfg.is_linear ? 1 : 0;
			const format_e	 raw_format		= cfg.is_linear ? format_e::r8g8b8a8_unorm : format_e::r8g8b8a8_srgb;
			const format_e	 runtime_format = cfg.compression == texture_compression_e::block ? (cfg.is_linear ? format_e::bc7_block_unorm : format_e::bc7_block_srgb) : raw_format;
			texture_header_t texture_header = {};
			texture_header.texture_format	= runtime_format;
			texture_header.compression		= cfg.compression;
			texture_header.size				= size;
			texture_header.bpp				= cfg.compression == texture_compression_e::block ? 0 : channels;
			texture_header.mip_count		= levels;
			texture_header.is_linear		= is_linear_u8;
			texture_header.use_streaming	= cfg.use_streaming ? 1 : 0;
			texture_header.average_color	= sample_average_color(buffers[0]);

			out_header = {
				.type		 = resource_type_e::texture,
				.magic		 = texture_loader_t::WIRE_MAGIC,
				.version	 = texture_loader_t::WIRE_VERSION,
				.source_tick = source_tick,
			};

			if (cfg.compression != texture_compression_e::png)
			{
				ostream_t raw_stream  = {};
				u32		  byte_offset = 0;

				for (u8 i = 0; i < levels; i++)
				{
					const texture_buffer_t& source = buffers[i];
					texture_buffer_t		buf	   = source;

					if (cfg.compression == texture_compression_e::block)
					{
						buf.bpp		  = 0;
						buf.row_pitch = format_get_row_pitch(runtime_format, buf.size.x);
						buf.data_size = format_get_data_size(runtime_format, buf.size.x, buf.size.y);
						buf.pixels	  = static_cast<u8*>(SFG_MALLOC(buf.data_size));

						if (buf.pixels == nullptr)
						{
							SFG_ERR("failed to allocate BC7 mip for {0}", source_name);
							return false;
						}

						const bool encoded = image_util_t::compress_rgba8_bc7(source, buf);

						if (!encoded)
						{
							SFG_FREE(buf.pixels);
							return false;
						}
					}

					texture_header.mips[i] = {
						.byte_offset = byte_offset,
						.data_size	 = buf.data_size,
						.row_pitch	 = buf.row_pitch,
						.size		 = buf.size,
						.bpp		 = buf.bpp,
					};

					byte_offset += buf.data_size;
					raw_stream.write_raw(buf.pixels, buf.data_size);

					if (cfg.compression == texture_compression_e::block)
						SFG_FREE(buf.pixels);
				}

				ostream_t compressed = compressor_t::compress(raw_stream);

				if (compressed.get_size() == 0)
				{
					SFG_ERR("failed to compress texture payload for {0}", source_name);
					return false;
				}

				SFG_ASSERT(compressed.get_size() <= UINT32_MAX);
				const u32 blob_size = static_cast<u32>(compressed.get_size());
				stream << texture_header;
				stream << blob_size;
				stream.write_raw(compressed.get_raw(), blob_size);
			}
			else if (cfg.compression == texture_compression_e::png)
			{
				ostream_t png_streams[texture_loader_t::MAX_MIPS] = {};
				bool	  encoded[texture_loader_t::MAX_MIPS]	  = {};
				const u32 pixel_count							  = static_cast<u32>(size.x) * size.y;
				const u32 min_mips_per_chunk					  = pixel_count >= TEXTURE_PNG_PARALLEL_MIN_PIXELS ? 1 : levels;

				parallel_util::for_each_range(levels, min_mips_per_chunk, [&](u32 begin, u32 end) {
					for (u32 i = begin; i < end; ++i)
						encoded[i] = image_util_t::write_png(buffers[i], channels, png_streams[i]);
				});

				u32 byte_offset = 0;

				for (u8 i = 0; i < levels; i++)
				{
					const texture_buffer_t& buf		   = buffers[i];
					ostream_t&				png_stream = png_streams[i];

					if (!encoded[i])
					{
						SFG_ERR("failed to encode PNG texture for {0}", source_name);
						return false;
					}

					SFG_ASSERT(png_stream.get_size() <= UINT32_MAX);
					const u32 blob_size = static_cast<u32>(png_stream.get_size());

					texture_header.mips[i] = {
						.byte_offset = byte_offset,
						.data_size	 = blob_size,
						.row_pitch	 = buf.row_pitch,
						.size		 = buf.size,
						.bpp		 = buf.bpp,
					};

					byte_offset += blob_size;
				}

				stream << texture_header;

				for (u8 i = 0; i < levels; i++)
				{
					const ostream_t& png_stream = png_streams[i];
					stream.write_raw(png_stream.get_raw(), png_stream.get_size());
				}
			}

			return true;
		}
	}

	bool texture_cooker::cook_from_file(const texture_cook_config_t& cfg, const char* full_path, resource_header_t& out_header, ostream_t& stream)
	{
		const u64 source_tick = file_system_t::get_last_modified_ticks(full_path);
		vec2u16_t size		  = vec2u16_t::zero;
		u8		  channels	  = 4;
		void*	  raw_image	  = cfg.compression != texture_compression_e::block && !cfg.force_4_channels ? image_util_t::load_from_file(full_path, size, channels) : image_util_t::load_from_file_ch(full_path, size, 4);
		if (raw_image == nullptr)
		{
			SFG_ERR("failed to load texture source: {0}", full_path);
			return false;
		}

		texture_buffer_t buffers[texture_loader_t::MAX_MIPS] = {};
		buffers[0].pixels									 = static_cast<u8*>(raw_image);
		buffers[0].size										 = size;
		buffers[0].bpp										 = channels;
		buffers[0].row_pitch								 = static_cast<u32>(size.x) * channels;
		buffers[0].data_size								 = buffers[0].row_pitch * size.y;

		const bool result = cook_from_buffers(cfg, buffers, size, channels, source_tick, full_path, out_header, stream);
		free_texture_buffers(buffers, get_texture_cook_level_count(cfg, size), true);
		return result;
	}

	bool texture_cooker::cook_from_data(const texture_cook_config_t& cfg, span_t<u8> data, resource_header_t& out_header, ostream_t& stream)
	{
		SFG_ASSERT(cfg.size.x != 0);
		SFG_ASSERT(cfg.size.y != 0);

		const size_t expected_size = static_cast<size_t>(cfg.size.x) * static_cast<size_t>(cfg.size.y) * 4;
		SFG_ASSERT(data.size == expected_size);
		SFG_ASSERT(expected_size <= UINT32_MAX);

		u8* pixels = static_cast<u8*>(SFG_MALLOC(data.size));
		if (pixels == nullptr)
		{
			SFG_ERR("failed to allocate texture source pixels");
			return false;
		}
		SFG_MEMCPY(pixels, data.data, data.size);

		texture_buffer_t buffers[texture_loader_t::MAX_MIPS] = {};
		buffers[0].pixels									 = pixels;
		buffers[0].size										 = cfg.size;
		buffers[0].bpp										 = 4;
		buffers[0].row_pitch								 = static_cast<u32>(cfg.size.x) * 4;
		buffers[0].data_size								 = static_cast<u32>(expected_size);

		const bool result = cook_from_buffers(cfg, buffers, cfg.size, 4, hashing_t::hash_u64(data.data, data.size), "raw texture data", out_header, stream);
		free_texture_buffers(buffers, get_texture_cook_level_count(cfg, cfg.size), false);
		return result;
	}
}

namespace sfg
{
	texture_cook_config_reflection_t::texture_cook_config_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name			 = "texture_cook_config_t",
			.display_name	 = "Texture Cook Config",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<texture_cook_config_t*>(ptr), texture_cook_config_t{}); },
			.fields =
				{
					{.name = "size", .display_name = "Size", .sub_type_id = type_id_t<vec2u16_t>::value, .offset = offsetof(texture_cook_config_t, size), .size = sizeof(vec2u16_t), .flags = reflected_field_flag_no_ui, .type = reflected_value_type_e::object},
					{
						.name		  = "compression",
						.display_name = "Compression",
						.sub_type_id  = type_id_t<texture_compression_e>::value,
						.offset		  = offsetof(texture_cook_config_t, compression),
						.size		  = sizeof(texture_compression_e),
						.type		  = reflected_value_type_e::u8,
					},
					{.name = "generate_mipmaps", .display_name = "Generate Mipmaps", .offset = offsetof(texture_cook_config_t, generate_mipmaps), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{.name = "is_linear", .display_name = "Linear", .offset = offsetof(texture_cook_config_t, is_linear), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{
						.name		  = "use_streaming",
						.display_name = "Use Streaming",
						.offset		  = offsetof(texture_cook_config_t, use_streaming),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{.name = "force_4_channels", .display_name = "Force 4 Channels", .offset = offsetof(texture_cook_config_t, force_4_channels), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
				},
			.type_id   = type_id_t<texture_cook_config_t>::value,
			.size	   = sizeof(texture_cook_config_t),
			.alignment = alignof(texture_cook_config_t),
		});
	}
}
