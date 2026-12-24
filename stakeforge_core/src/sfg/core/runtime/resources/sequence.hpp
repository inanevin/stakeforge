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

#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/data/span.hpp"
#include "core/memory/chunk_handle.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/sequence_def.hpp"

namespace sfg
{
	/// <summary>
	/// Flat POD track descriptor stored inside a loaded <see cref="sequence_runtime_t"/> referencing a contiguous slice of <see cref="sequence_runtime_t::keys"/>.
	/// </summary>
	struct sequence_track_runtime_t
	{
		sid_t				  field_path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
		sid_t				  component_type_id							= NULL_SID;
		sid_t				  resource_sub_type_id						= NULL_SID;
		u32					  key_offset								= 0;
		u32					  key_count									= 0;
		u16					  slot_index								= 0;
		u8					  field_path_depth							= 0;
		sequence_track_kind_e kind										= sequence_track_kind_e::transform_pos;
		sequence_value_type_e value_type								= sequence_value_type_e::vec3f;
		bool				  muted										= false;
		bool				  use_spline								= false;
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::sequence"/> asset containing flat chunk-allocated slots, tracks, sorted keyframes, camera cuts, and custom events.
	/// </summary>
	struct SFG_API sequence_runtime_t
	{
		const sequence_slot_t*			slots			  = nullptr;
		const sequence_track_runtime_t* tracks			  = nullptr;
		const sequence_key_t*			keys			  = nullptr;
		const sequence_camera_cut_t*	camera_cuts		  = nullptr;
		const sequence_event_t*			events			  = nullptr;
		chunk_handle32_t				slots_chunk		  = {};
		chunk_handle32_t				tracks_chunk	  = {};
		chunk_handle32_t				keys_chunk		  = {};
		chunk_handle32_t				camera_cuts_chunk = {};
		chunk_handle32_t				events_chunk	  = {};
		u32								slot_count		  = 0;
		u32								track_count		  = 0;
		u32								key_count		  = 0;
		u32								camera_cut_count  = 0;
		u32								event_count		  = 0;

		/// <summary>Total sequence duration in seconds.</summary>
		f32 duration = 0.0f;

		/// <summary>Authored timeline framerate in frames per second.</summary>
		f32 fps = 30.0f;

		/// <summary>Finds the index of the slot matching <paramref name="slot_id"/>, or returns <c>UINT16_MAX</c> if absent.</summary>
		u16 find_slot_index(sid_t slot_id) const;

		/// <summary>Returns the active camera slot index at <paramref name="time"/> (seconds), or <see cref="SEQUENCE_CAMERA_CUT_NONE_SLOT"/> if none is active.</summary>
		inline u16 sample_camera_cut(f32 time) const
		{
			return sequence_sample_camera_cut(camera_cuts, camera_cut_count, time);
		}

		/// <summary>Returns the sampled camera cut and any active smooth camera blend transition at <paramref name="time"/> (seconds).</summary>
		inline sequence_camera_cut_sample_t sample_camera_cut_blend(f32 time) const
		{
			return sequence_sample_camera_cut_blend(camera_cuts, camera_cut_count, time);
		}

		/// <summary>Returns the contiguous sorted keyframe span owned by <paramref name="track"/>.</summary>
		inline span_t<const sequence_key_t> get_track_keys(const sequence_track_runtime_t& track) const
		{
			if (track.key_count == 0)
				return {};

			return {.data = keys + track.key_offset, .size = track.key_count};
		}
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for sequence resources.
	/// </summary>
	struct sequence_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::sequence"/> assets.
	/// </summary>
	class SFG_API sequence_loader_t final
	{
	public:
		sequence_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('S', 'E', 'Q', 'N');
		static constexpr u32 WIRE_VERSION = 4;

		/// <summary>[Engine Internal] Loads cooked sequence tables from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Loads the same flat tables from a cooked in-memory preview.</summary>
		static bool load_runtime(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream);

		/// <summary>[Engine Internal] Releases chunk-allocated sequence tables owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for sequence resources.</summary>
	extern SFG_API const resource_type_desc_t sequence_resource_desc;
}
