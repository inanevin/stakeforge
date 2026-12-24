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

#include "core/common/size_definitions.hpp"
#include "core/common/type_id.hpp"
#include "core/data/vector.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/resources/resource_handle.hpp"

namespace sfg
{
	enum class resource_type_e : u8;
	struct reflected_field_t;

	/// <summary>Maximum byte capacity (including null terminator) of a sequence actor slot name.</summary>
	inline constexpr u32 SEQUENCE_SLOT_NAME_CAPACITY = 64;

	/// <summary>Maximum byte capacity (including null terminator) of a sequence custom event name.</summary>
	inline constexpr u32 SEQUENCE_EVENT_NAME_CAPACITY = 128;

	/// <summary>Maximum byte capacity (including null terminator) of a sequence custom event string parameter.</summary>
	inline constexpr u32 SEQUENCE_EVENT_PARAM_STRING_CAPACITY = 128;

	/// <summary>Maximum nested reflected field depth addressed by a sequence property track.</summary>
	inline constexpr u32 SEQUENCE_MAX_FIELD_PATH_DEPTH = 4;

	/// <summary>Sentinel camera-cut slot index releasing any sequence camera override back to the active gameplay camera.</summary>
	inline constexpr u16 SEQUENCE_CAMERA_CUT_NONE_SLOT = UINT16_MAX;

	/// <summary>Bitflag on <see cref="sequence_key_t::flags"/> enabling clip looping for <see cref="sequence_track_kind_e::animation_clip"/>.</summary>
	inline constexpr u8 SEQUENCE_ANIM_CLIP_FLAG_LOOP = 1u << 0;

	/// <summary>Bitflag on <see cref="sequence_key_t::flags"/> pinning XZ root motion in place for <see cref="sequence_track_kind_e::animation_clip"/>.</summary>
	inline constexpr u8 SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE = 1u << 1;

	/// <summary>
	/// Per-keyframe easing curve applied to the outgoing segment from a keyframe to the next keyframe.
	/// </summary>
	enum class sequence_ease_e : u8
	{
		linear,
		step,
		ease_in_quad,
		ease_out_quad,
		ease_in_out_quad,
		ease_in_cubic,
		ease_out_cubic,
		ease_in_out_cubic,
		ease_in_sine,
		ease_out_sine,
		ease_in_out_sine,
		ease_in_expo,
		ease_out_expo,
		ease_in_out_expo,
		ease_in_back,
		ease_out_back,
		ease_in_out_back,
		ease_out_bounce,
	};

	SFG_DEFINE_TYPE_ID(sequence_ease_e);

	/// <summary>
	/// Underlying value representation stored in a <see cref="sequence_track_def_t"/>'s keyframes.
	/// </summary>
	enum class sequence_value_type_e : u8
	{
		invalid,
		f32,
		vec2f,
		vec3f,
		vec4f,
		color,
		quat,
		boolean,
		i8,
		u8,
		i16,
		u16,
		i32,
		u32,
		i64,
		u64,
		resource_handle,
	};

	SFG_DEFINE_TYPE_ID(sequence_value_type_e);

	/// <summary>
	/// Semantic target kind of a per-slot track within a sequence.
	/// </summary>
	enum class sequence_track_kind_e : u8
	{
		transform_pos,
		transform_rot,
		transform_scale,
		reflected_property,
		entity_enabled,
		audio_trigger,
		particle_trigger,
		look_at,
		animation_clip,
	};

	SFG_DEFINE_TYPE_ID(sequence_track_kind_e);

	/// <summary>
	/// Discrete action stored in <see cref="sequence_key_t::flags"/> for audio and particle trigger tracks.
	/// </summary>
	enum class sequence_trigger_action_e : u8
	{
		stop,
		play,
		burst,
	};

	SFG_DEFINE_TYPE_ID(sequence_trigger_action_e);

