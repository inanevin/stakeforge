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

#include "core/runtime/resources/sequence_cook.hpp"

#include "core/common/hashing.hpp"
#include "core/data/ostream.hpp"
#include "core/data/vector.hpp"
#include "core/io/log.hpp"
#include "core/math/math.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/resources/sequence.hpp"
#include "core/runtime/resources/sequence_def.hpp"

namespace sfg
{
	bool sequence_cooker_t::cook_from_def(const sequence_def_t& def, resource_header_t& out_header, ostream_t& stream, span_t<const u8> solo)
	{
		if (def.slots.size() > UINT16_MAX)
		{
			SFG_ERR("sequence slot count exceeds u16 limit: {0}", def.slots.size());
			return false;
		}

		vector_t<sequence_slot_t> slots = def.slots;

		for (sequence_slot_t& slot : slots)
		{
			if (slot.slot_id == NULL_SID && slot.name[0] != '\0')
				slot.slot_id = hashing_t::to_sid(static_cast<const char*>(slot.name));
		}

		size_t total_keys = 0;

		for (const sequence_track_def_t& track : def.tracks)
			total_keys += track.keys.size();

		vector_t<sequence_track_runtime_t> runtime_tracks = {};
		vector_t<sequence_key_t>		   flat_keys	  = {};
		runtime_tracks.reserve(def.tracks.size());
		flat_keys.reserve(total_keys);

		vector_t<resource_dependency_t> dependencies = {};

		const bool any_solo = std::find(solo.begin(), solo.end(), 1u) != solo.end();

		for (const sequence_track_def_t& track_def : def.tracks)
		{
			const u32 key_offset = static_cast<u32>(flat_keys.size());
			const u32 key_count	 = static_cast<u32>(track_def.keys.size());

			const resource_type_e type = track_def.get_resource_type();

			for (const sequence_key_t& key : track_def.keys)
			{
				flat_keys.push_back(key);

				if (type == resource_type_e::invalid || key.raw_value == NULL_RESOURCE_HANDLE)
					continue;

				const auto it = std::find_if(dependencies.begin(), dependencies.end(), [&](const resource_dependency_t& dep) { return dep.handle == key.raw_value && dep.type == type; });

				if (it == dependencies.end())
					dependencies.push_back({.handle = key.raw_value, .type = type});
			}

			if (key_count > 1)
			{
				const auto begin_it = flat_keys.begin() + static_cast<ptrdiff_t>(key_offset);
				const auto end_it	= begin_it + static_cast<ptrdiff_t>(key_count);
				std::stable_sort(begin_it, end_it, [](const sequence_key_t& left, const sequence_key_t& right) { return left.time < right.time; });
			}

			sequence_track_runtime_t runtime_track{
				.component_type_id	  = track_def.component_type_id,
				.resource_sub_type_id = track_def.resource_sub_type_id,
				.key_offset			  = key_offset,
				.key_count			  = key_count,
				.slot_index			  = track_def.slot_index,
				.field_path_depth	  = math::min(track_def.field_path_depth, static_cast<u8>(SEQUENCE_MAX_FIELD_PATH_DEPTH)),
				.kind				  = track_def.kind,
				.value_type			  = track_def.value_type,
				.muted				  = any_solo ? (runtime_tracks.size() >= solo.size || solo.data[runtime_tracks.size()] == 0) : track_def.muted,
				.use_spline			  = track_def.use_spline,
			};

			SFG_MEMCPY(runtime_track.field_path, track_def.field_path, sizeof(runtime_track.field_path));
			runtime_tracks.push_back(runtime_track);
		}

		vector_t<sequence_camera_cut_t> camera_cuts = def.camera_cuts;
		std::stable_sort(camera_cuts.begin(), camera_cuts.end(), [](const sequence_camera_cut_t& left, const sequence_camera_cut_t& right) { return left.time < right.time; });

		vector_t<sequence_event_t> events = def.events;

		for (sequence_event_t& ev : events)
		{
			if (ev.event_id == NULL_SID && ev.name[0] != '\0')
				ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
		}

		std::stable_sort(events.begin(), events.end(), [](const sequence_event_t& left, const sequence_event_t& right) { return left.time < right.time; });

		const u32 slot_count	   = static_cast<u32>(slots.size());
		const u32 track_count	   = static_cast<u32>(runtime_tracks.size());
		const u32 key_count		   = static_cast<u32>(flat_keys.size());
		const u32 camera_cut_count = static_cast<u32>(camera_cuts.size());
		const u32 event_count	   = static_cast<u32>(events.size());
		const f32 duration		   = math::max(def.duration, 0.0f);
		const f32 fps			   = math::max(def.fps, 1.0f);

		out_header = {
			.type	 = resource_type_e::sequence,
			.magic	 = sequence_loader_t::WIRE_MAGIC,
			.version = sequence_loader_t::WIRE_VERSION,
		};

		out_header.dependency_count = static_cast<u32>(dependencies.size());

		for (const resource_dependency_t& dependency : dependencies)
			stream << dependency;

		stream << slot_count;
		stream << track_count;
		stream << key_count;
		stream << camera_cut_count;
		stream << event_count;
		stream << duration;
		stream << fps;

		if (slot_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(slots.data()), sizeof(sequence_slot_t) * slot_count);

		if (track_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(runtime_tracks.data()), sizeof(sequence_track_runtime_t) * track_count);

		if (key_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(flat_keys.data()), sizeof(sequence_key_t) * key_count);

		if (camera_cut_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(camera_cuts.data()), sizeof(sequence_camera_cut_t) * camera_cut_count);

		if (event_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(events.data()), sizeof(sequence_event_t) * event_count);

		return true;
	}
}
