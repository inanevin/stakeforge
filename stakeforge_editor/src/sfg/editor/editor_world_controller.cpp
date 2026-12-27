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

#include "editor/editor_world_controller.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/blockout/editor_blockout_resources.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/editor_modal_controller.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_util.hpp"

#include <sfg/core/runtime/plugin/game_plugin_runtime.hpp>
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/platform/time.hpp>
#include <sfg/core/runtime/physics/physics_world.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/reflection/plugin_type_schema.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_component_util.hpp>
#include <sfg/core/runtime/world/world_init_config.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_snapshot_timing.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>
#include <tracy/Tracy.hpp>

namespace sfg
{
	editor_world_controller_t* editor_world_controller_t::s_instance = nullptr;

	void editor_world_controller_t::init(sid_t world_guid, vec2u16_t render_resolution)
	{
		s_instance = this;

		_worlds.reserve(8);
		_pending_discard_action	  = {};
		_pending_show_world_panel = false;
		_main_world_render_enabled.store(false, std::memory_order_relaxed);

		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);
		_command_listener	   = editor_command_system_t::get().add_listener(on_command_system_event, this);

		if (!load_main_world_now(world_guid, render_resolution))
			load_main_world_now(NULL_SID, render_resolution);

		_previous_time_us = time_t::get_cpu_microseconds();
		_accumulator_us	  = 0;
	}

	void editor_world_controller_t::uninit()
	{
		if (!_asset_action_listener.is_null())
		{
			editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);
			_asset_action_listener = {};
		}

		if (!_command_listener.is_null())
		{
			editor_command_system_t::get().remove_listener(_command_listener);
			_command_listener = {};
		}

		destroy_worlds_internal(false);

		_previous_time_us = 0;
		_accumulator_us	  = 0;
		s_instance		  = nullptr;
	}

	editor_world_handle_t editor_world_controller_t::create_world(const world_config_t& init_config, editor_world_camera_type_e camera_type, editor_world_edit_type_e edit_type, editor_world_tick_callback_t tick_callback, void* tick_callback_user_data)
	{
		editor_app_t::get().stop_render();

		const editor_world_handle_t handle = _worlds.add();

		_worlds.get(handle) = new editor_world_t();

		editor_world_t* const editor_world = _worlds.get(handle);

		editor_world->init(init_config, handle, camera_type, edit_type, tick_callback, tick_callback_user_data);

		return handle;
	}

	void editor_world_controller_t::destroy_world(editor_world_handle_t handle)
	{
		editor_app_t::get().stop_render();

		const bool was_main_world = _main_world == handle;

		if (was_main_world)
		{
			_play_session.stop();
			set_main_world({}, NULL_SID, "");
		}

		destroy_world_internal(handle);
	}

	void editor_world_controller_t::destroy_world_internal(editor_world_handle_t handle)
	{
		editor_world_t* const world = _worlds.get(handle);

		world->uninit();
		delete world;

		_worlds.remove(handle);
	}

	void editor_world_controller_t::destroy_main_world_internal()
	{
		if (_main_world.is_null())
			return;

		_play_session.stop();

		const editor_world_handle_t handle = _main_world;
		set_main_world({}, NULL_SID, "");
		destroy_world_internal(handle);
	}

	void editor_world_controller_t::destroy_worlds()
	{
		destroy_worlds_internal(true);
	}

	void editor_world_controller_t::destroy_worlds_internal(bool notify_panels)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());
		_play_session.stop();

		if (notify_panels && !_main_world.is_null())
			set_main_world({}, NULL_SID, "");

		for (editor_world_t* world : _worlds)
		{
			world->uninit();
			delete world;
		}

		_worlds.resize_zero();
		_main_world					   = {};
		_main_world_asset_guid		   = NULL_SID;
		_pending_main_world_asset_guid = NULL_SID;
		_pending_discard_action		   = {};
		_main_world_name.resize(0);
		_main_world_render_enabled.store(false, std::memory_order_release);
		_main_world_dirty		  = false;
		_pending_show_world_panel = false;
	}

	void editor_world_controller_t::apply_plugin_type_schema(const plugin_type_schema_t& previous, const plugin_type_schema_t& current, const plugin_type_schema_delta_t& delta)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		const bool changed = !delta.removed.empty() || !delta.layout_changed.empty();

		if (changed)
			editor_command_system_t::get().clear();

		for (editor_world_t* editor_world : _worlds)
			world_component_util_t::apply_plugin_type_schema(editor_world->get_world(), previous, current, delta);

		if (changed && !_main_world.is_null())
			set_main_world_dirty(true);
	}

	void editor_world_controller_t::resize_world(editor_world_handle_t handle, vec2u16_t render_resolution)
	{
		editor_world_t* const world = _worlds.get(handle);

		if (world->get_render_resolution() == render_resolution)
			return;

		editor_app_t::get().stop_render();
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());
		world->resize(render_resolution);
	}

	void editor_world_controller_t::collect_timings(u8 frame_index)
	{
		if (_main_world.is_null() || !_main_world_render_enabled.load(std::memory_order_acquire))
			return;

		_worlds.get(_main_world)->get_world_renderer().collect_timings(frame_index);
	}

	bool editor_world_controller_t::acquire_render_worlds()
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		if (_worlds.empty())
			return false;

		const bool render_main = _main_world_render_enabled.load(std::memory_order_acquire);
		bool	   acquired	   = false;

		for (auto it = _worlds.begin_handle(); it != _worlds.end_handle(); ++it)
		{
			const editor_world_handle_t handle = *it;

			if (handle == _main_world && !render_main)
				continue;

			_worlds.get(handle)->get_world_renderer().acquire_snapshot();
			acquired = true;
		}

		return acquired;
	}

	bool editor_world_controller_t::render_worlds(gfx_handle_t queue, gfx_handle_t signal, u64 signal_value, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		if (_worlds.empty())
			return false;

		const bool render_main = _main_world_render_enabled.load(std::memory_order_acquire);
		const i64  now_us	   = time_t::get_cpu_microseconds();
		bool	   rendered	   = false;

		for (auto it = _worlds.begin_handle(); it != _worlds.end_handle(); ++it)
		{
			const editor_world_handle_t handle = *it;

			if (handle == _main_world && !render_main)
				continue;

			editor_world_t* const world = _worlds.get(handle);
			const f32			  alpha = world->get_world_renderer().get_render_snapshot_timing().calculate_alpha(now_us);
			world->render(alpha, frame_index, global_cbv_index, global_layout);
			rendered = true;
		}

		if (!rendered)
			return false;

		gfx_backend_t& backend = gfx_backend_t::get();

		backend.queue_signal(queue, &signal, &signal_value, 1);

		return true;
	}

	void editor_world_controller_t::tick(u32 world_tick_rate, u32 world_physics_rate, u32 max_sim_steps)
	{
		ZoneScoped;

		_play_session.apply_requests();

		for (editor_world_t* editor_world : _worlds)
			editor_world->begin_frame();

		const i64 now				  = time_t::get_cpu_microseconds();
		const i64 delta_us			  = now - _previous_time_us;
		const f32 frame_delta_seconds = static_cast<f32>(delta_us) / 1000000.0f;

		_previous_time_us = now;

		u32		  steps	   = 0;
		const i64 fixed_us = world_tick_rate == 0 ? 0 : 1000000 / static_cast<i64>(world_tick_rate);

		if (fixed_us > 0)
		{
			_accumulator_us += delta_us;

			const f32 dt_seconds = 1.0f / static_cast<f32>(world_tick_rate);

			while (_accumulator_us >= fixed_us && steps < max_sim_steps)
			{
				_accumulator_us -= fixed_us;

				for (auto it = _worlds.begin_handle(); it != _worlds.end_handle(); ++it)
				{
					const editor_world_handle_t handle		 = *it;
					editor_world_t*				editor_world = _worlds.get(handle);

					if (handle == _main_world)
						_play_session.tick_world(*editor_world, dt_seconds);
					else
						tick_preview_world(*editor_world, dt_seconds);
				}

				++steps;
			}

			_play_session.step(dt_seconds);
		}
		else
			_accumulator_us = 0;

		const bool render_main = _main_world_render_enabled.load(std::memory_order_relaxed);

		for (auto it = _worlds.begin_handle(); it != _worlds.end_handle(); ++it)
		{
			const editor_world_handle_t handle			  = *it;
			editor_world_t* const		editor_world	  = _worlds.get(handle);
			const bool					main_world_paused = handle == _main_world && _play_session.is_paused();

			if (steps == 0 && !main_world_paused)
			{
				editor_world->get_world().update_world_transforms();
				editor_world->update_screen_camera();
			}

			editor_world->invoke_tick_callback(frame_delta_seconds);

			if (handle == _main_world)
				game_plugin_runtime_t::get().editor_tick(editor_world->get_world(), frame_delta_seconds);

			world_t& world = editor_world->get_world();

			if (!main_world_paused)
				editor_world->sync_blockouts();

			world.update();

			if (handle != _main_world || render_main)
			{
				editor_world->draw_debug();
				world.get_debug_draw().debug_draw_missing_resources(world);
			}
		}

		resource_manager_t::get().flush_material_updates();

		const world_renderer_snapshot_timing_t timing{
			.last_fixed_step_us = now - _accumulator_us,
			.fixed_step_us		= fixed_us,
		};

		for (auto it = _worlds.begin_handle(); it != _worlds.end_handle(); ++it)
		{
			const editor_world_handle_t handle = *it;

			if (handle == _main_world && !render_main)
				continue;

			editor_world_t* const editor_world		= _worlds.get(handle);
			const bool			  main_world_paused = handle == _main_world && _play_session.is_paused();
			editor_world->produce_snapshot(main_world_paused ? world_renderer_snapshot_timing_t{} : timing);
		}

		_play_session.process_game_requests();
	}

	void editor_world_controller_t::tick_preview_world(editor_world_t& editor_world, f32 dt_seconds)
	{
		world_t& world = editor_world.get_world();

		editor_world.tick_camera(dt_seconds);
		world.update_world_transforms_for_tick();
		world.tick_physics(dt_seconds);

		world.tick_animation_logic(dt_seconds);
		editor_world.update_screen_camera();
		world.tick_post(dt_seconds);
	}

	void editor_world_controller_t::update_physics_settings(const u64* collision_masks, u64 active_layers, u32 physics_rate, u32 max_sub_steps, bool kinematic_sensors_collide_with_non_dynamic)
	{
		for (editor_world_t* editor_world : _worlds)
		{
			world_t& world = editor_world->get_world();

			if (!world.get_physics().is_init())
				continue;

			physics_world_t& physics = world.get_physics();
			physics.update_collision_masks(collision_masks, active_layers);
			physics.update_step_settings(physics_rate, max_sub_steps);
			physics.update_kinematic_sensors_collide_with_non_dynamic(kinematic_sensors_collide_with_non_dynamic);
		}
	}

	bool editor_world_controller_t::load_main_world(sid_t asset_guid, bool show_world_panel)
	{
		if (_play_session.is_playing() || _play_session.is_play_requested())
			return false;

		if (asset_guid != NULL_SID && !_main_world.is_null() && asset_guid == _main_world_asset_guid)
		{
			if (show_world_panel)
				editor_surface_controller_t::get().show_panel(EDITOR_PANEL_TYPE_WORLD);

			return true;
		}

		if (_pending_discard_action.active)
		{
			process_t::bring_to_front(editor_surface_controller_t::get().get_main_surface().runtime->window_handle);
			return false;
		}

		if (!_main_world.is_null() && _main_world_dirty)
		{
			_pending_main_world_asset_guid = asset_guid;
			_pending_show_world_panel	   = show_world_panel;
			confirm_main_world_discard(on_confirm_load_main_world, this, on_cancel_load_main_world);
			return true;
		}

		const bool loaded = load_main_world_now(asset_guid, editor_surface_controller_t::get().get_main_surface().swapchain_size);

		if (loaded && show_world_panel)
			editor_surface_controller_t::get().show_panel(EDITOR_PANEL_TYPE_WORLD);

		return loaded;
	}

	bool editor_world_controller_t::confirm_main_world_discard(editor_world_discard_confirm_fn on_proceed, void* user_data, editor_world_discard_confirm_fn on_cancel)
	{
		SFG_ASSERT(on_proceed != nullptr);

		if (_pending_discard_action.active)
		{
			process_t::bring_to_front(editor_surface_controller_t::get().get_main_surface().runtime->window_handle);
			return false;
		}

		if (_play_session.is_playing() || _play_session.is_play_requested())
			_play_session.stop();

		if (_main_world.is_null() || !_main_world_dirty)
		{
			on_proceed(user_data);
			return true;
		}

		_pending_discard_action = {
			.on_proceed = on_proceed,
			.on_cancel	= on_cancel,
			.user_data	= user_data,
			.active		= true,
		};

		const char* world_name	 = _main_world_name.empty() ? "unnamed" : _main_world_name.c_str();
		char		message[256] = {};
		std::snprintf(message, sizeof(message), "Save changes to '%s' before continuing?", world_name);

		editor_modal_button_desc_t buttons[] = {
			{.text = "Cancel", .callback = on_cancel_dirty_world_modal, .user_data = this, .style = editor_widget_button_style_e::normal},
			{.text = "Don't Save", .callback = on_dont_save_dirty_world_modal, .user_data = this, .style = editor_widget_button_style_e::normal},
			{.text = "Save", .callback = on_save_dirty_world_modal, .user_data = this, .style = editor_widget_button_style_e::accent_subtle},
		};

		editor_surface_t& main_surface = editor_surface_controller_t::get().get_main_surface();
		process_t::bring_to_front(main_surface.runtime->window_handle);

		main_surface.modal_controller->request_modal({
			.title		  = "Save World",
			.description  = message,
			.buttons	  = buttons,
			.button_count = static_cast<u16>(sizeof(buttons) / sizeof(buttons[0])),
			.severity	  = editor_modal_severity_e::warning,
		});

		return false;
	}

	bool editor_world_controller_t::load_main_world_now(sid_t asset_guid, vec2u16_t render_resolution)
	{
		editor_app_t::get().stop_render();

		if (asset_guid == NULL_SID)
		{
			SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

			destroy_main_world_internal();

			const world_config_t init_config = game_plugin_runtime_t::get().get_world_config(world_config_type_e::main, render_resolution);

			const editor_world_handle_t handle		 = create_world(init_config, editor_world_camera_type_e::fly);
			editor_world_t* const		editor_world = _worlds.get(handle);

			world_t& world = editor_world->get_world();

			editor_world_util_t::install_default_scene_light(world);
			world_util_t::sync_resources(world);
			set_main_world(handle, NULL_SID, "unnamed");

			return true;
		}

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(asset_guid);

		if (asset == nullptr || asset->descriptor != "world"_hs)
		{
			SFG_ERR("failed to find world asset {0}", asset_guid);
			return false;
		}

		if (!asset->runtime.has_source)
		{
			SFG_ERR("world asset {0} has an empty embedded source", asset_guid);
			return false;
		}

		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		const world_config_t		init_config = game_plugin_runtime_t::get().get_world_config(world_config_type_e::main, render_resolution);
		const editor_world_handle_t handle		= create_world(init_config, editor_world_camera_type_e::fly);

		try
		{
			editor_world_t* const editor_world	  = _worlds.get(handle);
			world_t&			  world			  = editor_world->get_world();
			const nlohmann::json  embedded_source = editor_asset_io_t::read_source(*asset);

			if (embedded_source.is_discarded() || !embedded_source.is_object())
			{
				SFG_ERR("failed to parse world asset {0}", asset_guid);
				destroy_world(handle);
				return false;
			}

			const string_t& project_cache = editor_project_t::get()._runtime.cache_path;

			if (!project_cache.empty() && !editor_blockout_resources_t::ensure_cached("world"_hs, embedded_source, project_cache.c_str()))
			{
				SFG_ERR("failed to prepare world blockout resources for {0}", asset_guid);
				destroy_world(handle);
				return false;
			}

			if (!world_cooker_t::world_from_json(world, embedded_source))
			{
				SFG_ERR("failed to deserialize world asset {0}", asset_guid);
				destroy_world(handle);
				return false;
			}

			world.update_world_transforms();

			if (!editor_world->get_blockout_controller().sync(world))
			{
				destroy_world(handle);
				return false;
			}

			if (embedded_source.contains("editor_camera"))
				editor_world->deserialize_camera(embedded_source.at("editor_camera"));

			if (embedded_source.contains("folders"))
				editor_world->get_edit_context().read_folders_from_json(embedded_source.at("folders"));
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize world asset {0}: {1}", asset_guid, error.what());
			destroy_world(handle);
			return false;
		}

		destroy_main_world_internal();

		const string_t asset_name = !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : "unnamed";

		set_main_world(handle, asset_guid, !asset_name.empty() ? asset_name.c_str() : "unnamed");

		if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
			static_cast<editor_panel_entities_t*>(panel)->refresh_entities();

		editor_project_t& project = editor_project_t::get();

		project.settings.last_world_guid = asset_guid;
		project.save(project._runtime.path.c_str());

		return true;
	}

	bool editor_world_controller_t::save_main_world()
	{
		try
		{
			if (_main_world.is_null())
				return false;

			nlohmann::json		  world_json   = nlohmann::json::object();
			editor_world_t* const editor_world = _worlds.get(_main_world);

			if (_play_session.is_playing() || _play_session.is_play_requested())
				return false;

			editor_world->get_sequence_controller().suspend();
			editor_world->get_world().update_world_transforms();

			const bool serialized = editor_world->get_blockout_controller().sync(editor_world->get_world()) && world_cooker_t::world_to_json(editor_world->get_world(), world_json);
			editor_world->get_sequence_controller().resume();

			if (!serialized)
				return false;

			editor_world->get_edit_context().write_folders_to_json(world_json["folders"]);
			editor_world->serialize_camera(world_json["editor_camera"]);

			editor_asset_manager_t&	   asset_manager  = editor_asset_manager_t::get();
			editor_asset_operations_t& operations	  = asset_manager.get_operations();
			const editor_asset_t*	   existing_asset = _main_world_asset_guid != NULL_SID ? asset_manager.find_asset(_main_world_asset_guid) : nullptr;
			string_t				   asset_name	  = {};
			sid_t					   saved_guid	  = NULL_SID;

			if (existing_asset != nullptr && existing_asset->descriptor == "world"_hs && !existing_asset->runtime.is_engine_asset)
			{
				if (!operations.save_asset({.guid = _main_world_asset_guid, .source = editor_asset_value_t::take_json(world_json)}))
				{
					SFG_ERR("failed to save world asset {0}", _main_world_asset_guid);
					editor_notification_controller_t::get().push_log_notification({.message = "Failed to save world.", .severity = editor_notification_severity_e::error});
					return false;
				}

				asset_name = file_system_t::get_filename_from_path(existing_asset->runtime.relative_path);
				saved_guid = _main_world_asset_guid;
			}
			else
			{
				string_t asset_path = process_t::save_file("Save World", "sfg_asset");

				if (asset_path.empty())
				{
					SFG_ERR("world save cancelled");
					return false;
				}

				file_system_t::fix_path(asset_path);

				if (file_system_t::get_file_extension(asset_path) != "sfg_asset")
					asset_path += ".sfg_asset";

				const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

				if (assets_path.empty() || asset_path.size() <= assets_path.size() || asset_path.compare(0, assets_path.size(), assets_path) != 0)
				{
					SFG_ERR("world save path is outside project assets directory {0}", asset_path.c_str());
					editor_notification_controller_t::get().push_log_notification({.message = "World must be saved inside the project assets directory.", .severity = editor_notification_severity_e::error});
					return false;
				}

				string_t parent_dir = file_system_t::get_directory_of_file(asset_path.c_str());
				file_system_t::fix_path(parent_dir);

				string_t parent_rel = {};

				if (parent_dir.size() > assets_path.size())
				{
					parent_rel = parent_dir.substr(assets_path.size());

					while (!parent_rel.empty() && parent_rel.back() == '/')
						parent_rel.pop_back();
				}

				const sid_t parent_folder_guid = parent_rel.empty() ? NULL_SID : TO_SID(parent_rel);

				if (parent_folder_guid != NULL_SID && asset_manager.find_folder(parent_folder_guid) == nullptr)
					operations.rescan_folders();

				asset_name = file_system_t::remove_extensions_from_path(file_system_t::get_filename_and_extension_from_path(asset_path));

				const editor_asset_create_desc_t create_desc{
					.name				= asset_name.c_str(),
					.source				= editor_asset_value_t::take_json(world_json),
					.parent_folder_guid = parent_folder_guid,
					.descriptor			= "world"_hs,
					.guid				= _main_world_asset_guid,
					.allow_overwrite	= true,
				};

				if (!operations.create_asset(create_desc, &saved_guid) || saved_guid == NULL_SID)
				{
					SFG_ERR("failed to save world asset {0}", asset_path.c_str());
					editor_notification_controller_t::get().push_log_notification({.message = "Failed to save world.", .severity = editor_notification_severity_e::error});
					return false;
				}
			}

			editor_world->get_world().set_world_name(TO_SID(asset_name));
			_main_world_name	   = asset_name;
			_main_world_asset_guid = saved_guid;
			set_main_world_dirty(false);

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD))
				static_cast<editor_panel_world_t*>(panel)->set_panel_name(_main_world_name.c_str());

			editor_project_t& project		 = editor_project_t::get();
			project.settings.last_world_guid = saved_guid;
			project.save(project._runtime.path.c_str());

			char message[256] = {};
			std::snprintf(message, sizeof(message), "Saved world '%s'.", _main_world_name.c_str());
			editor_notification_controller_t::get().push_log_notification({.message = message, .severity = editor_notification_severity_e::success});

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize world asset: {0}", error.what());
			editor_notification_controller_t::get().push_log_notification({.message = "Failed to serialize world.", .severity = editor_notification_severity_e::error});
			return false;
		}
	}

	void editor_world_controller_t::set_main_world(editor_world_handle_t handle, sid_t asset_guid, const char* name)
	{
		if (_main_world == handle && _main_world_asset_guid == asset_guid && _main_world_name == name)
			return;

		const editor_world_handle_t previous_main_world = _main_world;

		if (!previous_main_world.is_null())
		{
			if (previous_main_world != handle)
				_worlds.get(previous_main_world)->get_sequence_controller().set_active(false);

			editor_command_system_t::get().clear_world(previous_main_world);
		}

		_main_world					   = handle;
		_main_world_asset_guid		   = asset_guid;
		_pending_main_world_asset_guid = NULL_SID;
		_main_world_name			   = name;
		_main_world_dirty			   = false;

		if (!handle.is_null())
			_worlds.get(handle)->get_world().set_world_name(asset_guid == NULL_SID ? NULL_SID : TO_SID(name));

		notify_main_world_changed();
		notify_main_world_dirty_changed();
	}

	void editor_world_controller_t::set_main_world_dirty(bool dirty)
	{
		if (_main_world.is_null() || _main_world_dirty == dirty)
			return;

		_main_world_dirty = dirty;
		notify_main_world_dirty_changed();
	}

	void editor_world_controller_t::mark_world_dirty(editor_world_handle_t handle)
	{
		if (handle == _main_world)
			set_main_world_dirty(true);
	}

	void editor_world_controller_t::set_main_world_render_enabled(bool enabled)
	{
		_main_world_render_enabled.store(enabled, std::memory_order_release);
	}

	void editor_world_controller_t::on_save_dirty_world_modal(void* user_data)
	{
		editor_world_controller_t&	   controller = *static_cast<editor_world_controller_t*>(user_data);
		const pending_discard_action_t action	  = controller._pending_discard_action;
		controller._pending_discard_action		  = {};

		if (controller.save_main_world())
			action.on_proceed(action.user_data);
		else if (action.on_cancel != nullptr)
			action.on_cancel(action.user_data);
	}

	void editor_world_controller_t::on_dont_save_dirty_world_modal(void* user_data)
	{
		editor_world_controller_t&	   controller = *static_cast<editor_world_controller_t*>(user_data);
		const pending_discard_action_t action	  = controller._pending_discard_action;
		controller._pending_discard_action		  = {};

		action.on_proceed(action.user_data);
	}

	void editor_world_controller_t::on_cancel_dirty_world_modal(void* user_data)
	{
		editor_world_controller_t&	   controller = *static_cast<editor_world_controller_t*>(user_data);
		const pending_discard_action_t action	  = controller._pending_discard_action;
		controller._pending_discard_action		  = {};

		if (action.on_cancel != nullptr)
			action.on_cancel(action.user_data);
	}

	void editor_world_controller_t::on_confirm_load_main_world(void* user_data)
	{
		editor_world_controller_t& controller		= *static_cast<editor_world_controller_t*>(user_data);
		const sid_t				   asset_guid		= controller._pending_main_world_asset_guid;
		const bool				   show_world_panel = controller._pending_show_world_panel;

		controller._pending_main_world_asset_guid = NULL_SID;
		controller._pending_show_world_panel	  = false;

		const bool loaded = controller.load_main_world_now(asset_guid, editor_surface_controller_t::get().get_main_surface().swapchain_size);

		if (loaded && show_world_panel)
			editor_surface_controller_t::get().show_panel(EDITOR_PANEL_TYPE_WORLD);
	}

	void editor_world_controller_t::on_cancel_load_main_world(void* user_data)
	{
		editor_world_controller_t& controller	  = *static_cast<editor_world_controller_t*>(user_data);
		controller._pending_main_world_asset_guid = NULL_SID;
		controller._pending_show_world_panel	  = false;
	}

	void editor_world_controller_t::reload_prefabs(span_t<const sid_t> prefabs)
	{
		// Stopping play restores the snapshot using the latest prefab templates.
		if (_main_world.is_null() || _play_session.is_playing())
			return;

		editor_world_t&				  editor_world = *_worlds.get(_main_world);
		world_t&					  world		   = editor_world.get_world();
		auto&						  context	   = editor_world.get_edit_context();
		frame_vector_t<entity_guid_t> selection	   = {};
		const entity_guid_t			  anchor_guid  = world.get_entity_guid(context.get_entity_anchor());

		for (entity_id_t entity : context.get_selected_entities())
			selection.push_back(world.get_entity_guid(entity));

		bool refreshed = false;

		for (sid_t guid : prefabs)
		{
			bool changed = false;

			if (!world_cooker_t::reload_prefab_instances(world, guid, changed))
			{
				SFG_ERR("failed to refresh prefab instances for {0}", guid);
				editor_notification_controller_t::get().push_log_notification({.message = "Could not reload prefab instances. Existing instances were kept.", .severity = editor_notification_severity_e::error});
				continue;
			}

			refreshed |= changed;
		}

		if (!refreshed)
			return;

		// Child slots may have been reused for different entities.
		frame_vector_t<entity_id_t> selected = {};

		for (entity_guid_t guid : selection)
		{
			const entity_id_t entity = world.find_by_guid(guid);

			if (entity != NULL_ENTITY_ID)
				selected.push_back(entity);
		}

		entity_id_t anchor = world.find_by_guid(anchor_guid);

		if (anchor == NULL_ENTITY_ID && !selected.empty())
			anchor = selected.back();

		if (!selection.empty())
			context.apply_entity_selection({.data = selected.data(), .size = selected.size()}, anchor);

		if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
			static_cast<editor_panel_entities_t*>(panel)->refresh_entities();
	}

	void editor_world_controller_t::on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_guids, void* user_data)
	{
		editor_world_controller_t& controller = *static_cast<editor_world_controller_t*>(user_data);

		if (action == editor_asset_action_e::cooked)
		{
			resource_manager_t&	  resources = resource_manager_t::get();
			frame_vector_t<sid_t> prefabs	= {};

			for (sid_t guid : asset_guids)
			{
				const auto* asset  = asset_manager.find_asset(guid);
				const bool	prefab = asset != nullptr && asset->descriptor == "prefab"_hs;

				if (resources.find_entry(guid) != nullptr && resources.reload_resource(guid) != resource_state_e::ready)
				{
					if (prefab)
						editor_notification_controller_t::get().push_log_notification({.message = "Could not reload the prefab. Existing instances were kept.", .severity = editor_notification_severity_e::error});

					continue;
				}

				if (prefab)
					prefabs.push_back(guid);
			}

			if (!prefabs.empty())
				controller.reload_prefabs({.data = prefabs.data(), .size = prefabs.size()});

			for (editor_world_t* editor_world : controller._worlds)
			{
				world_t& world = editor_world->get_world();

				if (world.is_resource_load_pending())
					world_util_t::sync_resources(world);
			}

			for (sid_t guid : asset_guids)
			{
				const editor_asset_t* asset = asset_manager.find_asset(guid);

				if (asset == nullptr || asset->descriptor != "widget"_hs)
					continue;

				for (editor_world_t* editor_world : controller._worlds)
					editor_world->get_world().get_canvas_controller().respawn_widget(guid);
			}

			return;
		}

		if (action == editor_asset_action_e::moved)
		{
			if (controller._main_world.is_null() || controller._main_world_asset_guid == NULL_SID)
				return;

			bool main_world_moved = false;

			for (size_t i = 0; i < asset_guids.size; ++i)
			{
				if (asset_guids.data[i] == controller._main_world_asset_guid)
				{
					main_world_moved = true;
					break;
				}
			}

			if (!main_world_moved)
				return;

			const editor_asset_t* asset = asset_manager.find_asset(controller._main_world_asset_guid);

			if (asset == nullptr)
				return;

			const string_t asset_name = !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : "unnamed";
			const char*	   new_name	  = !asset_name.empty() ? asset_name.c_str() : "unnamed";

			if (controller._main_world_name == new_name)
				return;

			controller._main_world_name = new_name;
			controller._worlds.get(controller._main_world)->get_world().set_world_name(TO_SID(controller._main_world_name));

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD))
				static_cast<editor_panel_world_t*>(panel)->set_panel_name(controller._main_world_name.c_str());

			return;
		}

		if (action != editor_asset_action_e::deleted)
			return;

		bool main_world_deleted = false;

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			if (asset_guids.data[i] == controller._main_world_asset_guid)
			{
				main_world_deleted = true;
				break;
			}
		}

		if (!main_world_deleted)
			return;

		controller.destroy_world(controller._main_world);

		editor_project_t& project = editor_project_t::get();

		project.settings.last_world_guid = NULL_SID;
		project.save(project._runtime.path.c_str());
	}

	void editor_world_controller_t::on_command_system_event(editor_command_system_t& system, const editor_command_t& command, void* user_data)
	{
		editor_world_controller_t& controller = *static_cast<editor_world_controller_t*>(user_data);

		if (controller._play_session.is_playing() || command.world != controller._main_world)
			return;

		switch (command.type)
		{
		case editor_command_type_e::entity_create:
		case editor_command_type_e::entity_duplicate:
		case editor_command_type_e::entity_destroy:
		case editor_command_type_e::entity_reparent:
		case editor_command_type_e::prefab_spawn:
		case editor_command_type_e::primitive_spawn:
		case editor_command_type_e::entity_info_paste:
		case editor_command_type_e::entity_info_edit:
		case editor_command_type_e::component_add:
		case editor_command_type_e::component_remove:
		case editor_command_type_e::component_reset:
		case editor_command_type_e::component_paste:
		case editor_command_type_e::component_edit:
		case editor_command_type_e::world_edit_context_create_folder:
		case editor_command_type_e::world_edit_context_rename_folder:
		case editor_command_type_e::world_edit_context_color_folder:
		case editor_command_type_e::world_edit_context_assign_folder:
		case editor_command_type_e::world_edit_context_assign_folder_parent:
		case editor_command_type_e::world_edit_context_delete_folder:
			controller.set_main_world_dirty(true);
			break;
		default:
			break;
		}
	}

	void editor_world_controller_t::notify_main_world_changed()
	{
		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();

		if (editor_panel_t* panel = surfaces.find_panel(EDITOR_PANEL_TYPE_WORLD))
		{
			editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(panel);
			world_panel->set_edit_world(_main_world);
			world_panel->set_panel_name(_main_world.is_null() ? "" : _main_world_name.c_str());
		}

		if (editor_panel_t* panel = surfaces.find_panel(EDITOR_PANEL_TYPE_ENTITIES))
		{
			editor_panel_entities_t* entities_panel = static_cast<editor_panel_entities_t*>(panel);
			entities_panel->set_edit_world(_main_world);
			entities_panel->refresh_entities();
		}

		if (editor_panel_t* panel = surfaces.find_panel(EDITOR_PANEL_TYPE_INSPECTOR))
		{
			editor_panel_inspector_t* inspector_panel = static_cast<editor_panel_inspector_t*>(panel);
			inspector_panel->set_edit_world(_main_world);
			inspector_panel->refresh_from_selection();
		}
	}

	void editor_world_controller_t::notify_main_world_dirty_changed()
	{
		if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD))
			static_cast<editor_panel_world_t*>(panel)->set_world_dirty(_main_world_dirty);
	}
}
