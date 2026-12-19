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

#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"

#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/gfx/util/image_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/vec2u16.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/resources/texture.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/resources/texture_compression.hpp>
#include <sfg/core/serialization/serialization.hpp>

#include <cstdio>

#include <ft2build.h>
#include FT_FREETYPE_H

namespace sfg
{
#define EDITOR_THUMBNAIL_FONT_PX 92

	namespace
	{
		bool fill_texture_thumbnail_from_path(const char* source_full_path, vector_t<u8>& pixels)
		{
			if (source_full_path == nullptr || source_full_path[0] == '\0' || !file_system_t::exists(source_full_path))
				return false;

			vec2u16_t source_size = {};
			u8*		  source	  = static_cast<u8*>(image_util_t::load_from_file_ch(source_full_path, source_size, 4));

			if (source == nullptr || source_size.x == 0 || source_size.y == 0)
			{
				if (source != nullptr)
					image_util_t::free(source);

				return false;
			}

			const u32 target_w = editor_asset_thumbnailer_t::THUMBNAIL_WIDTH;
			const u32 target_h = editor_asset_thumbnailer_t::THUMBNAIL_HEIGHT;
			const u32 src_w	   = source_size.x;
			const u32 src_h	   = source_size.y;
			u32		  crop_x   = 0;
			u32		  crop_y   = 0;
			u32		  crop_w   = src_w;
			u32		  crop_h   = src_h;

			if (src_w * target_h > src_h * target_w)
			{
				crop_w = (src_h * target_w) / target_h;

				if (crop_w == 0)
					crop_w = 1;

				crop_x = (src_w - crop_w) / 2;
			}
			else if (src_w * target_h < src_h * target_w)
			{
				crop_h = (src_w * target_h) / target_w;

				if (crop_h == 0)
					crop_h = 1;

				crop_y = (src_h - crop_h) / 2;
			}

			const u8*	 resize_src		 = source;
			size_t		 resize_src_size = static_cast<size_t>(src_w) * static_cast<size_t>(src_h) * 4;
			vec2u16_t	 resize_src_dims = source_size;
			vector_t<u8> cropped		 = {};

			if (crop_w != src_w || crop_h != src_h)
			{
				const size_t row_bytes = static_cast<size_t>(crop_w) * 4;
				cropped.resize(row_bytes * static_cast<size_t>(crop_h));

				for (u32 y = 0; y < crop_h; ++y)
				{
					const u8* src_row = source + (static_cast<size_t>(crop_y + y) * src_w + crop_x) * 4;
					u8*		  dst_row = cropped.data() + static_cast<size_t>(y) * row_bytes;
					SFG_MEMCPY(dst_row, src_row, row_bytes);
				}

				resize_src		= cropped.data();
				resize_src_size = cropped.size();
				resize_src_dims = vec2u16_t(static_cast<u16>(crop_w), static_cast<u16>(crop_h));
			}

			pixels.resize(static_cast<size_t>(target_w) * static_cast<size_t>(target_h) * 4);

			const bool resized =
				image_util_t::resize_rgba8({.data = resize_src, .size = resize_src_size}, resize_src_dims, {.data = pixels.data(), .size = pixels.size()}, vec2u16_t(editor_asset_thumbnailer_t::THUMBNAIL_WIDTH, editor_asset_thumbnailer_t::THUMBNAIL_HEIGHT));

			image_util_t::free(source);
			return resized;
		}

