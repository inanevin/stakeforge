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

#include "core/runtime/resources/animation.hpp"
#include "core/runtime/resources/animation_def.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/common/hashing.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"
#include "core/math/math.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/memory/bump_allocator.hpp"
#include "core/serialization/compression.hpp"

namespace sfg
{
	bool animation_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read animation resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(file_stream.get_raw(), file_stream.get_size());
		istream_t payload = compressor_t::decompress(stream);

		if (payload.empty())
		{
			SFG_ERR("failed to decompress animation payload: {0}", entry.hash);
			return false;
		}

		chunk_allocator_t&	 memory		= ctx.resource_manager.get_memory();
		animation_runtime_t* runtime	= memory.get<animation_runtime_t>(entry.runtime);
		animation_def_t		 definition = {};

		*runtime = {};

		if (!reflection_registry_t::get().type_from_stream(type_id_t<animation_def_t>::value, &definition, nullptr, payload))
		{
			SFG_ERR("failed to deserialize animation definition: {0}", entry.hash);
			return false;
		}

		size_t storage_size = 0;

		const auto measure_channels = [&storage_size]<typename runtime_channel_t>(const auto& channels) {
			if (!channels.empty())
				storage_size = (ALIGN_UP(storage_size, alignof(runtime_channel_t))) + channels.size() * sizeof(runtime_channel_t);

			for (const auto& channel : channels)
			{
				if (!channel.keyframes.empty())
					storage_size = (ALIGN_UP(storage_size, alignof(std::remove_cvref_t<decltype(channel.keyframes[0])>))) + channel.keyframes.size() * sizeof(channel.keyframes[0]);

				if (!channel.keyframes_spline.empty())
					storage_size = (ALIGN_UP(storage_size, alignof(std::remove_cvref_t<decltype(channel.keyframes_spline[0])>))) + channel.keyframes_spline.size() * sizeof(channel.keyframes_spline[0]);
			}
		};

		measure_channels.operator()<animation_channel_v3_runtime_t>(definition.position_channels);
		measure_channels.operator()<animation_channel_q_runtime_t>(definition.rotation_channels);
		measure_channels.operator()<animation_channel_v3_runtime_t>(definition.scale_channels);

		runtime->preview_skeleton = definition.preview_skeleton;
		runtime->duration		  = definition.duration;

		runtime->event_count = static_cast<u32>(definition.event_count);

		for (u32 index = 0; index < runtime->event_count; ++index)
		{
			const animation_event_def_t& event = definition.events[index];

			runtime->events[index] = {.name_hash = TO_SID(static_cast<const char*>(event.name)), .time = static_cast<u32>(math::round(event.time * ANIMATION_TICKS_PER_SECOND))};
		}

		std::sort(runtime->events, runtime->events + runtime->event_count, [](const animation_event_t& a, const animation_event_t& b) { return a.time < b.time; });

		if (storage_size == 0)
			return true;

		runtime->data = memory.allocate_bytes(storage_size, alignof(std::max_align_t));

		if (!runtime->data)
		{
			SFG_ERR("failed to allocate animation channels: {0}", entry.hash);
			return false;
		}

		bump_allocator_t storage = {};

		storage.init(memory.get<u8>(runtime->data), storage_size);

		const auto load_channels = [&storage, runtime]<typename runtime_channel_t>(const auto& channels) {
			runtime_channel_t* output = storage.allocate<runtime_channel_t>(channels.size());

			for (u32 index = 0; index < channels.size(); ++index)
			{
				const auto& source	  = channels[index];
				using keyframe_t	  = std::remove_cvref_t<decltype(source.keyframes[0])>;
				using spline_t		  = std::remove_cvref_t<decltype(source.keyframes_spline[0])>;
				keyframe_t* keyframes = storage.allocate<keyframe_t>(source.keyframes.size());
				spline_t*	splines	  = storage.allocate<spline_t>(source.keyframes_spline.size());

				if (!source.keyframes.empty())
					SFG_MEMCPY(keyframes, source.keyframes.data(), source.keyframes.size() * sizeof(keyframe_t));

				if (!source.keyframes_spline.empty())
					SFG_MEMCPY(splines, source.keyframes_spline.data(), source.keyframes_spline.size() * sizeof(spline_t));

				const u32 required			  = static_cast<u32>(source.node_index) + 1u;
				runtime->required_joint_count = std::max(runtime->required_joint_count, required);

				output[index] = {
					.keyframes		  = keyframes,
					.keyframes_spline = splines,
					.keyframe_count	  = static_cast<u32>(source.keyframes.size()),
					.spline_count	  = static_cast<u32>(source.keyframes_spline.size()),
					.node_index		  = source.node_index,
					.interpolation	  = source.interpolation,
				};
			}

			return output;
		};

		runtime->position_channels = load_channels.operator()<animation_channel_v3_runtime_t>(definition.position_channels);
		runtime->rotation_channels = load_channels.operator()<animation_channel_q_runtime_t>(definition.rotation_channels);
		runtime->scale_channels	   = load_channels.operator()<animation_channel_v3_runtime_t>(definition.scale_channels);
		runtime->position_count	   = static_cast<u32>(definition.position_channels.size());
		runtime->rotation_count	   = static_cast<u32>(definition.rotation_channels.size());
		runtime->scale_count	   = static_cast<u32>(definition.scale_channels.size());

		storage.uninit();

		return true;
	}

	void animation_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	 memory	 = ctx.resource_manager.get_memory();
		animation_runtime_t* runtime = memory.get<animation_runtime_t>(entry.runtime);

		if (runtime->data)
			memory.free(runtime->data);

		*runtime = {};
	}

	const resource_type_desc_t animation_resource_desc = {
		.type				 = resource_type_e::animation,
		.runtime_size		 = sizeof(animation_runtime_t),
		.runtime_alignment	 = alignof(animation_runtime_t),
		.internals_size		 = sizeof(animation_internals_t),
		.internals_alignment = alignof(animation_internals_t),
		.wire_magic			 = animation_loader_t::WIRE_MAGIC,
		.wire_version		 = animation_loader_t::WIRE_VERSION,
		.load				 = animation_loader_t::load,
		.unload				 = animation_loader_t::unload,
	};
}
