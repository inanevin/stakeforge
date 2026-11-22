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

#include "core/runtime/resources/sprite.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"

#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/common/format.hpp"
#include "core/gfx/common/texture_buffer.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/serialization/compression.hpp"
#include "core/vendor/stb/stb_image.h"

namespace sfg
{
	void sprite_header_t::serialize(ostream_t& stream) const
	{
		stream << size << cell_size << padding << data_size << row_count << column_count << compression << is_linear;
	}

	void sprite_header_t::deserialize(istream_t& stream)
	{
		stream >> size >> cell_size >> padding >> data_size >> row_count >> column_count >> compression >> is_linear;
	}

	bool sprite_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t payload_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, payload_stream))
		{
			SFG_ERR("failed to read sprite resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(payload_stream.get_raw(), payload_stream.get_size());

		chunk_allocator_t&	mem		  = ctx.resource_manager.get_memory();
		sprite_runtime_t*	runtime	  = mem.get<sprite_runtime_t>(entry.runtime);
		sprite_internals_t* internals = mem.get<sprite_internals_t>(entry.internals);
		*runtime					  = {};
		*internals					  = {};

		stream >> runtime->header;

		texture_buffer_t mip	= {};
		format_e		 format = format_e::undefined;

		if (runtime->header.compression == texture_compression_e::png)
		{
			int		 decoded_width	  = 0;
			int		 decoded_height	  = 0;
			int		 decoded_channels = 0;
			stbi_uc* decoded		  = stbi_load_from_memory(stream.get_data_current(), static_cast<int>(runtime->header.data_size), &decoded_width, &decoded_height, &decoded_channels, 4);

			if (decoded == nullptr)
			{
				SFG_ERR("failed to decode PNG sprite: {0}", entry.hash);
				return false;
			}

			mip.bpp		  = 4;
			mip.size	  = runtime->header.size;
			mip.row_pitch = static_cast<u32>(mip.size.x) * 4;
			mip.data_size = mip.row_pitch * static_cast<u32>(mip.size.y);
			mip.pixels	  = static_cast<u8*>(SFG_MALLOC(mip.data_size));

			if (mip.pixels == nullptr)
			{
				SFG_ERR("failed to allocate PNG sprite pixels: {0}", entry.hash);
				stbi_image_free(decoded);
				return false;
			}

			SFG_MEMCPY(mip.pixels, decoded, mip.data_size);
			stbi_image_free(decoded);
			format = runtime->header.is_linear ? format_e::r8g8b8a8_unorm : format_e::r8g8b8a8_srgb;
		}
		else
		{
			istream_t encoded = {};
			encoded.open(stream.get_data_current(), runtime->header.data_size);
			istream_t decoded = compressor_t::decompress(encoded);
			if (decoded.empty())
			{
				SFG_ERR("failed to decompress sprite: {0}", entry.hash);
				return false;
			}

			const bool block = runtime->header.compression == texture_compression_e::block;
			format			 = runtime->header.is_linear ? format_e::r8g8b8a8_unorm : format_e::r8g8b8a8_srgb;
			if (block)
				format = runtime->header.is_linear ? format_e::bc7_block_unorm : format_e::bc7_block_srgb;
			mip.bpp		  = block ? 0 : 4;
			mip.size	  = runtime->header.size;
			mip.row_pitch = format_get_row_pitch(format, mip.size.x);
			mip.data_size = format_get_data_size(format, mip.size.x, mip.size.y);
			mip.pixels	  = static_cast<u8*>(SFG_MALLOC(mip.data_size));
			if (mip.pixels == nullptr)
			{
				SFG_ERR("failed to allocate sprite pixels: {0}", entry.hash);
				return false;
			}
			SFG_MEMCPY(mip.pixels, decoded.get_raw(), mip.data_size);
		}

		texture_desc_t texture_desc = {};
		texture_desc.texture_format = format;
		texture_desc.size			= runtime->header.size;
		texture_desc.flags			= texture_flags::tf_sampled | texture_flags::tf_transfer_dest | texture_flags::tf_is_2d;
		texture_desc.mip_levels		= 1;
		texture_desc.array_length	= 1;
		texture_desc.samples		= 1;
		texture_desc.set_name(mem.get_text(entry.debug_name));

		resource_desc_t staging_desc = {};
		staging_desc.size			 = gfx_backend::align_texture_size(gfx_backend::align_texture_size_pitch(mip.row_pitch) * format_get_row_count(format, mip.size.y));
		staging_desc.flags			 = resource_flags::rf_cpu_visible;
		staging_desc.set_name("sprite_upload_staging");

		internals->texture					   = render_resources_t::get().enqueue_create_texture(texture_desc);
		const render_resource_handle_t staging = render_resources_t::get().enqueue_create_resource(staging_desc);

		render_resources_t::get().enqueue_texture_upload({
			.mips			   = {.data = &mip, .size = 1},
			.texture		   = internals->texture,
			.staging		   = staging,
			.target_states	   = resource_state_ps_resource,
			.destination_slice = 0,
			.ownership		   = texture_data_ownership_e::c_free,
		});
		render_resources_t::get().release_resource(staging);
		mip.pixels = nullptr;

		const vec2f_t inv_size = {
			1.0f / static_cast<f32>(runtime->header.size.x),
			1.0f / static_cast<f32>(runtime->header.size.y),
		};
		runtime->uv_size = {
			static_cast<f32>(runtime->header.cell_size.x) * inv_size.x,
			static_cast<f32>(runtime->header.cell_size.y) * inv_size.y,
		};
		runtime->uv_stride = {
			static_cast<f32>(runtime->header.cell_size.x + runtime->header.padding.x) * inv_size.x,
			static_cast<f32>(runtime->header.cell_size.y + runtime->header.padding.y) * inv_size.y,
		};

		return true;
	}

	void sprite_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	mem		  = ctx.resource_manager.get_memory();
		sprite_internals_t* internals = mem.get<sprite_internals_t>(entry.internals);

		render_resources_t::get().release_texture(internals->texture);

		*internals = {};
	}

	const resource_type_desc_t sprite_resource_desc = {
		.type				 = resource_type_e::sprite,
		.runtime_size		 = sizeof(sprite_runtime_t),
		.runtime_alignment	 = alignof(sprite_runtime_t),
		.internals_size		 = sizeof(sprite_internals_t),
		.internals_alignment = alignof(sprite_internals_t),
		.wire_magic			 = sprite_loader_t::WIRE_MAGIC,
		.wire_version		 = sprite_loader_t::WIRE_VERSION,
		.load				 = sprite_loader_t::load,
		.unload				 = sprite_loader_t::unload,
	};
}
