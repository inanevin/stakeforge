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

#include "core/runtime/resources/sequence.hpp"

#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"

namespace sfg
{
	static_assert(std::is_trivially_copyable_v<sequence_slot_t>);
	static_assert(std::is_trivially_copyable_v<sequence_track_runtime_t>);
	static_assert(std::is_trivially_copyable_v<sequence_key_t>);
	static_assert(std::is_trivially_copyable_v<sequence_camera_cut_t>);
	static_assert(std::is_trivially_copyable_v<sequence_event_t>);

	u16 sequence_runtime_t::find_slot_index(sid_t slot_id) const
	{
		if (slot_id == NULL_SID || slot_count == 0)
			return UINT16_MAX;

		SFG_ASSERT(slots != nullptr);

		for (u32 i = 0; i < slot_count; ++i)
		{
			if (slots[i].slot_id == slot_id)
				return static_cast<u16>(i);
		}

		return UINT16_MAX;
	}

	bool sequence_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read sequence resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};
		stream.open(file_stream.get_raw(), file_stream.get_size());

		return load_runtime(entry, ctx, stream);
	}

	bool sequence_loader_t::load_runtime(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream)
	{
		constexpr size_t metadata_size = 5 * sizeof(u32) + 2 * sizeof(f32);

		if (stream.get_size() - stream.tellg() < metadata_size)
		{
			SFG_ERR("sequence metadata is incomplete: {0}", entry.hash);
			return false;
		}

		u32 slot_count		 = 0;
		u32 track_count		 = 0;
		u32 key_count		 = 0;
		u32 camera_cut_count = 0;
		u32 event_count		 = 0;
		f32 duration		 = 0.0f;
		f32 fps				 = 30.0f;

		stream >> slot_count;
		stream >> track_count;
		stream >> key_count;
		stream >> camera_cut_count;
		stream >> event_count;
		stream >> duration;
		stream >> fps;

		const size_t table_bytes = sizeof(sequence_slot_t) * slot_count + sizeof(sequence_track_runtime_t) * track_count + sizeof(sequence_key_t) * key_count + sizeof(sequence_camera_cut_t) * camera_cut_count + sizeof(sequence_event_t) * event_count;

		if (slot_count > UINT16_MAX || table_bytes != stream.get_size() - stream.tellg())
		{
			SFG_ERR("sequence table sizes do not match the payload: {0}", entry.hash);
			return false;
		}

		chunk_allocator_t&	memory	= ctx.resource_manager.get_memory();
		sequence_runtime_t* runtime = memory.get<sequence_runtime_t>(entry.runtime);
		*runtime					= {};
		runtime->slot_count			= slot_count;
		runtime->track_count		= track_count;
		runtime->key_count			= key_count;
		runtime->camera_cut_count	= camera_cut_count;
		runtime->event_count		= event_count;
		runtime->duration			= duration;
		runtime->fps				= fps;

		if (slot_count > 0)
		{
			sequence_slot_t* slots = nullptr;
			runtime->slots_chunk   = memory.allocate<sequence_slot_t>(slot_count, slots);
			runtime->slots		   = slots;
			stream.read_to_raw(reinterpret_cast<u8*>(slots), sizeof(sequence_slot_t) * slot_count);
		}

		if (track_count > 0)
		{
			sequence_track_runtime_t* tracks = nullptr;
			runtime->tracks_chunk			 = memory.allocate<sequence_track_runtime_t>(track_count, tracks);
			runtime->tracks					 = tracks;
			stream.read_to_raw(reinterpret_cast<u8*>(tracks), sizeof(sequence_track_runtime_t) * track_count);
		}

		if (key_count > 0)
		{
			sequence_key_t* keys = nullptr;
			runtime->keys_chunk	 = memory.allocate<sequence_key_t>(key_count, keys);
			runtime->keys		 = keys;
			stream.read_to_raw(reinterpret_cast<u8*>(keys), sizeof(sequence_key_t) * key_count);
		}

		if (camera_cut_count > 0)
		{
			sequence_camera_cut_t* camera_cuts = nullptr;
			runtime->camera_cuts_chunk		   = memory.allocate<sequence_camera_cut_t>(camera_cut_count, camera_cuts);
			runtime->camera_cuts			   = camera_cuts;
			stream.read_to_raw(reinterpret_cast<u8*>(camera_cuts), sizeof(sequence_camera_cut_t) * camera_cut_count);
		}

		if (event_count > 0)
		{
			sequence_event_t* events = nullptr;
			runtime->events_chunk	 = memory.allocate<sequence_event_t>(event_count, events);
			runtime->events			 = events;
			stream.read_to_raw(reinterpret_cast<u8*>(events), sizeof(sequence_event_t) * event_count);
		}

		return true;
	}

	void sequence_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	memory	= ctx.resource_manager.get_memory();
		sequence_runtime_t* runtime = memory.get<sequence_runtime_t>(entry.runtime);

		if (runtime->slot_count > 0)
			memory.free(runtime->slots_chunk);

		if (runtime->track_count > 0)
			memory.free(runtime->tracks_chunk);

		if (runtime->key_count > 0)
			memory.free(runtime->keys_chunk);

		if (runtime->camera_cut_count > 0)
			memory.free(runtime->camera_cuts_chunk);

		if (runtime->event_count > 0)
			memory.free(runtime->events_chunk);

		*runtime = {};
	}

	const resource_type_desc_t sequence_resource_desc = {
		.type				 = resource_type_e::sequence,
		.runtime_size		 = sizeof(sequence_runtime_t),
		.runtime_alignment	 = alignof(sequence_runtime_t),
		.internals_size		 = sizeof(sequence_internals_t),
		.internals_alignment = alignof(sequence_internals_t),
		.wire_magic			 = sequence_loader_t::WIRE_MAGIC,
		.wire_version		 = sequence_loader_t::WIRE_VERSION,
		.load				 = sequence_loader_t::load,
		.runtime_load		 = sequence_loader_t::load_runtime,
		.unload				 = sequence_loader_t::unload,
	};
}