	/// <summary>Animation clip timing in seconds, decoded from a key at binding time.</summary>
	struct SFG_API sequence_animation_clip_t
	{
		resource_handle_t resource	= NULL_RESOURCE_HANDLE;
		f32				  duration	= 0.0f;
		f32				  speed		= 1.0f;
		f32				  trim		= 0.0f;
		f32				  blend_in	= 0.0f;
		f32				  blend_out = 0.0f;
		bool			  loop		= false;
		bool			  in_place	= false;

		f32 get_duration(f32 length) const;
	};

	/// <summary>Timed audio clip with the source defaults applied.</summary>
	struct SFG_API sequence_audio_clip_t
	{
		resource_handle_t resource = NULL_RESOURCE_HANDLE;
		f32				  duration = 0.0f;
		f32				  volume   = 1.0f;
		f32				  pitch	   = 1.0f;

		f32 get_natural_duration() const;
		f32 get_duration(f32 natural) const;
	};

	/// <summary>
	/// Single authored and runtime keyframe shared across all sequence track types.
	/// Floating-point/vector/color/quaternion values use <see cref="float_value"/>; integral, boolean, and <see cref="resource_handle_t"/> values use <see cref="raw_value"/>.
	/// </summary>
	struct sequence_key_t
	{
		vec4f_t float_value = vec4f_t::zero;
		u64		raw_value	= 0;

		/// <summary>Keyframe timestamp in seconds from the start of the sequence.</summary>
		f32 time = 0.0f;

		/// <summary>Auxiliary millisecond parameter (clip start trim offset in milliseconds for <see cref="sequence_track_kind_e::animation_clip"/>).</summary>
		u16 param_ms = 0;

		sequence_ease_e ease  = sequence_ease_e::linear;
		u8				flags = 0;

		/// <summary>Encodes animation clip timing, blending and playback options.</summary>
		SFG_API void set_animation_clip(const sequence_animation_clip_t& clip);

		/// <summary>Encodes a timed sound with source overrides.</summary>
		SFG_API void set_audio_clip(const sequence_audio_clip_t& clip);

		/// <summary>Encodes the action and its action-specific argument.</summary>
		SFG_API void set_particle_trigger(sequence_trigger_action_e action, u32 burst_count = 0, bool immediate = false);

		/// <summary>Encodes a target slot, world offset and blend weight.</summary>
		SFG_API void set_look_at(u16 slot, const vec3f_t& offset, f32 weight);

		SFG_API sequence_animation_clip_t get_animation_clip() const;
		SFG_API sequence_audio_clip_t	  get_audio_clip(resource_handle_t source, f32 volume, f32 pitch) const;

		bool operator==(const sequence_key_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_key_t);

	/// <summary>
	/// Named entity binding slot inside a sequence; bound to a concrete entity at runtime via <see cref="component_sequence_player_t"/> or implicitly to the player entity when <see cref="bind_to_self"/> is true.
	/// </summary>
	struct sequence_slot_t
	{
		sid_t slot_id							= NULL_SID;
		char  name[SEQUENCE_SLOT_NAME_CAPACITY] = {};
		bool  bind_to_self						= false;

		bool operator==(const sequence_slot_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_slot_t);

	/// <summary>
	/// Authored per-slot keyframe track targeting a transform channel, reflected component field path, entity enabled state, or audio/particle trigger.
	/// </summary>
	struct sequence_track_def_t
	{
		vector_t<sequence_key_t> keys									   = {};
		sid_t					 field_path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
		sid_t					 component_type_id						   = NULL_SID;

		/// <summary>Reflection resource subtype (<c>SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_*</c>) when <see cref="value_type"/> is <see cref="sequence_value_type_e::resource_handle"/> or for audio trigger clips.</summary>
		sid_t resource_sub_type_id = NULL_SID;

		u16					  slot_index	   = 0;
		u8					  field_path_depth = 0;
		sequence_track_kind_e kind			   = sequence_track_kind_e::transform_pos;
		sequence_value_type_e value_type	   = sequence_value_type_e::vec3f;
		bool				  muted			   = false;
		bool				  use_spline	   = false;

		/// <summary>Returns the resource type referenced by this track, or invalid for non-resource keys.</summary>
		SFG_API resource_type_e get_resource_type() const;

