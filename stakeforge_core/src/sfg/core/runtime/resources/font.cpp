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

#include "core/runtime/resources/font.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/engine/freetype_runtime.hpp"
#include "core/serialization/compression.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

namespace sfg
{
	bool font_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read font resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(file_stream.get_raw(), file_stream.get_size());
		istream_t payload = compressor_t::decompress(stream);

		if (payload.empty())
		{
			SFG_ERR("failed to decompress font payload: {0}", entry.hash);
			return false;
		}

		chunk_allocator_t& mem	= ctx.resource_manager.get_memory();
		font_runtime_t*	   font = mem.get<font_runtime_t>(entry.runtime);
		*font					= {};

		payload >> font->ttf_size;
		const u8* ttf_src = payload.get_data_current();

		font->ttf_chunk = mem.allocate_bytes(font->ttf_size, alignof(u8));
		u8* ttf_dst		= mem.get<u8>(font->ttf_chunk);

		SFG_MEMCPY(ttf_dst, ttf_src, font->ttf_size);
		font->ttf_data = ttf_dst;

		FT_Face	   face	   = nullptr;
		FT_Library library = static_cast<FT_Library>(freetype_runtime_t::get_library());

		if (FT_New_Memory_Face(library, font->ttf_data, static_cast<FT_Long>(font->ttf_size), 0, &face) != 0)
		{
			SFG_ERR("failed to create font face: {0}", entry.hash);
			mem.free(font->ttf_chunk);
			*font = {};
			return false;
		}

		font->face	  = face;
		font->face_id = entry.hash;
		font->ascent  = static_cast<i32>(face->ascender);
		font->descent = static_cast<i32>(face->descender);
		font->height  = static_cast<i32>(face->height);

		return true;
	}

	void font_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t& mem	= ctx.resource_manager.get_memory();
		font_runtime_t*	   font = mem.get<font_runtime_t>(entry.runtime);
		FT_Done_Face(static_cast<FT_Face>(font->face));
		mem.free(font->ttf_chunk);
		*font = {};
	}

	const resource_type_desc_t font_resource_desc = {
		.type				 = resource_type_e::font,
		.runtime_size		 = sizeof(font_runtime_t),
		.runtime_alignment	 = alignof(font_runtime_t),
		.internals_size		 = sizeof(font_internals_t),
		.internals_alignment = alignof(font_internals_t),
		.wire_magic			 = font_loader_t::WIRE_MAGIC,
		.wire_version		 = font_loader_t::WIRE_VERSION,
		.load				 = font_loader_t::load,
		.unload				 = font_loader_t::unload,
	};
}
