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

#include "core/runtime/resources/texture.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/texture_streamer.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/common/format.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"

namespace sfg
{
	void texture_mip_header_t::serialize(ostream_t& stream) const
	{
		stream << byte_offset << data_size << row_pitch << size << bpp;
	}

	void texture_mip_header_t::deserialize(istream_t& stream)
	{
		stream >> byte_offset >> data_size >> row_pitch >> size >> bpp;
	}

	void texture_header_t::serialize(ostream_t& stream) const
	{
		stream << average_color << texture_format << compression << size << bpp << mip_count << is_linear << use_streaming;
		for (u8 i = 0; i < texture_loader_t::MAX_MIPS; ++i)
			stream << mips[i];
	}

	void texture_header_t::deserialize(istream_t& stream)
	{
		stream >> average_color >> texture_format >> compression >> size >> bpp >> mip_count >> is_linear >> use_streaming;
		for (u8 i = 0; i < texture_loader_t::MAX_MIPS; ++i)
			stream >> mips[i];
	}

	namespace
	{
		static constexpr size_t TEXTURE_MIP_HEADER_WIRE_SIZE = sizeof(u32) * 3 + sizeof(u16) * 2 + sizeof(u8);
		static constexpr size_t TEXTURE_HEADER_WIRE_SIZE	 = sizeof(f32) * 4 + sizeof(u8) * 2 + sizeof(u16) * 2 + sizeof(u8) * 4 + TEXTURE_MIP_HEADER_WIRE_SIZE * texture_loader_t::MAX_MIPS;
		static constexpr u16	TEXTURE_PLACEHOLDER_SIZE	 = 4;

		void free_texture_runtime_mips(texture_runtime_t& runtime)
		{
			for (u8 i = 0; i < runtime.header.mip_count; ++i)
			{
				SFG_FREE(runtime.mips[i].pixels);
				runtime.mips[i].pixels = nullptr;
			}
		}

		u8 float_to_u8(f32 value)
		{
			const f32 clamped = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
			return static_cast<u8>(clamped * 255.0f + 0.5f);
		}

		texture_desc_t make_texture_desc(const texture_header_t& header, const char* debug_name)
		{
			texture_desc_t desc = {};
			desc.texture_format = header.texture_format;
			desc.size			= header.size;
			desc.flags			= texture_flags_e::tf_sampled | texture_flags_e::tf_transfer_dest | texture_flags_e::tf_is_2d;
			desc.mip_levels		= header.mip_count;
			desc.array_length	= 1;
			desc.samples		= 1;
			desc.set_name(debug_name);
			return desc;
		}

		u32 calculate_texture_staging_size(const texture_header_t& header, const texture_buffer_t* mips)
		{
			u32 staging_size = 0;
			for (u8 i = 0; i < header.mip_count; ++i)
			{
				const texture_buffer_t& b = mips[i];
				staging_size			  = gfx_backend_t::align_texture_size(staging_size);
				staging_size += gfx_backend_t::align_texture_size_pitch(b.row_pitch) * format_get_row_count(header.texture_format, b.size.y);
			}
			return gfx_backend_t::align_texture_size(staging_size);
		}

		resource_desc_t make_texture_staging_desc(const texture_header_t& header, const texture_buffer_t* mips)
		{
			resource_desc_t desc = {};
			desc.size			 = calculate_texture_staging_size(header, mips);
			desc.flags			 = resource_flags_e::rf_cpu_visible;
			desc.set_name("texture_upload_staging");
			return desc;
		}

		bool enqueue_texture_placeholder_create_and_upload(resource_entry_t& entry, chunk_allocator_t& mem, const texture_header_t& header, texture_internals_t& internals)
		{
			texture_buffer_t placeholder = {};
			placeholder.bpp				 = 4;
			placeholder.size			 = vec2u16_t(TEXTURE_PLACEHOLDER_SIZE, TEXTURE_PLACEHOLDER_SIZE);
			placeholder.row_pitch		 = TEXTURE_PLACEHOLDER_SIZE * placeholder.bpp;
			placeholder.data_size		 = placeholder.row_pitch * TEXTURE_PLACEHOLDER_SIZE;
			placeholder.pixels			 = static_cast<u8*>(SFG_MALLOC(placeholder.data_size));
			if (placeholder.pixels == nullptr)
			{
				SFG_ERR("failed to allocate texture placeholder pixels: {0}", entry.hash);
				return false;
			}

			const u8 color[4] = {
				float_to_u8(header.average_color.x),
				float_to_u8(header.average_color.y),
				float_to_u8(header.average_color.z),
				float_to_u8(header.average_color.w),
			};
			for (u32 i = 0; i < TEXTURE_PLACEHOLDER_SIZE * TEXTURE_PLACEHOLDER_SIZE; ++i)
				SFG_MEMCPY(placeholder.pixels + static_cast<size_t>(i) * placeholder.bpp, color, placeholder.bpp);

			texture_header_t placeholder_header = header;
			placeholder_header.texture_format	= header.is_linear ? format_e::r8g8b8a8_unorm : format_e::r8g8b8a8_srgb;
			placeholder_header.size				= placeholder.size;
			placeholder_header.bpp				= placeholder.bpp;
			placeholder_header.mip_count		= 1;

			const texture_desc_t  desc		   = make_texture_desc(placeholder_header, mem.get_text(entry.debug_name));
			const resource_desc_t staging_desc = make_texture_staging_desc(placeholder_header, &placeholder);

			render_resources_t& render_resources   = render_resources_t::get();
			internals.texture					   = render_resources.enqueue_create_texture(desc);
			const render_resource_handle_t staging = render_resources.enqueue_create_resource(staging_desc);
			render_resources.enqueue_texture_upload({
				.mips			   = {.data = &placeholder, .size = 1},
				.texture		   = internals.texture,
				.staging		   = staging,
				.target_states	   = resource_state_ps_resource,
				.destination_slice = 0,
				.ownership		   = texture_data_ownership_e::c_free,
			});
			render_resources.release_resource(staging);

			return true;
		}