		bool operator==(const sequence_track_def_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_track_def_t);

	/// <summary>
	/// Sequence-level camera cut entry switching the active camera override to <see cref="slot_index"/> (or releasing it when equal to <see cref="SEQUENCE_CAMERA_CUT_NONE_SLOT"/>), with optional smooth blend transition.
	/// </summary>
	struct sequence_camera_cut_t
	{
		/// <summary>Cut timestamp in seconds from the start of the sequence.</summary>
		f32 time = 0.0f;

		/// <summary>Optional smooth transition duration in seconds from the previous camera (<c>0.0f</c> for an instant cut).</summary>
		f32 blend_duration = 0.0f;

		u16 slot_index = SEQUENCE_CAMERA_CUT_NONE_SLOT;

		/// <summary>Easing preset applied while blending across <see cref="blend_duration"/>.</summary>
		sequence_ease_e blend_ease = sequence_ease_e::ease_in_out_cubic;

		bool operator==(const sequence_camera_cut_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_camera_cut_t);

	/// <summary>
	/// Sampled camera cut result at a specific timestamp, describing either a hard camera selection or an active transition between two camera slots.
	/// </summary>
	struct sequence_camera_cut_sample_t
	{
		f32	 blend_alpha = 1.0f;
		u16	 from_slot	 = SEQUENCE_CAMERA_CUT_NONE_SLOT;
		u16	 to_slot	 = SEQUENCE_CAMERA_CUT_NONE_SLOT;
		bool is_blending = false;
	};

	/// <summary>
	/// Optional payload parameter type carried by a <see cref="sequence_event_t"/>.
	/// </summary>
	enum class sequence_event_param_type_e : u8
	{
		none,
		boolean,
		f32,
		u32,
		string,
	};

	SFG_DEFINE_TYPE_ID(sequence_event_param_type_e);

	/// <summary>
	/// Sequence-level custom event marker dispatched to the active game plugin when playback crosses <see cref="time"/>.
	/// </summary>
	struct sequence_event_t
	{
		sid_t event_id											 = NULL_SID;
		char  name[SEQUENCE_EVENT_NAME_CAPACITY]				 = {};
		char  param_string[SEQUENCE_EVENT_PARAM_STRING_CAPACITY] = {};

		/// <summary>Trigger timestamp in seconds from the start of the sequence.</summary>
		f32							time	   = 0.0f;
		f32							param_f32  = 0.0f;
		u32							param_u32  = 0;
		sequence_event_param_type_e param_type = sequence_event_param_type_e::none;
		bool						param_bool = false;

		bool operator==(const sequence_event_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_event_t);

	/// <summary>
	/// Authored sequence asset definition serialized to JSON (<c>.sfg_asset</c>) and cooked into a <see cref="sequence_runtime_t"/> binary payload.
	/// </summary>
	struct SFG_API sequence_def_t
	{
		vector_t<sequence_slot_t>		slots		= {};
		vector_t<sequence_track_def_t>	tracks		= {};
		vector_t<sequence_camera_cut_t> camera_cuts = {};
		vector_t<sequence_event_t>		events		= {};

		/// <summary>Total sequence duration in seconds.</summary>
		f32 duration = 5.0f;

		/// <summary>Editor timeline display and snapping framerate in frames per second.</summary>
		f32 fps = 30.0f;

		/// <summary>Removes the slot and its tracks and remaps camera and look-at references.</summary>
		void remove_slot(u16 slot);

		bool operator==(const sequence_def_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_def_t);

	/// <summary>[Engine Internal] Maps a reflected leaf to its key representation.</summary>
	SFG_API sequence_value_type_e sequence_field_type(const reflected_field_t& field);

	/// <summary>[Engine Internal] Checks the entire field path, leaf type, resource subtype and storage size at binding time.</summary>
	SFG_API bool sequence_resolve_field(sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, sequence_value_type_e expected, sid_t subtype, size_t& out_offset);