		bool fill_font_thumbnail_from_path(const char* source_full_path, vector_t<u8>& pixels)
		{
			if (source_full_path == nullptr || source_full_path[0] == '\0' || !file_system_t::exists(source_full_path))
				return false;

			FT_Library library = nullptr;
			if (FT_Init_FreeType(&library) != 0)
				return false;

			FT_Face face = nullptr;
			if (FT_New_Face(library, source_full_path, 0, &face) != 0)
			{
				FT_Done_FreeType(library);
				return false;
			}

			if (FT_Set_Pixel_Sizes(face, 0, EDITOR_THUMBNAIL_FONT_PX) != 0)
			{
				FT_Done_Face(face);
				FT_Done_FreeType(library);
				return false;
			}

			const char text[]	  = {'A', 'a'};
			i32		   pen_x	  = 0;
			i32		   min_x	  = 0;
			i32		   max_x	  = 0;
			i32		   top		  = 0;
			i32		   bottom	  = 0;
			bool	   has_bounds = false;
			for (char c : text)
			{
				if (FT_Load_Char(face, static_cast<FT_ULong>(c), FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0)
					continue;

				FT_GlyphSlot slot		  = face->glyph;
				const i32	 glyph_min_x  = pen_x + slot->bitmap_left;
				const i32	 glyph_max_x  = pen_x + slot->bitmap_left + static_cast<i32>(slot->bitmap.width);
				const i32	 glyph_bottom = static_cast<i32>(slot->bitmap.rows) - slot->bitmap_top;
				if (!has_bounds || glyph_min_x < min_x)
					min_x = glyph_min_x;
				if (!has_bounds || glyph_max_x > max_x)
					max_x = glyph_max_x;
				if (!has_bounds || slot->bitmap_top > top)
					top = slot->bitmap_top;
				if (!has_bounds || glyph_bottom > bottom)
					bottom = glyph_bottom;
				has_bounds = true;
				pen_x += static_cast<i32>(slot->advance.x >> 6);
			}

			if (!has_bounds)
			{
				FT_Done_Face(face);
				FT_Done_FreeType(library);
				return false;
			}

			const i32 thumb_w = editor_asset_thumbnailer_t::THUMBNAIL_WIDTH;
			const i32 thumb_h = editor_asset_thumbnailer_t::THUMBNAIL_HEIGHT;

			pixels.resize(static_cast<size_t>(thumb_w) * static_cast<size_t>(thumb_h) * 4);

			for (size_t i = 0; i < pixels.size(); i += 4)
			{
				pixels[i + 0] = 12;
				pixels[i + 1] = 12;
				pixels[i + 2] = 12;
				pixels[i + 3] = 255;
			}

			const i32 bounds_w = max_x - min_x;
			const i32 bounds_h = top + bottom;
			pen_x			   = (thumb_w - bounds_w) / 2 - min_x;
			const i32 baseline = (thumb_h - bounds_h) / 2 + top;

			for (char c : text)
			{
				if (FT_Load_Char(face, static_cast<FT_ULong>(c), FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0)
					continue;

				FT_GlyphSlot	 slot  = face->glyph;
				const FT_Bitmap& bmp   = slot->bitmap;
				const i32		 dst_x = pen_x + slot->bitmap_left;
				const i32		 dst_y = baseline - slot->bitmap_top;

				for (i32 y = 0; y < static_cast<i32>(bmp.rows); ++y)
				{
					const u8* row = bmp.pitch >= 0 ? bmp.buffer + y * bmp.pitch : bmp.buffer + (static_cast<i32>(bmp.rows) - 1 - y) * -bmp.pitch;

					for (i32 x = 0; x < static_cast<i32>(bmp.width); ++x)
					{
						const i32 px = dst_x + x;
						const i32 py = dst_y + y;

						if (px < 0 || py < 0 || px >= thumb_w || py >= thumb_h)
							continue;

						const u8 coverage = row[x];
						u8*		 dst	  = pixels.data() + (static_cast<size_t>(py) * static_cast<size_t>(thumb_w) + static_cast<size_t>(px)) * 4;
						dst[0]			  = static_cast<u8>((static_cast<u32>(dst[0]) * (255 - coverage) + 238u * coverage) / 255u);
						dst[1]			  = static_cast<u8>((static_cast<u32>(dst[1]) * (255 - coverage) + 238u * coverage) / 255u);
						dst[2]			  = static_cast<u8>((static_cast<u32>(dst[2]) * (255 - coverage) + 238u * coverage) / 255u);
					}
				}

				pen_x += static_cast<i32>(slot->advance.x >> 6);
			}

			FT_Done_Face(face);
			FT_Done_FreeType(library);
			return true;
		}
	}

	bool editor_asset_thumbnailer_t::generate_texture_thumbnail(const editor_asset_cook_context_t& context, vector_t<u8>& out_rgba256)
	{
		return fill_texture_thumbnail_from_path(context.source_full_path, out_rgba256);
	}

	bool editor_asset_thumbnailer_t::generate_font_thumbnail(const editor_asset_cook_context_t& context, vector_t<u8>& out_rgba256)
	{
		return fill_font_thumbnail_from_path(context.source_full_path, out_rgba256);
	}

	bool editor_asset_thumbnailer_t::generate_and_save_cpu_thumbnail(editor_asset_thumbnail_fn thumbnail_fn, const editor_asset_cook_context_t& context, sid_t thumbnail_guid, u64 fingerprint, const char* cache_dir)
	{
		if (thumbnail_fn == nullptr || thumbnail_guid == NULL_SID || cache_dir == nullptr || cache_dir[0] == '\0')
			return false;

		vector_t<u8> pixels = {};
		pixels.reserve(static_cast<size_t>(THUMBNAIL_WIDTH) * static_cast<size_t>(THUMBNAIL_HEIGHT) * 4);

		if (!thumbnail_fn(context, pixels) || pixels.empty())
			return false;

		return save_thumbnail(thumbnail_guid, fingerprint, {.data = pixels.data(), .size = pixels.size()}, context.asset_name, cache_dir);
	}

	bool editor_asset_thumbnailer_t::save_thumbnail(sid_t thumbnail_guid, u64 fingerprint, span_t<u8> pixels, const char* display_name, const char* cache_dir)
	{
		if (thumbnail_guid == NULL_SID || pixels.size == 0 || cache_dir == nullptr || cache_dir[0] == '\0')
			return false;

		const texture_cook_config_t config = {
			.size			  = vec2u16_t(THUMBNAIL_WIDTH, THUMBNAIL_HEIGHT),
			.compression	  = texture_compression_e::png,
			.generate_mipmaps = false,
			.is_linear		  = false,
			.use_streaming	  = false,
			.force_4_channels = true,
		};

		resource_header_t header  = {};
		ostream_t		  payload = {};

		if (!texture_cooker_t::cook_from_data(config, pixels, header, payload))
		{
			SFG_ERR("failed to cook thumbnail {0}", thumbnail_guid);
			return false;
		}

		header.fingerprint = make_thumbnail_fingerprint(fingerprint);

		char debug_name[128] = {};
		std::snprintf(debug_name, sizeof(debug_name), "thumb_%s", display_name != nullptr ? display_name : "");
		header.set_debug_name(debug_name);

		if (!file_system_t::ensure_directory(cache_dir))
		{
			SFG_ERR("failed to create asset cache directory {0}", cache_dir);
			return false;
		}

		char  guid_text[32] = {};
		char* guid_cur		= guid_text;

		if (!char_util::append_u64(guid_cur, guid_text + sizeof(guid_text), thumbnail_guid))
			SFG_ASSERT(false);

		string_t cache_path = cache_dir;

		if (!cache_path.empty() && cache_path.back() != '/' && cache_path.back() != '\\')
			cache_path += '/';

		cache_path += guid_text;
		cache_path += ".sfg_bin";

		ostream_t stream = header.make_stream(payload);

		if (!serializer_t::save_to_file_atomic(cache_path.c_str(), stream))
		{
			SFG_ERR("failed to save thumbnail {0}", cache_path.c_str());
			return false;
		}

		return true;
	}

#undef EDITOR_THUMBNAIL_FONT_PX
}
