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

#include "core/runtime/resources/audio.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"

#include "core/audio/audio_engine.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"

namespace sfg
{
	void audio_header_t::serialize(ostream_t& stream) const
	{
		stream << frame_count << payload_size << sample_rate << channels << storage << encoding << sample_format;
	}

	void audio_header_t::deserialize(istream_t& stream)
	{
		stream >> frame_count >> payload_size >> sample_rate >> channels >> storage >> encoding >> sample_format;
	}

	bool audio_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t header_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, HEADER_WIRE_SIZE, header_stream))
		{
			SFG_ERR("failed to read audio header: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};
		stream.open(header_stream.get_raw(), header_stream.get_size());

		chunk_allocator_t& mem		 = ctx.resource_manager.get_memory();
		audio_runtime_t*   runtime	 = mem.get<audio_runtime_t>(entry.runtime);
		audio_internals_t* internals = mem.get<audio_internals_t>(entry.internals);
		*runtime					 = {};
		*internals					 = {};

		stream >> runtime->header;
		runtime->payload_offset = payload_offset + HEADER_WIRE_SIZE;

		if (runtime->header.storage == audio_storage_e::streamed)
			return true;

		ostream_t payload = {};

		if (!rfs.read_resource(entry.hash, runtime->payload_offset, static_cast<size_t>(runtime->header.payload_size), payload))
		{
			SFG_ERR("failed to read resident audio payload: {0}", entry.hash);
			return false;
		}

		internals->resident_data = mem.allocate_bytes(payload.get_size(), alignof(i16));
		u8* resident_data		 = mem.get<u8>(internals->resident_data);
		SFG_MEMCPY(resident_data, payload.get_raw(), payload.get_size());
		runtime->resident_data = resident_data;

		return true;
	}

	void audio_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		if (audio_engine_t::get().is_init())
			audio_engine_t::get().destroy_voices_for_resource(entry.hash);

		chunk_allocator_t& mem		 = ctx.resource_manager.get_memory();
		audio_runtime_t*   runtime	 = mem.get<audio_runtime_t>(entry.runtime);
		audio_internals_t* internals = mem.get<audio_internals_t>(entry.internals);

		if (internals->resident_data)
			mem.free(internals->resident_data);

		*runtime   = {};
		*internals = {};
	}

	const resource_type_desc_t audio_resource_desc = {
		.type				 = resource_type_e::audio,
		.runtime_size		 = sizeof(audio_runtime_t),
		.runtime_alignment	 = alignof(audio_runtime_t),
		.internals_size		 = sizeof(audio_internals_t),
		.internals_alignment = alignof(audio_internals_t),
		.wire_magic			 = audio_loader_t::WIRE_MAGIC,
		.wire_version		 = audio_loader_t::WIRE_VERSION,
		.load				 = audio_loader_t::load,
		.unload				 = audio_loader_t::unload,
	};
}
