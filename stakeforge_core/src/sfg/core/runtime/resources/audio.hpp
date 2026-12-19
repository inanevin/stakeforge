// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/runtime/resources/common_resources.hpp"
#include "core/common/type_id.hpp"
#include <cstddef>

namespace sfg
{
	/// <summary>
	/// Controls whether an audio asset's decoded/encoded payload is kept resident in memory or streamed from disk.
	/// </summary>
	enum class audio_storage_e : u8
	{
		resident,
		streamed,
	};

	/// <summary>
	/// Compression/encoding format of a cooked audio asset payload.
	/// </summary>
	enum class audio_encoding_e : u8
	{
		pcm_s16,
		mp3,
	};

	/// <summary>
	/// Decoded PCM sample representation of an audio asset.
	/// </summary>
	enum class audio_sample_format_e : u8
	{
		s16,
	};

	SFG_DEFINE_TYPE_ID(audio_storage_e);
	SFG_DEFINE_TYPE_ID(audio_encoding_e);
	SFG_DEFINE_TYPE_ID(audio_sample_format_e);

	/// <summary>
	/// Metadata header describing a cooked audio resource's sample rate, channels, frame count, and storage/encoding format.
	/// </summary>
	struct SFG_API audio_header_t
	{
		u64					  frame_count	= 0;
		u64					  payload_size	= 0;
		u32					  sample_rate	= 0;
		u16					  channels		= 0;
		audio_storage_e		  storage		= audio_storage_e::resident;
		audio_encoding_e	  encoding		= audio_encoding_e::pcm_s16;
		audio_sample_format_e sample_format = audio_sample_format_e::s16;

		/// <summary>[Engine Internal] Writes this audio header to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this audio header from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::audio"/> asset.
	/// </summary>
	struct audio_runtime_t
	{
		/// <summary>Pointer to resident audio bytes when <c>header.storage == audio_storage_e::resident</c>; <c>nullptr</c> for streamed assets.</summary>
		const u8* resident_data = nullptr;

		/// <summary>Byte offset of the encoded audio payload within the cooked resource stream (used for streamed playback).</summary>
		size_t payload_offset = 0;

		audio_header_t header = {};
	};

	/// <summary>
	/// [Engine Internal] Allocator handle storage for resident audio bytes owned by a loaded audio resource.
	/// </summary>
	struct audio_internals_t
	{
		chunk_handle32_t resident_data = {};
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks and wire format constants for <see cref="resource_type_e::audio"/> assets.
	/// </summary>
	class SFG_API audio_loader_t
	{
	public:
		static constexpr u32 WIRE_MAGIC			 = make_resource_wire_magic('A', 'U', 'D', 'R');
		static constexpr u32 WIRE_VERSION		 = 0;
		static constexpr u32 HEADER_WIRE_SIZE	 = sizeof(u64) * 2 + sizeof(u32) + sizeof(u16) + sizeof(u8) * 3;
		static constexpr u32 RUNTIME_SAMPLE_RATE = 48000;

		/// <summary>[Engine Internal] Loads an audio resource header (and resident payload when configured) from <paramref name="rfs"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases resident audio memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for audio resources.</summary>
	extern SFG_API const resource_type_desc_t audio_resource_desc;
}
