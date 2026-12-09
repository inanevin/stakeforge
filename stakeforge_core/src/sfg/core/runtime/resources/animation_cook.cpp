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

#include "core/runtime/resources/animation_cook.hpp"

#include "core/runtime/resources/animation.hpp"
#include "core/runtime/resources/animation_def.hpp"
#include "core/common/hashing.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/serialization/compression.hpp"
#include "core/serialization/serialization.hpp"

namespace sfg
{
#define ANIMATION_DEF_BLOB_MAGIC make_resource_wire_magic('A', 'D', 'E', 'F')
#define ANIMATION_RAW_BLOB_MAGIC make_resource_wire_magic('S', 'A', 'N', 'M')

	animation_cook_config_reflection_t g_reflect_animation_cook_config = {};

	namespace
	{
		template <typename channel_t, typename kf_t, typename spline_kf_t> void write_raw_channels(const vector_t<channel_t>& channels, ostream_t& stream)
		{
			const u32 channel_count = static_cast<u32>(channels.size());
			stream << channel_count;

			for (const channel_t& channel : channels)
			{
				const u32 kf_count		  = static_cast<u32>(channel.keyframes.size());
				const u32 spline_kf_count = static_cast<u32>(channel.keyframes_spline.size());

				stream << channel.node_index << static_cast<u8>(channel.interpolation) << kf_count << spline_kf_count;

				if (kf_count != 0)
					stream.write_raw(reinterpret_cast<const u8*>(channel.keyframes.data()), channel.keyframes.size() * sizeof(kf_t));

				if (spline_kf_count != 0)
					stream.write_raw(reinterpret_cast<const u8*>(channel.keyframes_spline.data()), channel.keyframes_spline.size() * sizeof(spline_kf_t));
			}
		}

		template <typename channel_t, typename kf_t, typename spline_kf_t> bool read_raw_channels(istream_t& stream, vector_t<channel_t>& out_channels)
		{
			if (stream.get_size() - stream.tellg() < sizeof(u32))
				return false;

			u32 channel_count = 0;
			stream >> channel_count;
			out_channels.resize(channel_count);

			for (u32 i = 0; i < channel_count; ++i)
			{
				if (stream.get_size() - stream.tellg() < sizeof(i32) + sizeof(u8) + sizeof(u32) * 2)
					return false;

				channel_t& channel		   = out_channels[i];
				u8		   interp_raw	   = 0;
				u32		   kf_count		   = 0;
				u32		   spline_kf_count = 0;

				stream >> channel.node_index >> interp_raw >> kf_count >> spline_kf_count;
				channel.interpolation = static_cast<animation_interpolation_e>(interp_raw);

				const size_t kf_bytes		 = static_cast<size_t>(kf_count) * sizeof(kf_t);
				const size_t spline_kf_bytes = static_cast<size_t>(spline_kf_count) * sizeof(spline_kf_t);

				if (stream.get_size() - stream.tellg() < kf_bytes + spline_kf_bytes)
					return false;

				channel.keyframes.resize(kf_count);
				channel.keyframes_spline.resize(spline_kf_count);

				if (kf_bytes != 0)
					stream.read_to_raw(reinterpret_cast<u8*>(channel.keyframes.data()), kf_bytes);

				if (spline_kf_bytes != 0)
					stream.read_to_raw(reinterpret_cast<u8*>(channel.keyframes_spline.data()), spline_kf_bytes);
			}

			return true;
		}
	}

	bool animation_cooker::serialize_def_blob(const animation_def_t& def, ostream_t& stream)
	{
		stream << static_cast<u32>(ANIMATION_DEF_BLOB_MAGIC);
		stream << static_cast<u32>(BLOB_WIRE_VERSION);

		if (!reflection_registry_t::get().type_to_stream(type_id_t<animation_def_t>::value, const_cast<animation_def_t*>(&def), nullptr, stream))
		{
			SFG_ERR("failed to serialize animation definition blob");
			return false;
		}

		return true;
	}

	bool animation_cooker::deserialize_def_blob(istream_t& stream, animation_def_t& out)
	{
		u32 magic	= 0;
		u32 version = 0;

		stream >> magic >> version;

		SFG_ASSERT(magic == ANIMATION_DEF_BLOB_MAGIC);
		SFG_ASSERT(version == BLOB_WIRE_VERSION);

		return reflection_registry_t::get().type_from_stream(type_id_t<animation_def_t>::value, &out, nullptr, stream);
	}

