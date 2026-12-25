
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
#include "core/data/hash_map.hpp"
#include "core/data/span.hpp"
#include "core/memory/chunk_allocator.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/resource_reload_listener.hpp"
#include "core/runtime/resources/sequence_def.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/system_components.hpp"

namespace sfg
{
	class ecs_component_table_t;
	class world_t;
	struct component_sequence_player_t;
	struct sequence_runtime_t;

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
		void init(world_t& world, u32 page_size);

		/// <summary>[Engine Internal] Releases all sequence player runtime state and unregisters the resource reload listener.</summary>
		void uninit();

		/// <summary>[Engine Internal] Clears all active playback runtimes and camera overrides without uninitializing the controller.</summary>
		/// <returns>Whether a restored resource handle changed.</returns>
		bool clear();

		/// <summary>[Engine Internal] Starts all enabled <see cref="component_sequence_player_t"/> entities marked <c>play_on_start</c>.</summary>
		void begin_play();

		/// <summary>[Engine Internal] Stops all playing sequences and clears active runtime state when exiting play mode.</summary>
		void end_play();

		/// <summary>[Engine Internal] Tears down sequence runtime state owned by or referencing <paramref name="entity"/>.</summary>
		void destroy_entity(entity_id_t entity);

		/// <summary>[Engine Internal] Invalidates bindings for one player, or for all players when no entity is supplied.</summary>
		void invalidate_bindings(entity_id_t entity = NULL_ENTITY_ID);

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

		/// <summary>[Engine Internal] Applies a loaded preview resource without dispatching gameplay events.</summary>
		void preview(entity_id_t entity, resource_handle_t handle, f32 time, bool playing, bool seek);

		/// <summary>[Engine Internal] Returns the sampled preview cut without affecting gameplay camera selection.</summary>
		inline const camera_override_t& get_preview_camera() const
		{
			return _preview_camera;
		}

		/// <summary>[Engine Internal] Borrows resolved slot targets until the preview ends or its bindings change.</summary>
		span_t<const entity_id_t> get_preview_slots() const;

		/// <summary>[Engine Internal] Releases preview overrides and restores the authored state.</summary>
		void end_preview();

		/// <summary>[Engine Internal] Returns whether a paused preview needs to resolve its targets again.</summary>
		bool preview_dirty() const;

		/// <summary>[Engine Internal] Captures an unkeyed value before the first auto-key edit.</summary>
		void capture_preview_value(entity_id_t entity, const sequence_track_def_t& track, const sequence_key_t* initial = nullptr);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Returns <c>true</c> if <paramref name="entity"/> currently has an actively playing sequence.</summary>
		bool is_playing(entity_id_t entity) const;

		/// <summary>Returns the current playback timestamp in seconds for <paramref name="entity"/>, or <c>0.0f</c> if inactive.</summary>
		f32 get_time(entity_id_t entity) const;

	private:
		struct clip_t
		{
			resource_handle_t resource	 = NULL_RESOURCE_HANDLE;
			f32				  volume	 = 1.0f;
			f32				  pitch		 = 1.0f;
			f32				  end		 = 0.0f;
			f32				  latest_end = 0.0f;
			f32				  length	 = 0.0f;
			bool			  loop		 = false;
		};

		struct resolved_track_t
		{
			ecs_component_table_t* table			= nullptr;
			size_t				   byte_offset		= 0;
			audio_voice_handle_t   voice			= {};
			entity_id_t			   entity			= NULL_ENTITY_ID;
			u32					   track_index		= 0;
			u32					   active_audio_key = UINT32_MAX;
			u32					   clip_offset		= 0;
			u32					   rotation_index	= UINT32_MAX;
			sequence_track_kind_e  kind				= sequence_track_kind_e::transform_pos;
			sequence_value_type_e  value_type		= sequence_value_type_e::invalid;
			bool				   is_transform		= false;
			bool				   use_spline		= false;
			bool				   valid			= false;
		};