		bool enqueue_texture_create_and_upload(resource_entry_t& entry, chunk_allocator_t& mem, const texture_header_t& header, texture_buffer_t* mips, texture_internals_t& internals)
		{
			const texture_desc_t  desc		   = make_texture_desc(header, mem.get_text(entry.debug_name));
			const resource_desc_t staging_desc = make_texture_staging_desc(header, mips);

			render_resources_t& render_resources   = render_resources_t::get();
			internals.texture					   = render_resources.enqueue_create_texture(desc);
			const render_resource_handle_t staging = render_resources.enqueue_create_resource(staging_desc);
			render_resources.enqueue_texture_upload({
				.mips			   = {.data = mips, .size = header.mip_count},
				.texture		   = internals.texture,
				.staging		   = staging,
				.target_states	   = resource_state_ps_resource,
				.destination_slice = 0,
				.ownership		   = texture_data_ownership_e::c_free,
			});
			render_resources.release_resource(staging);

			return true;
		}

	}

	bool texture_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t header_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, TEXTURE_HEADER_WIRE_SIZE, header_stream))
		{
			SFG_ERR("failed to read texture header: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(header_stream.get_raw(), header_stream.get_size());

		chunk_allocator_t&	 mem	   = ctx.resource_manager.get_memory();
		texture_runtime_t*	 runtime   = mem.get<texture_runtime_t>(entry.runtime);
		texture_internals_t* internals = mem.get<texture_internals_t>(entry.internals);
		*runtime					   = {};
		*internals					   = {};

		stream >> runtime->header;

		SFG_ASSERT(runtime->header.mip_count <= MAX_MIPS);

		for (u8 i = 0; i < runtime->header.mip_count; ++i)
		{
			const texture_mip_header_t& mip = runtime->header.mips[i];
			runtime->runtime_size_bytes += format_get_data_size(runtime->header.texture_format, mip.size.x, mip.size.y);
		}

		if (runtime->header.use_streaming == 0)
		{
			texture_stream_result_t result = texture_streamer_t::load_result(entry.hash, entry.fingerprint, rfs, payload_offset);

			if (!result.success)
			{
				texture_streamer_t::release_result(result);
				return false;
			}

			if (!enqueue_texture_create_and_upload(entry, mem, result.header, result.mips, *internals))
			{
				texture_streamer_t::release_result(result);
				return false;
			}

			runtime->header	   = result.header;
			runtime->residency = texture_residency_e::resident;

			for (u8 i = 0; i < result.header.mip_count; ++i)
				result.mips[i].pixels = nullptr;

			return true;
		}

		if (!enqueue_texture_placeholder_create_and_upload(entry, mem, runtime->header, *internals))
			return false;

		runtime->residency = texture_residency_e::streaming;
		ctx.resource_manager.get_texture_streamer().enqueue(entry, payload_offset);

		return true;
	}

	void texture_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	 mem	   = ctx.resource_manager.get_memory();
		texture_runtime_t*	 runtime   = mem.get<texture_runtime_t>(entry.runtime);
		texture_internals_t* internals = mem.get<texture_internals_t>(entry.internals);

		free_texture_runtime_mips(*runtime);
		render_resources_t::get().release_texture(internals->texture);

		*internals = {};
	}

	const resource_type_desc_t texture_resource_desc = {
		.type				 = resource_type_e::texture,
		.runtime_size		 = sizeof(texture_runtime_t),
		.runtime_alignment	 = alignof(texture_runtime_t),
		.internals_size		 = sizeof(texture_internals_t),
		.internals_alignment = alignof(texture_internals_t),
		.wire_magic			 = texture_loader_t::WIRE_MAGIC,
		.wire_version		 = texture_loader_t::WIRE_VERSION,
		.load				 = texture_loader_t::load,
		.unload				 = texture_loader_t::unload,
	};

}