	/// <summary>[Engine Internal] Writes a sampled value to a previously resolved field.</summary>
	SFG_API void sequence_write_value(u8* dst, sequence_value_type_e value_type, const vec4f_t& float_value, u64 raw_value);

	/// <summary>[Engine Internal] Captures the value of a previously resolved field.</summary>
	SFG_API void sequence_read_value(const u8* src, sequence_value_type_e value_type, vec4f_t& out_float, u64& out_raw);

	/// <summary>
	/// Evaluates the easing preset <paramref name="ease"/> for normalized segment progress <paramref name="t"/> in <c>[0, 1]</c>.
	/// Returns <c>0.0f</c> for <see cref="sequence_ease_e::step"/> (except <c>1.0f</c> when <paramref name="t"/> &gt;= 1).
	/// </summary>
	SFG_API f32 evaluate_sequence_ease(sequence_ease_e ease, f32 t);

	/// <summary>
	/// Evaluates a sorted <see cref="sequence_key_t"/> array as a 4-channel floating-point value at <paramref name="time"/> (seconds).
	/// Sets <paramref name="out_stepped"/> to <c>true</c> if the active segment uses <see cref="sequence_ease_e::step"/>.
	/// </summary>
	SFG_API vec4f_t sequence_sample_vec4(const sequence_key_t* keys, u32 key_count, f32 time, bool& out_stepped);

	/// <summary>
	/// Evaluates a sorted <see cref="sequence_key_t"/> array along a centripetal Catmull-Rom spatial spline at <paramref name="time"/> (seconds), preserving per-key easing timing and step segments.
	/// </summary>
	SFG_API vec4f_t sequence_sample_vec4_spline(const sequence_key_t* keys, u32 key_count, f32 time, bool& out_stepped);

	/// <summary>
	/// Evaluates a sorted <see cref="sequence_key_t"/> array as a shortest-path slerped unit quaternion at <paramref name="time"/> (seconds).
	/// Sets <paramref name="out_stepped"/> to <c>true</c> if the active segment uses <see cref="sequence_ease_e::step"/>.
	/// </summary>
	SFG_API quat_t sequence_sample_quat(const sequence_key_t* keys, u32 key_count, f32 time, bool& out_stepped);

	/// <summary>
	/// Evaluates a sorted <see cref="sequence_key_t"/> array for integral, boolean, or <see cref="resource_handle_t"/> values at <paramref name="time"/> (seconds).
	/// Booleans and resource handles always step; integral types interpolate with the outgoing key's easing preset unless <see cref="sequence_ease_e::step"/>.
	/// </summary>
	SFG_API u64 sequence_sample_raw(const sequence_key_t* keys, u32 key_count, sequence_value_type_e value_type, f32 time, bool& out_stepped);

	/// <summary>
	/// Evaluates a sorted <see cref="sequence_track_kind_e::look_at"/> keyframe array at <paramref name="time"/> (seconds), outputting the target slot index, world-space target offset, and aim blend weight.
	/// </summary>
	SFG_API void sequence_sample_look_at(const sequence_key_t* keys, u32 key_count, f32 time, u16& out_target_slot, vec3f_t& out_offset, f32& out_weight, bool& out_stepped);

	/// <summary>
	/// Returns the active camera slot index from sorted <paramref name="cuts"/> at <paramref name="time"/> (seconds), or <see cref="SEQUENCE_CAMERA_CUT_NONE_SLOT"/> if none is active.
	/// </summary>
	SFG_API u16 sequence_sample_camera_cut(const sequence_camera_cut_t* cuts, u32 cut_count, f32 time);

	/// <summary>
	/// Evaluates sorted <paramref name="cuts"/> at <paramref name="time"/> (seconds), returning both the active camera slot and any active smooth blend transition from the previous camera.
	/// </summary>
	SFG_API sequence_camera_cut_sample_t sequence_sample_camera_cut_blend(const sequence_camera_cut_t* cuts, u32 cut_count, f32 time);

	/// <summary>[Engine Internal] Static reflection registrar for sequence definition types.</summary>
	struct sequence_reflection_t
	{
		sequence_reflection_t();
	};
}
