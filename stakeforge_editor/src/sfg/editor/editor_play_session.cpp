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

#include "editor_play_session.hpp"
#include "editor_app.hpp"
#include "editor_command_system.hpp"
#include "editor_surface_controller.hpp"
#include "editor_world_controller.hpp"
#include "assets/editor_asset_manager.hpp"
#include "ui/editor_tooltip_controller.hpp"
#include "ui/panels/editor_panel_entities.hpp"
#include "ui/panels/editor_panel_inspector.hpp"
#include "ui/panels/editor_panel_world.hpp"
#include "world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_snapshot_timing.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_play_session_t::request_play(bool playing)
	{
		if (!playing)
		{
			_requested_state = editor_play_state_e::not_playing;
			_pause_requested = false;
			_step_requested	 = false;
			return;
		}

		_requested_state = _edit_mode ? editor_play_state_e::playing_editor_controlled : editor_play_state_e::playing_game_controlled;
	}

	void editor_play_session_t::set_edit_mode(bool enabled)
	{
		_edit_mode = enabled;

		if (is_play_requested())
			_requested_state = enabled ? editor_play_state_e::playing_editor_controlled : editor_play_state_e::playing_game_controlled;
	}

	void editor_play_session_t::request_pause(bool paused)
	{
		SFG_ASSERT(is_playing());

		_pause_requested = paused;

		if (!paused)
			_step_requested = false;
	}

	void editor_play_session_t::request_step()
	{
		SFG_ASSERT(is_playing());

		_pause_requested = true;
		_step_requested	 = true;
	}

	void editor_play_session_t::apply_requests()
	{
		if (_requested_state == editor_play_state_e::not_playing)
		{
			stop();
			return;
		}

		if (!is_playing())
		{
			enter_play(_requested_state);
			if (!is_playing())
				return;
		}
		else if (_state != _requested_state)
			change_controls(_requested_state);

		if (_paused != _pause_requested)
			change_pause(_pause_requested);
	}

	void editor_play_session_t::enter_play(editor_play_state_e state)
	{
		editor_world_controller_t& worlds = editor_world_controller_t::get();

		_world = worlds.get_main_world_handle();
		SFG_ASSERT(!_world.is_null());

		editor_app_t::get().stop_render();
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		editor_world_t& editor_world = *worlds.get_editor_world(_world);

		const editor_asset_t* asset		 = editor_asset_manager_t::get().find_asset(worlds._main_world_asset_guid);
		const string_t		  world_name = asset != nullptr && !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : "";

		editor_world.get_world().set_world_name(world_name.empty() ? NULL_SID : TO_SID(world_name));
		editor_world.reset_input();

		editor_panel_world_t* const world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));
		_saved_sequencer_open					= world_panel != nullptr && world_panel->is_sequencer_open();

		if (_saved_sequencer_open)
			world_panel->set_sequencer_open(false);

		if (!capture_snapshot(editor_world))
		{
			SFG_ERR("failed to capture world snapshot; play was not started");

			if (_saved_sequencer_open && world_panel != nullptr)
				world_panel->set_sequencer_open(true);

			_saved_sequencer_open = false;
			_requested_state	  = editor_play_state_e::not_playing;
			_pause_requested	  = false;
			_step_requested		  = false;
			_world				  = {};
			return;
		}

		_saved_world_dirty = worlds.is_main_world_dirty();
		_state			   = state;

		for (editor_surface_t& surface : editor_surface_controller_t::get())
			surface.tooltip_controller->dismiss();

		editor_command_system_t::get().begin_play_history();

		editor_world.update_camera_control();
		editor_world.update_world_transforms();
		editor_world.get_world().begin_play();

		if (state == editor_play_state_e::playing_game_controlled)
			editor_surface_controller_t::get().request_focus_main_world_view();
	}

	void editor_play_session_t::stop()
	{
		_requested_state = editor_play_state_e::not_playing;
		_pause_requested = false;
		_step_requested	 = false;

		if (!is_playing())
			return;

		editor_app_t::get().stop_render();
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		editor_world_controller_t&		worlds		   = editor_world_controller_t::get();
		editor_world_t&					editor_world   = *worlds.get_editor_world(_world);
		world_t&						world		   = editor_world.get_world();
		editor_world_edit_context_t&	edit_context   = editor_world.get_edit_context();
		const span_t<const entity_id_t> selection	   = edit_context.get_selected_entities();
		frame_vector_t<entity_guid_t>	selected_guids = {};

		selected_guids.reserve(selection.size);

		for (entity_id_t entity : selection)
		{
			if (world.is_alive(entity))
				selected_guids.push_back(world.get_entity_guid(entity));
		}

		const entity_id_t anchor	  = edit_context.get_entity_anchor();
		entity_guid_t	  anchor_guid = NULL_ENTITY_GUID;

		if (anchor != NULL_ENTITY_ID)
		{
			if (world.is_alive(anchor))
				anchor_guid = world.get_entity_guid(anchor);
		}

		editor_panel_inspector_t*					inspector		= static_cast<editor_panel_inspector_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR));
		const editor_panel_inspector_reload_state_t inspector_state = inspector != nullptr ? inspector->begin_world_reload() : editor_panel_inspector_reload_state_t{};

		editor_surface_controller_t::get().get_input_router().release_game_input();
		editor_world.reset_input();

		_state	= editor_play_state_e::not_playing;
		_paused = false;

		editor_world.update_camera_control();
		editor_world.get_world().end_play();

		const bool restored = restore_snapshot(editor_world);

		if (!restored)
			SFG_ERR("failed to restore world snapshot");
		else
			world.set_world_name(worlds._main_world_asset_guid == NULL_SID ? NULL_SID : TO_SID(worlds._main_world_name));

		editor_command_system_t::get().end_play_history();

		if (restored)
		{
			frame_vector_t<entity_id_t> entities = {};

			entities.reserve(selected_guids.size());

			for (entity_guid_t guid : selected_guids)
			{
				const entity_id_t entity = world.find_by_guid(guid);

				if (entity != NULL_ENTITY_ID)
					entities.push_back(entity);
			}

			entity_id_t restored_anchor = world.find_by_guid(anchor_guid);

			if (restored_anchor == NULL_ENTITY_ID)
				restored_anchor = entities.empty() ? NULL_ENTITY_ID : entities.back();

			edit_context.apply_entity_selection({.data = entities.data(), .size = entities.size()}, restored_anchor);
		}

		resource_manager_t::get().flush_material_updates();

		editor_world.get_world().update();
		editor_world.produce_snapshot({});
		editor_surface_controller_t::get().get_input_router().reset_game_cursor();

		worlds.set_main_world_dirty(_saved_world_dirty || !restored);
		_saved_world_dirty = false;
		_world			   = {};

		if (_saved_sequencer_open)
		{
			editor_panel_world_t* const world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));

			if (world_panel != nullptr)
				world_panel->set_sequencer_open(true);

			_saved_sequencer_open = false;
		}

		refresh_panels();

		if (inspector != nullptr)
			inspector->end_world_reload(inspector_state, restored);
	}

	void editor_play_session_t::change_controls(editor_play_state_e state)
	{
		SFG_ASSERT(is_playing() && state != editor_play_state_e::not_playing);

		editor_app_t::get().stop_render();
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		editor_world_t& editor_world = *editor_world_controller_t::get().get_editor_world(_world);

		editor_surface_controller_t::get().get_input_router().release_game_input();
		editor_world.reset_input();

		_state = state;
		editor_world.update_camera_control();

		if (state == editor_play_state_e::playing_game_controlled)
			editor_surface_controller_t::get().request_focus_main_world_view();
		else
		{
			editor_surface_controller_t::get().get_input_router().reset_game_cursor();
		}

		editor_world.update_world_transforms();
		editor_world.get_world().tick_post(0.0f);
		editor_world.get_world().update();

		resource_manager_t::get().flush_material_updates();

		editor_world.produce_snapshot({});
	}

	void editor_play_session_t::change_pause(bool paused)
	{
		world_t& world = editor_world_controller_t::get().get_editor_world(_world)->get_world();

		if (paused)
			world.pause_audio();
		else
			world.resume_audio();

		_paused = paused;
	}

	bool editor_play_session_t::capture_snapshot(editor_world_t& editor_world)
	{
		try
		{
			nlohmann::json snapshot = nlohmann::json::object();

			if (!world_cooker_t::world_to_json(editor_world.get_world(), snapshot))
				return false;

			editor_world.serialize_camera(snapshot["editor_camera"]);
			_world_snapshot = snapshot.dump();

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize play world snapshot: {0}", error.what());
			return false;
		}
	}

	bool editor_play_session_t::restore_snapshot(editor_world_t& editor_world)
	{
		SFG_ASSERT(!_world_snapshot.empty());

		try
		{
			const nlohmann::json snapshot = nlohmann::json::parse(_world_snapshot, nullptr, false);

			if (snapshot.is_discarded() || !snapshot.is_object())
			{
				SFG_ERR("invalid play world snapshot JSON");
				return false;
			}

			nlohmann::json camera = snapshot.value<nlohmann::json>("editor_camera", nlohmann::json::object());

			editor_world.serialize_camera(camera);
			editor_world.get_edit_context().apply_entity_selection({}, NULL_ENTITY_ID);

			// reset
			world_t& world = editor_world.get_world();

			world.reset_world_state();
			editor_world.recreate_camera_entity();

			const bool restored = world_cooker_t::world_from_json(world, snapshot);

			// cam
			editor_world.deserialize_camera(camera);

			// reset
			editor_world.update_world_transforms();

			if (restored)
				_world_snapshot.resize(0);

			return restored;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to restore play world snapshot: {0}", error.what());
			return false;
		}
	}

	void editor_play_session_t::tick_world(editor_world_t& editor_world, f32 dt_seconds)
	{
		world_t& world = editor_world.get_world();

		if (!is_playing())
		{
			editor_world.tick_camera(dt_seconds);
			world.update_world_transforms_for_tick();

			world.tick_animation_logic(dt_seconds);
			editor_world.update_screen_camera();
			world.tick_post(dt_seconds);
			return;
		}

		if (_paused)
		{
			editor_world.update_screen_camera();
			world.tick_post(0.0f);
			return;
		}

		tick_simulation(editor_world, dt_seconds);
	}

	void editor_play_session_t::tick_simulation(editor_world_t& editor_world, f32 dt_seconds)
	{
		world_t& world = editor_world.get_world();

		if (_state == editor_play_state_e::playing_editor_controlled)
			editor_world.tick_camera(dt_seconds);

		world.tick_logic(dt_seconds);
		world.update_world_transforms_for_tick();
		world.tick_physics(dt_seconds);
		world.update_world_transforms();

		world.tick_animation_logic(dt_seconds);
		world.update_world_transforms();
		editor_world.update_screen_camera();
		world.tick_post(dt_seconds);
	}

	void editor_play_session_t::step(f32 dt_seconds)
	{
		if (!_step_requested)
			return;

		SFG_ASSERT(is_playing() && _paused);
		_step_requested = false;

		editor_world_t& editor_world = *editor_world_controller_t::get().get_editor_world(_world);

		tick_simulation(editor_world, dt_seconds);
	}

	void editor_play_session_t::process_game_requests()
	{
		if (!is_playing())
			return;

		editor_world_controller_t& worlds		= editor_world_controller_t::get();
		editor_world_t&			   editor_world = *worlds.get_editor_world(_world);
		world_t&				   world		= editor_world.get_world();
		const sid_t				   name_hash	= world.consume_requested_level_load();

		if (name_hash == NULL_SID)
			return;

		const editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();
		const editor_asset_t*		  matched_asset = nullptr;
		string_t					  matched_name	= {};

		for (const auto& [candidate_guid, asset] : asset_manager.get_assets())
		{
			if (asset.descriptor != "world"_hs)
				continue;

			const string_t world_name = file_system_t::get_filename_from_path(asset.runtime.relative_path);

			if (TO_SID(world_name) != name_hash)
				continue;

			if (matched_asset != nullptr)
			{
				SFG_ERR("multiple world assets have the requested name hash {0}", name_hash);
				return;
			}

			matched_asset = &asset;
			matched_name  = world_name;
		}

		if (matched_asset == nullptr)
		{
			SFG_ERR("requested world name was not found: {0}", name_hash);
			return;
		}

		if (matched_asset->embedded_source.empty())
		{
			SFG_ERR("requested world asset has an empty embedded source: {0}", matched_name.c_str());
			return;
		}

		const nlohmann::json embedded_source = nlohmann::json::parse(matched_asset->embedded_source, nullptr, false);

		if (embedded_source.is_discarded() || !embedded_source.is_object())
		{
			SFG_ERR("failed to parse requested world asset: {0}", matched_name.c_str());
			return;
		}

		editor_app_t::get().stop_render();
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		editor_panel_inspector_t*					inspector		= static_cast<editor_panel_inspector_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR));
		const editor_panel_inspector_reload_state_t inspector_state = inspector != nullptr ? inspector->begin_world_reload() : editor_panel_inspector_reload_state_t{};

		editor_surface_controller_t::get().get_input_router().release_game_input();
		editor_world.reset_input();
		editor_world.get_edit_context().apply_entity_selection({}, NULL_ENTITY_ID);

		nlohmann::json camera = nlohmann::json::object();
		editor_world.serialize_camera(camera);

		world.end_play();
		world.reset_world_state();
		editor_world.recreate_camera_entity();

		bool loaded = false;

		try
		{
			loaded = world_cooker_t::world_from_json(world, embedded_source);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize requested world asset {0}: {1}", matched_name.c_str(), error.what());
			loaded = false;
		}

		if (!loaded)
		{
			SFG_ERR("failed to load requested world asset {0}; stopping play", matched_name.c_str());

			_requested_state = editor_play_state_e::not_playing;
			_pause_requested = false;
			_step_requested	 = false;
			_state			 = editor_play_state_e::not_playing;
			_paused			 = false;

			editor_world.update_camera_control();
			const bool restored = restore_snapshot(editor_world);

			if (restored)
				world.set_world_name(worlds._main_world_asset_guid == NULL_SID ? NULL_SID : TO_SID(worlds._main_world_name));

			editor_command_system_t::get().end_play_history();
			resource_manager_t::get().flush_material_updates();
			world.update();
			editor_world.produce_snapshot({});
			editor_surface_controller_t::get().get_input_router().reset_game_cursor();

			worlds.set_main_world_dirty(_saved_world_dirty || !restored);
			_saved_world_dirty = false;
			_world			   = {};

			refresh_panels();

			if (inspector != nullptr)
				inspector->end_world_reload(inspector_state, false);

			return;
		}

		world.set_world_name(TO_SID(matched_name));
		editor_world.deserialize_camera(camera);

		editor_command_system_t::get().end_play_history();
		editor_command_system_t::get().begin_play_history();

		editor_world.update_camera_control();
		editor_world.update_world_transforms();
		world.begin_play();

		resource_manager_t::get().flush_material_updates();
		world.update();
		editor_world.produce_snapshot({});

		refresh_panels();

		if (inspector != nullptr)
			inspector->end_world_reload(inspector_state, false);

		if (_state == editor_play_state_e::playing_game_controlled)
			editor_surface_controller_t::get().request_focus_main_world_view();
	}

	void editor_play_session_t::refresh_panels()
	{
		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();

		if (editor_panel_t* panel = surfaces.find_panel(EDITOR_PANEL_TYPE_ENTITIES))
			static_cast<editor_panel_entities_t*>(panel)->refresh_entities();
	}
}