	bool animation_cooker::serialize_raw_blob(const animation_def_t& def, ostream_t& stream)
	{
		stream << static_cast<u32>(ANIMATION_RAW_BLOB_MAGIC);
		stream << static_cast<u32>(RAW_BLOB_WIRE_VERSION);
		stream << def.duration;

		write_raw_channels<animation_channel_v3_def_t, animation_keyframe_v3_t, animation_keyframe_v3_spline_t>(def.position_channels, stream);
		write_raw_channels<animation_channel_q_def_t, animation_keyframe_q_t, animation_keyframe_q_spline_t>(def.rotation_channels, stream);
		write_raw_channels<animation_channel_v3_def_t, animation_keyframe_v3_t, animation_keyframe_v3_spline_t>(def.scale_channels, stream);

		return true;
	}

	bool animation_cooker::deserialize_raw_blob(istream_t& stream, animation_def_t& out)
	{
		if (stream.get_size() - stream.tellg() < sizeof(u32) * 2 + sizeof(f32))
			return false;

		u32 magic	= 0;
		u32 version = 0;

		stream >> magic >> version >> out.duration;

		if (magic != ANIMATION_RAW_BLOB_MAGIC || version != RAW_BLOB_WIRE_VERSION)
		{
			SFG_ERR("invalid animation raw blob header (magic={0}, version={1})", magic, version);
			return false;
		}

		if (!read_raw_channels<animation_channel_v3_def_t, animation_keyframe_v3_t, animation_keyframe_v3_spline_t>(stream, out.position_channels))
			return false;

		if (!read_raw_channels<animation_channel_q_def_t, animation_keyframe_q_t, animation_keyframe_q_spline_t>(stream, out.rotation_channels))
			return false;

		if (!read_raw_channels<animation_channel_v3_def_t, animation_keyframe_v3_t, animation_keyframe_v3_spline_t>(stream, out.scale_channels))
			return false;

		return true;
	}

	animation_cook_config_reflection_t::animation_cook_config_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name			 = "animation_cook_config_t",
			.display_name	 = "Animation Cook Config",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<animation_cook_config_t*>(ptr), animation_cook_config_t{}); },
			.fields =
				{
					{
						.name		  = "optimize_keyframes",
						.display_name = "Optimize Keyframes",
						.tooltip	  = "Optimize animation keyframe tracks when cooking.",
						.offset		  = offsetof(animation_cook_config_t, optimize_keyframes),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<animation_cook_config_t>::value,
			.size	   = sizeof(animation_cook_config_t),
			.alignment = alignof(animation_cook_config_t),
		});
	}

	bool animation_cooker::cook_from_file(const char* full_path, resource_header_t& out_header, ostream_t& stream)
	{
		istream_t animation_def_stream = serializer_t::load_from_file_compressed(full_path);

		if (animation_def_stream.empty())
		{
			SFG_ERR("failed to read animation definition file: {0}", full_path);
			return false;
		}

		animation_def_t def = {};

		if (!deserialize_def_blob(animation_def_stream, def))
		{
			SFG_ERR("failed to deserialize animation definition file: {0}", full_path);
			return false;
		}

		return cook_from_def(def, out_header, stream);
	}

	bool animation_cooker::cook_from_def(const animation_def_t& def, resource_header_t& out_header, ostream_t& stream)
	{
		if (def.position_channels.empty() && def.rotation_channels.empty() && def.scale_channels.empty() && def.event_count == 0)
		{
			SFG_ERR("animation has no channels or events");
			return false;
		}

		ostream_t animation_stream = {};

		if (!reflection_registry_t::get().type_to_stream(type_id_t<animation_def_t>::value, const_cast<animation_def_t*>(&def), nullptr, animation_stream))
		{
			SFG_ERR("failed to serialize animation definition");
			return false;
		}

		out_header = {
			.type		 = resource_type_e::animation,
			.magic		 = animation_loader_t::WIRE_MAGIC,
			.version	 = animation_loader_t::WIRE_VERSION,
			.source_tick = hashing_t::hash_u64(animation_stream.get_raw(), animation_stream.get_size()),
		};

		stream = compressor_t::compress(animation_stream);

		if (stream.get_size() == 0)
		{
			SFG_ERR("failed to compress animation payload");
			return false;
		}

		return true;
	}

#undef ANIMATION_DEF_BLOB_MAGIC
#undef ANIMATION_RAW_BLOB_MAGIC
}