		struct captured_value_t
		{
			captured_value_t*	  next										= nullptr;
			vec4f_t				  float_value								= vec4f_t::zero;
			sid_t				  field_path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
			sid_t				  component									= NULL_SID;
			sid_t				  subtype									= NULL_SID;
			u64					  raw_value									= 0;
			entity_id_t			  entity									= NULL_ENTITY_ID;
			sequence_track_kind_e kind										= sequence_track_kind_e::transform_pos;
			sequence_value_type_e value_type								= sequence_value_type_e::invalid;
			u8					  depth										= 0;

			bool matches(const captured_value_t& other) const;
		};

		struct bindings_t
		{
			span_t<resolved_track_t> tracks			  = {};
			u32						 constraint_begin = 0;
			u32						 media_begin	  = 0;
			span_t<clip_t>			 clips			  = {};
			span_t<quat_t>			 rotations		  = {};
			span_t<entity_id_t>		 slots			  = {};
			entity_id_t				 owner			  = NULL_ENTITY_ID;
			entity_id_t				 pending_skeleton = NULL_ENTITY_ID;
		};

		struct evaluation_t
		{
			f32	 time			 = 0.0f;
			f32	 previous		 = -1.0f;
			f32	 speed			 = 1.0f;
			i16	 camera_priority = 0;
			bool wrapped		 = false;
			bool triggers		 = false;
			bool sound			 = false;
			bool preview		 = false;
			bool seek			 = false;
		};

		static void on_resource_reload(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data);

		bool					 prepare(entity_id_t entity, component_system_sequence_player_t& sys, const component_sequence_player_t& player, const sequence_runtime_t& sequence);
		void					 resolve_bindings(entity_id_t entity, component_system_sequence_player_t& runtime, const component_sequence_player_t& player, const sequence_runtime_t& sequence);
		span_t<captured_value_t> snapshot_values(const component_system_sequence_player_t& runtime);
		void					 append_snapshot(component_system_sequence_player_t& runtime, const captured_value_t& value);
		void					 capture_snapshot(component_system_sequence_player_t& runtime, const sequence_runtime_t& sequence);
		void					 capture_enabled(component_system_sequence_player_t& runtime, entity_id_t entity);
		bool					 unlink_snapshot(captured_value_t& value);
		bool					 restore_snapshot(component_system_sequence_player_t& runtime);
		bool					 release_preview();
		bool					 release_tracks(component_system_sequence_player_t& runtime, bool immediate = false);
		bool					 evaluate(component_system_sequence_player_t& runtime, const bindings_t& bindings, const sequence_runtime_t& sequence, const evaluation_t& sample, bool& resources_changed);
		bool					 evaluate_constraints(const bindings_t& bindings, const sequence_runtime_t& sequence, f32 time);
		void					 evaluate_media(bindings_t& bindings, const sequence_runtime_t& sequence, const evaluation_t& sample);
		bool					 evaluate_immediate(component_system_sequence_player_t& runtime, const sequence_runtime_t& sequence, const evaluation_t& sample);
		bool					 apply_track_state(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 time, bool& resources_changed);
		bool					 apply_look_at_track(entity_id_t entity, const sequence_key_t* keys, u32 key_count, f32 time, span_t<const entity_id_t> slot_entities, const quat_t& base);
		void					 apply_clips(bindings_t& bindings, resolved_track_t& resolved, const sequence_key_t* keys, u32 count, const evaluation_t& sample);
		void					 stop_runtime_audio(component_system_sequence_player_t& runtime);
		void					 apply_track_triggers(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 prev_time, f32 curr_time);
		void					 dispatch_events(entity_id_t player_entity, const sequence_event_t* events, u32 event_count, f32 prev_time, f32 curr_time);
		entity_id_t				 resolve_slot_entity(entity_id_t player_entity, const component_sequence_player_t& player, const sequence_slot_t& slot) const;

	private:
		chunk_allocator_t						   _aux						 = {};
		hash_map_t<entity_id_t, captured_value_t*> _snapshot_owners			 = {};
		component_system_sequence_player_t		   _preview					 = {};
		camera_override_t						   _preview_camera			 = {};
		entity_id_t								   _preview_entity			 = NULL_ENTITY_ID;
		world_t*								   _world					 = nullptr;
		resource_reload_listener_handle_t		   _resource_reload_listener = {};
	};
}
