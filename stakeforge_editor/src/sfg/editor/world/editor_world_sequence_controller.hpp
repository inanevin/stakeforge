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

#include "editor/editor_exports.hpp"

#include "editor/assets/editor_asset_operations.hpp"
#include "editor/commands/editor_commands_sequence.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class editor_world_t;
	class world_t;
	struct camera_override_t;
	struct component_transform_t;
	struct editor_property_edit_t;
	struct editor_property_field_t;

	/// <summary>Owns sequence authoring and preview state for one editor world.</summary>
	class SFG_EDITOR_API editor_world_sequence_controller_t final
	{
	public:
		editor_world_sequence_controller_t()													 = default;
		~editor_world_sequence_controller_t()													 = default;
		editor_world_sequence_controller_t(const editor_world_sequence_controller_t&)			 = delete;
		editor_world_sequence_controller_t& operator=(const editor_world_sequence_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Attaches the controller to its owning world without starting playback.</summary>
		void init(editor_world_t& editor, editor_world_handle_t handle);
		/// <summary>Detaches listeners and releases any preview before world destruction.</summary>
		void uninit();
		/// <summary>Advances the preview clock during edit mode.</summary>
		void tick(f32 dt);
		/// <summary>Restores authored world values while saving or entering play mode.</summary>
		void suspend();
		/// <summary>Resolves the player after world restoration and reapplies the preview.</summary>
		void resume(bool restored = true);

		// -----------------------------------------------------------------------------
		// playback and authoring
		// -----------------------------------------------------------------------------

		void set_active(bool active);
		void restore_base_state();
		void apply_preview_state(bool rebuild = true);
		bool select_player_by_entity(entity_id_t entity);
		bool select_player_by_sequence(sid_t sequence_guid);
		void set_cursor_time(f32 time);
		void set_playing(bool playing);
		void set_loop(bool loop);
		void set_snap(bool snap);
		void set_auto_key(bool auto_key);
		void set_preview_camera(bool enabled);

		/// <summary>Returns the current preview request when piloting is active, including camera releases.</summary>
		bool get_pilot_camera(camera_override_t& out_camera) const;

		bool has_track_for_property(entity_id_t entity, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, bool& out_has_key_at_cursor) const;
		bool has_transform_track(entity_id_t entity, sequence_track_kind_e kind, bool& out_has_key_at_cursor) const;
		bool key_reflected_property(span_t<const entity_id_t> entities, const editor_property_field_t& field);
		bool key_entity_transform(entity_id_t entity, bool key_pos, bool key_rot, bool key_scale);
		void draw_viewport_debug(span_t<const entity_id_t> selected_entities) const;

		/// <summary>Captures the working definition before an interactive edit.</summary>
		void begin_edit();
		/// <summary>Records the current edit as one undoable command and reapplies the preview.</summary>
		bool		commit_edit(const char* debug_name);
		void		create_new_sequence_and_player();
		u16			ensure_slot_for_entity(entity_id_t entity, bool& out_modified_sequence);
		void		bind_slot_to_entity(u16 slot_index, entity_id_t entity);
		entity_id_t resolve_slot_entity(u16 slot_index) const;
		bool		read_live_key_for_track(const sequence_track_def_t& track, entity_id_t target_entity, sequence_key_t& out_key) const;
		u32			upsert_key_on_track(u32 track_index, const sequence_key_t& key);
		bool		get_audio_clip_natural_duration(const sequence_track_def_t& track, const sequence_key_t& key, f32& out_natural_dur) const;
		f32			resolve_audio_clip_duration(const sequence_track_def_t& track, const sequence_key_t& key) const;
		f32			resolve_anim_clip_duration(const sequence_key_t& key) const;
		bool		get_anim_clip_cycle_durations(const sequence_key_t& key, f32& out_first_cycle, f32& out_loop_period) const;
		bool		has_any_solo_track() const;
		bool		is_track_solo(u32 track_index) const;
		bool		is_track_suppressed(u32 track_index) const;
		f32			snap_time(f32 time) const;
		bool		add_entities(span_t<const entity_id_t> entities);
		void		add_track(const sequence_track_def_t& track);
		u32			add_event(f32 time);
		u32			add_key(u32 index, f32 time);
		void		toggle_mute(u32 index);
		void		toggle_solo(u32 index);
		void		remove_track(u32 index);
		void		remove_slot(u16 removed);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline bool is_active() const
		{
			return _active;
		}

		inline bool has_active_sequence() const
		{
			return _active && _active_sequence_guid != NULL_SID;
		}

		inline u64 get_visual_revision() const
		{
			return _visual_revision;
		}

		inline bool is_auto_key_enabled() const
		{
			return _auto_key;
		}

		inline bool is_playing() const
		{
			return _is_playing;
		}

		inline bool is_loop_enabled() const
		{
			return _loop;
		}

		inline bool is_snap_enabled() const
		{
			return _snap;
		}

		inline bool is_pilot_camera_enabled() const
		{
			return _pilot_camera;
		}

		inline entity_id_t get_active_player_entity() const
		{
			return _active_player_entity;
		}

		inline sid_t get_active_sequence_guid() const
		{
			return _active_sequence_guid;
		}

		inline f32 get_cursor_time() const
		{
			return _cursor_time;
		}

		/// <summary>Changes when an external edit or a player change invalidates timeline rows.</summary>
		inline u64 get_model_revision() const
		{
			return _model_revision;
		}

		/// <summary>Returns the working definition for interactive edits. Use begin_edit and commit_edit around changes.</summary>
		inline sequence_def_t& get_sequence()
		{
			return _sequence;
		}

		inline const sequence_def_t& get_sequence() const
		{
			return _sequence;
		}

	private:
		world_t*	get_world() const;
		void		update_property_listener();
		static bool on_property_edit(const editor_property_edit_t& edit, void* user_data);
		bool		rebuild_preview();
		void		evaluate(bool seek);
		void		clear_player();
		void		refresh_players();
		bool		commit_sequence_edit(const sequence_def_t& previous, const char* debug_name);
		u32			find_track(u16 slot_index, sequence_track_kind_e kind, sid_t component_type_id = NULL_SID, const sid_t* field_path = nullptr, u8 field_path_depth = 0) const;
		bool		submit_sequence_edit(const sequence_def_t& previous, const char* debug_name);
		u32			sample_key(u32 index, entity_id_t entity, f32 time);
		bool		record_transforms(span_t<const entity_id_t> entities, span_t<const component_transform_t> previous);
		bool		record_field(span_t<const entity_id_t> entities, const sequence_track_def_t& track, bool begin);
		bool		insert_live_key(entity_id_t entity, const sequence_track_def_t& track);
		bool		insert_transform_keys(entity_id_t entity, bool pos, bool rot, bool scale, const component_transform_t* previous);
		bool		finish_recording(const sequence_def_t& previous, bool ok, const char* name);
		bool		load_sequence_from_asset(sid_t sequence_guid);
		static void on_command_event(editor_command_system_t& system, const editor_command_t& command, void* user_data);
		static void on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data);

	private:
		editor_world_t*						  _editor				 = nullptr;
		u64									  _model_revision		 = 1;
		resource_handle_t					  _preview_resource		 = NULL_RESOURCE_HANDLE;
		entity_guid_t						  _player_guid			 = NULL_ENTITY_GUID;
		vector_t<editor_sequence_binding_t>	  _pending_bindings		 = {};
		sequence_def_t						  _sequence				 = {};
		sequence_def_t						  _before_edit			 = {};
		vector_t<u8>						  _track_solo			 = {};
		editor_command_listener_handle_t	  _command_listener		 = {};
		editor_asset_action_listener_handle_t _asset_action_listener = {};
		editor_world_handle_t				  _edit_world			 = {};
		sid_t								  _active_sequence_guid	 = NULL_SID;
		u64									  _visual_revision		 = 1;
		entity_id_t							  _active_player_entity	 = NULL_ENTITY_ID;
		f32									  _cursor_time			 = 0.0f;
		bool								  _active				 = false;
		bool								  _suspended			 = false;
		bool								  _is_playing			 = false;
		bool								  _loop					 = true;
		bool								  _snap					 = true;
		bool								  _auto_key				 = false;
		bool								  _pilot_camera			 = false;
		bool								  _editing				 = false;
		bool								  _submitting			 = false;
	};
}
