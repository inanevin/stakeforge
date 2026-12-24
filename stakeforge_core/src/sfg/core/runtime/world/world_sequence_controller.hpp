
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
#include "core/data/vector.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/resource_reload_listener.hpp"
#include "core/runtime/resources/sequence_def.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	class ecs_component_table_t;
	class world_t;
	struct component_sequence_player_t;
	struct component_system_sequence_player_t;
	struct sequence_runtime_t;

	/// <summary>
	/// Active smooth camera cut blend state between two camera entities (either endpoint may be <see cref="NULL_ENTITY_ID"/> to represent the world's default priority gameplay camera).
	/// </summary>
	struct sequence_camera_blend_t
	{
		entity_id_t from_camera = NULL_ENTITY_ID;
		entity_id_t to_camera	= NULL_ENTITY_ID;
		f32			alpha		= 1.0f;
		f32			prev_alpha	= 1.0f;
		bool		active		= false;
	};

	/// <summary>
	/// Manages playback, binding resolution, track evaluation, camera cut overrides, and custom event dispatch for all <see cref="component_sequence_player_t"/> entities in a <see cref="world_t"/>.
	/// </summary>
	class SFG_API world_sequence_controller_t final
	{
	public:
		world_sequence_controller_t()											   = default;
		~world_sequence_controller_t()											   = default;
		world_sequence_controller_t(const world_sequence_controller_t&)			   = delete;
		world_sequence_controller_t& operator=(const world_sequence_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Binds this controller to <paramref name="world"/> and registers its resource reload listener.</summary>
		void init(world_t& world);

		/// <summary>[Engine Internal] Releases all sequence player runtime state and unregisters the resource reload listener.</summary>
		void uninit();

		/// <summary>[Engine Internal] Clears all active playback runtimes and camera overrides without uninitializing the controller.</summary>
		void clear();

		/// <summary>[Engine Internal] Starts all enabled <see cref="component_sequence_player_t"/> entities marked <c>play_on_start</c>.</summary>
		void begin_play();

		/// <summary>[Engine Internal] Stops all playing sequences and clears active runtime state when exiting play mode.</summary>
		void end_play();

		/// <summary>[Engine Internal] Tears down sequence runtime state owned by or referencing <paramref name="entity"/>.</summary>
		void destroy_entity(entity_id_t entity);

		/// <summary>[Engine Internal] Marks all resolved track bindings dirty so component tables and field offsets are re-resolved (e.g., after plugin hot-reload or resource reload).</summary>
		void invalidate_bindings();

		/// <summary>[Engine Internal] Advances all playing <see cref="component_sequence_player_t"/> entities by <paramref name="delta_time"/> seconds and updates camera overrides.</summary>
		void tick(f32 delta_time);

		// -----------------------------------------------------------------------------
		// playback
		// -----------------------------------------------------------------------------

		/// <summary>Starts or resumes sequence playback on <paramref name="entity"/> (optionally restarting from time zero when <paramref name="restart"/> is true).</summary>
		/// <returns><c>true</c> if the sequence asset is ready and playback started; <c>false</c> otherwise.</returns>
		bool play(entity_id_t entity, bool restart = false);

		/// <summary>Pauses sequence playback on <paramref name="entity"/> at its current time without restoring captured values.</summary>
		void pause(entity_id_t entity);

		/// <summary>Stops sequence playback on <paramref name="entity"/>, clears its camera override, and restores captured values if <c>restore_on_stop</c> is enabled.</summary>
		void stop(entity_id_t entity);

		/// <summary>
		/// Skips <paramref name="entity"/>'s sequence directly to its end timestamp, stopping active sequence audio, landing all state tracks in their final pose (or restoring captured values when <c>restore_on_stop</c> is enabled), releasing the camera
		/// override, and firing <c>sequence_finished</c>.
		/// </summary>
		/// <param name="entity">Sequence player entity ID.</param>
		/// <param name="fire_remaining_events">When <c>true</c>, dispatches any remaining custom sequence events in <c>(previous_time, duration]</c> before finishing.</param>
		void skip_to_end(entity_id_t entity, bool fire_remaining_events = false);

		/// <summary>Moves <paramref name="entity"/>'s playback cursor to <paramref name="time"/> seconds and optionally evaluates state tracks immediately without firing one-shot events.</summary>
		void seek(entity_id_t entity, f32 time, bool evaluate = true);

		/// <summary>Updates the playback speed multiplier on <paramref name="entity"/>'s <see cref="component_sequence_player_t"/>.</summary>
		void set_speed(entity_id_t entity, f32 speed);

		/// <summary>Rebinds actor slot <paramref name="slot_id"/> on <paramref name="entity"/> to <paramref name="target_entity"/> at runtime and marks bindings dirty.</summary>
		void rebind_slot(entity_id_t entity, sid_t slot_id, entity_id_t target_entity);

		/// <summary>Evaluates <paramref name="entity"/>'s cooked sequence asset at <paramref name="time"/> seconds without firing one-shot triggers or custom events.</summary>
		void evaluate_at_time(entity_id_t entity, f32 time);

		/// <summary>[Engine Internal] Evaluates an in-memory <see cref="sequence_def_t"/> for <paramref name="entity"/> at <paramref name="time"/> seconds (used by live editor scrubbing).</summary>
		void evaluate_def_at_time(entity_id_t entity, const sequence_def_t& def, f32 time, entity_id_t* out_camera_entity = nullptr, sequence_camera_blend_t* out_camera_blend = nullptr, span_t<const u8> track_solo = {});

		/// <summary>[Engine Internal] Overrides the active world camera during editor sequence piloting, or clears it when <see cref="NULL_ENTITY_ID"/>.</summary>
		inline void set_editor_camera_override(entity_id_t camera_entity)
		{
			_editor_camera_override = camera_entity;
		}

		/// <summary>[Engine Internal] Overrides the active world camera with a smooth blend during editor sequence piloting.</summary>
		inline void set_editor_camera_blend(const sequence_camera_blend_t& blend)
		{
			_editor_camera_blend = blend;
		}

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Returns <c>true</c> if <paramref name="entity"/> currently has an actively playing sequence.</summary>
		bool is_playing(entity_id_t entity) const;

		/// <summary>Returns the current playback timestamp in seconds for <paramref name="entity"/>, or <c>0.0f</c> if inactive.</summary>
		f32 get_time(entity_id_t entity) const;

		/// <summary>Returns the camera entity currently overriding the main world camera via an active sequence Camera Cut track, or <see cref="NULL_ENTITY_ID"/> if none.</summary>
		inline entity_id_t get_camera_override() const
		{
			return _editor_camera_override != NULL_ENTITY_ID ? _editor_camera_override : _camera_override;
		}

		/// <summary>[Engine Internal] Returns the editor Pilot Cam override entity, or <see cref="NULL_ENTITY_ID"/> if none.</summary>
		inline entity_id_t get_editor_camera_override() const
		{
			return _editor_camera_override;
		}

		/// <summary>[Engine Internal] Returns the runtime sequence Camera Cut override entity, or <see cref="NULL_ENTITY_ID"/> if none.</summary>
		inline entity_id_t get_runtime_camera_override() const
		{
			return _camera_override;
		}

		/// <summary>[Engine Internal] Returns the active editor Pilot Cam blend state, if blending.</summary>
		inline const sequence_camera_blend_t& get_editor_camera_blend() const
		{
			return _editor_camera_blend;
		}

		/// <summary>[Engine Internal] Returns the active runtime Camera Cut blend state, if blending.</summary>
		inline const sequence_camera_blend_t& get_runtime_camera_blend() const
		{
			return _camera_blend;
		}

	private:
		struct resolved_track_t
		{
			ecs_component_table_t* table			= nullptr;
			size_t				   byte_offset		= 0;
			entity_id_t			   entity			= NULL_ENTITY_ID;
			u32					   track_index		= 0;
			u32					   active_audio_key = UINT32_MAX;
			sequence_track_kind_e  kind				= sequence_track_kind_e::transform_pos;
			sequence_value_type_e  value_type		= sequence_value_type_e::invalid;
			u8					   byte_size		= 0;
			bool				   is_transform		= false;
			bool				   use_spline		= false;
			bool				   valid			= false;
		};

		struct captured_value_t
		{
			vec4f_t				   float_value	= vec4f_t::zero;
			u64					   raw_value	= 0;
			ecs_component_table_t* table		= nullptr;
			size_t				   byte_offset	= 0;
			entity_id_t			   entity		= NULL_ENTITY_ID;
			sequence_track_kind_e  kind			= sequence_track_kind_e::transform_pos;
			sequence_value_type_e  value_type	= sequence_value_type_e::invalid;
			u8					   byte_size	= 0;
			bool				   is_transform = false;
		};

		struct player_runtime_t
		{
			vector_t<entity_id_t>	   slot_entities		= {};
			vector_t<resolved_track_t> resolved_tracks		= {};
			vector_t<captured_value_t> captured_values		= {};
			sequence_camera_blend_t	   active_camera_blend	= {};
			resource_handle_t		   sequence_handle		= NULL_RESOURCE_HANDLE;
			entity_id_t				   player_entity		= NULL_ENTITY_ID;
			entity_id_t				   active_camera_entity = NULL_ENTITY_ID;
			bool					   snapshot_captured	= false;
			bool					   started				= false;
			bool					   in_use				= false;
		};

		static void on_resource_reload(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data);

		u32			allocate_runtime(entity_id_t player_entity);
		void		free_runtime(u32 runtime_index);
		void		resolve_bindings(player_runtime_t& runtime, const component_sequence_player_t& player, const sequence_runtime_t& sequence);
		void		capture_snapshot(player_runtime_t& runtime);
		void		restore_snapshot(player_runtime_t& runtime);
		bool		apply_track_state(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 time);
		bool		apply_look_at_track(entity_id_t entity, const sequence_key_t* keys, u32 key_count, f32 time, span_t<const entity_id_t> slot_entities);
		bool		apply_anim_clip_track(entity_id_t entity, const sequence_key_t* keys, u32 key_count, f32 time);
		void		apply_audio_clip_track(resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 curr_time, bool wrapped);
		void		stop_runtime_audio(player_runtime_t& runtime);
		void		apply_track_triggers(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 prev_time, f32 curr_time);
		void		dispatch_events(entity_id_t player_entity, const sequence_event_t* events, u32 event_count, f32 prev_time, f32 curr_time);
		bool		refresh_camera_override();
		entity_id_t resolve_slot_entity(entity_id_t player_entity, const component_sequence_player_t& player, const sequence_slot_t& slot) const;
		bool		resolve_reflected_property(sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, ecs_component_table_t*& out_table, size_t& out_offset, u8& out_size) const;

	private:
		vector_t<player_runtime_t>		  _runtimes					= {};
		sequence_camera_blend_t			  _camera_blend				= {};
		sequence_camera_blend_t			  _editor_camera_blend		= {};
		world_t*						  _world					= nullptr;
		resource_reload_listener_handle_t _resource_reload_listener = {};
		entity_id_t						  _camera_override			= NULL_ENTITY_ID;
		entity_id_t						  _editor_camera_override	= NULL_ENTITY_ID;
	};
}
