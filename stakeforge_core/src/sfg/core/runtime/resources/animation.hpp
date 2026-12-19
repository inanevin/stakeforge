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

#include "core/runtime/resources/animation_common.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/animation/common_animation.hpp"

namespace sfg
{
	/// <summary>
	/// Runtime translation or scale animation track targeting a single skeleton joint.
	/// </summary>
	struct animation_channel_v3_runtime_t
	{
		const animation_keyframe_v3_t*		  keyframes		   = nullptr;
		const animation_keyframe_v3_spline_t* keyframes_spline = nullptr;
		u32									  keyframe_count   = 0;
		u32									  spline_count	   = 0;
		i32									  node_index	   = -1;
		animation_interpolation_e			  interpolation	   = animation_interpolation_e::linear;
	};

	/// <summary>
	/// Runtime quaternion rotation animation track targeting a single skeleton joint.
	/// </summary>
	struct animation_channel_q_runtime_t
	{
		const animation_keyframe_q_t*		 keyframes		  = nullptr;
		const animation_keyframe_q_spline_t* keyframes_spline = nullptr;
		u32									 keyframe_count	  = 0;
		u32									 spline_count	  = 0;
		i32									 node_index		  = -1;
		animation_interpolation_e			 interpolation	  = animation_interpolation_e::linear;
	};

	/// <summary>
	/// Runtime animation clip event trigger sorted chronologically inside <see cref="animation_runtime_t::events"/>.
	/// </summary>
	struct animation_event_t
	{
		sid_t name_hash = NULL_SID;

		/// <summary>Trigger timestamp quantized in animation ticks (<c>seconds * ANIMATION_TICKS_PER_SECOND</c>).</summary>
		u32 time = 0;
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::animation"/> clip storing joint channels, events, and duration.
	/// </summary>
	struct animation_runtime_t
	{
		animation_event_t					  events[MAX_CLIP_EVENTS] = {};
		chunk_handle32_t					  data					  = {};
		const animation_channel_v3_runtime_t* position_channels		  = nullptr;
		const animation_channel_q_runtime_t*  rotation_channels		  = nullptr;
		const animation_channel_v3_runtime_t* scale_channels		  = nullptr;
		resource_handle_t					  preview_mesh			  = NULL_RESOURCE_HANDLE;
		resource_handle_t					  preview_skeleton		  = NULL_RESOURCE_HANDLE;
		u32									  event_count			  = 0;
		u32									  position_count		  = 0;
		u32									  rotation_count		  = 0;
		u32									  scale_count			  = 0;

		/// <summary>Total clip duration in seconds.</summary>
		f32 duration = 0.0f;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for animation clip resources.
	/// </summary>
	struct animation_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::animation"/> assets.
	/// </summary>
	class SFG_API animation_loader_t final
	{
	public:
		animation_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('A', 'N', 'I', 'M');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Decompresses and loads a cooked animation clip into a contiguous runtime chunk.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases animation channel memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for animation clip resources.</summary>
	extern SFG_API const resource_type_desc_t animation_resource_desc;
}
