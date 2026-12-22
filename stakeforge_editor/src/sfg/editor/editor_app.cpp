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
#include "editor/editor_app.hpp"
#include "editor/assets/editor_mesh_generator.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnail_manager.hpp"
#include "editor/assets/thumbnail/editor_thumbnail_render_service.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_project_cooker.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_upgrader.hpp"
#include "editor/plugin/editor_plugin_manager.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_panel_registry.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/panels/editor_primary_base.hpp"
#include "editor/ui/panels/log/editor_log_store.hpp"
#include "editor/ui/widgets/editor_splash_screen.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/data/vector.hpp>
#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/error_reporting.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/frame_allocator.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/platform/time.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/engine/perf_metrics.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/render/render_resources.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <tracy/Tracy.hpp>

namespace sfg
{
#define EDITOR_MEMORY_QUERY_INTERVAL_US 10000000
#define EDITOR_TEXTURE_STREAM_DELAY_US	250000

#define EDITOR_RAW_WHEEL_DELTA		120.0f
#define EDITOR_SPLASH_ASPECT_X		16.0f
#define EDITOR_SPLASH_ASPECT_Y		9.0f
#define EDITOR_SPLASH_MONITOR_SCALE 0.4f

	editor_app_t::editor_app_t()  = default;
	editor_app_t::~editor_app_t() = default;

	bool editor_app_t::init(const editor_app_config_t& config)
	{
		SFG_ASSERT(config.main_frame_budget_bytes != 0);
		SFG_ASSERT(config.renderer.frame_budget_bytes != 0);

		_config		= config;
		_tick_count = 0;

		engine_runtime_t& runtime = engine_runtime_t::get();

		editor_text_rasterization_t::set_subpixel_enabled(true);
		editor_directories_t::init_paths();

		if (!editor_upgrader_t::validate_editor_settings())
			return false;

		/* engine globals, init backend & engine & editor managers */
		runtime.init_globals(config.engine.global);

		if (!runtime.init_backend(config.engine.backend))
		{
			runtime.uninit_globals();
			return false;
		}

		if (!runtime.init())
		{
			runtime.uninit_backend();
			runtime.uninit_globals();
			return false;
		}

		editor_asset_manager_t::get().init();
		editor_panel_registry_t::get().init();

		/* resources & renderers init */

		runtime.get_resource_file_system().set_mode_directory("", editor_directories_t::get_editor_resource_cache().c_str());

		const editor_resource_preloader_t::init_params_t preload_params{
			.manifest_path = editor_directories_t::get_assets_manifest(),
			.assets_dir	   = editor_directories_t::get_editor_assets(),
			.cache_dir	   = editor_directories_t::get_editor_resource_cache(),
		};

		if (!_resource_preload.init(resource_manager_t::get(), preload_params))
		{
			_world_controller.uninit();
			runtime.uninit();
			runtime.uninit_backend();
			runtime.uninit_globals();
			return false;
		}

		gfx_backend_t& backend = gfx_backend_t::get();
		render_resources_t::get().drain_requests(0x80);
		resource_manager_t::get().flush();

		if (!_renderer.init(config.renderer))
		{
			_resource_preload.uninit();
			_world_controller.uninit();
			runtime.uninit();
			runtime.uninit_backend();
			runtime.uninit_globals();
			return false;
		}

		editor_surface_controller_t::get().init(_renderer, _payload_controller);

		frame_allocator_tls_t::init(config.main_frame_budget_bytes);
		editor_log_store_t::get().init();
		_work_controller.init();

		const string_t& last_project = editor_settings_t::get().last_project_path;

		if (!last_project.empty() && file_system_t::exists(last_project.c_str()))
		{
			if (editor_project_t::get().try_load(last_project.c_str()))
			{
				editor_settings_t::get().record_recent_project(editor_project_t::get()._runtime.path.c_str());
				editor_settings_t::get().save();
				switch_mode(editor_app_mode_e::splash);
			}
			else
			{
				SFG_ERR("failed loading last project {0}", last_project.c_str());
				switch_mode(editor_app_mode_e::project_creator);
			}
		}
		else
			switch_mode(editor_app_mode_e::project_creator);

		if (editor_surface_controller_t::get().is_empty())
		{
			_work_controller.uninit();
			editor_log_store_t::get().uninit();
			editor_surface_controller_t::get().uninit();
			_renderer.uninit();
			_resource_preload.uninit();
			runtime.uninit();
			runtime.uninit_backend();
			runtime.uninit_globals();
			frame_allocator_tls_t::uninit();
			return false;
		}

		_last_tick_us = time_t::get_cpu_microseconds();

		tick();
		return true;
	}

	void editor_app_t::uninit()
	{
		engine_runtime_t& runtime = engine_runtime_t::get();

		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();
		SFG_ASSERT(surfaces.is_empty());

		stop_render();
		resource_manager_t::get().flush();
		editor_plugin_manager_t::get().begin_shutdown();

		if (_mode == editor_app_mode_e::normal)
			uninit_normal_mode();
		else
		{
			_work_controller.wait_for_all();
			editor_plugin_manager_t::get().uninit();
		}

		_work_controller.uninit();
		_renderer.uninit();
		_resource_preload.uninit();

		SFG_ASSERT(_splash_work.is_null());

		editor_panel_registry_t::get().uninit();
		editor_asset_manager_t::get().uninit();
		surfaces.uninit();
		runtime.uninit();
		runtime.uninit_backend();
		runtime.uninit_globals();
		editor_log_store_t::get().uninit();

		frame_allocator_tls_t::uninit();
		_splash_work_status = {};
		_splash_displayed_progress_text.resize(0);
		_pending_project_path.resize(0);
		_pending_mode.store(editor_app_mode_e::none, std::memory_order_relaxed);
		_config = {};
		_mode	= editor_app_mode_e::none;
	}

	void editor_app_t::stop_render()
	{
		_renderer.end_render();
	}

	bool editor_app_t::init_normal_mode()
	{
		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();
		editor_project_t&			 proj	  = editor_project_t::get();

		if (!_file_watch_controller.init(proj._runtime.assets_path.c_str(), proj._runtime.cache_path.c_str(), proj._runtime.library_path.c_str()))
			return false;

		const editor_layout_t&		  layout		 = proj.layout;
		const editor_layout_window_t  default_window = {};
		const editor_layout_window_t* primary_window = &default_window;

		if (!layout.windows.empty())
		{
			const auto primary = std::find_if(layout.windows.begin(), layout.windows.end(), [](const editor_layout_window_t& window) { return window.is_primary; });
			SFG_ASSERT(primary != layout.windows.end());
			primary_window = &*primary;
		}

		const vec2u16_t primary_size = (primary_window->size.x == 0 || primary_window->size.y == 0) ? default_window.size : primary_window->size;

		const editor_plugin_manager_t& plugin		= editor_plugin_manager_t::get();
		const bool					   plugin_ready = plugin.is_loaded() && plugin.is_idle();
		_normal_world_load_pending					= proj.settings.last_world_guid != NULL_SID && !plugin_ready;

		stop_render();
		editor_mesh_generator_t::ensure_default_meshes();
		_command_system.init(_config.command_system);
		_world_controller.init(plugin_ready ? proj.settings.last_world_guid : NULL_SID, primary_size);

		surfaces.destroy_all_surfaces();
		const surface_handle_t payload_surface = surfaces.create_surface({0, 0}, {160, 24}, editor_surface_type_e::payload);

		if (payload_surface.is_null())
		{
			_world_controller.uninit();
			_command_system.uninit();
			_file_watch_controller.uninit();
			return false;
		}

		_payload_controller.init(surfaces.get_surface(payload_surface));
		_payload_controller.set_unhandled_listener(editor_surface_controller_t::on_payload_unhandled, this);

		editor_asset_thumbnail_manager_t::get().init();
		editor_thumbnail_render_service_t::get().init();

		const auto cleanup = [this]() {
			editor_surface_controller_t::get().destroy_all_surfaces();
			editor_thumbnail_render_service_t::get().uninit();
			editor_asset_thumbnail_manager_t::get().uninit();
			_world_controller.uninit();
			_command_system.uninit();
			_file_watch_controller.uninit();
		};

		const surface_handle_t primary_handle = surfaces.create_surface(primary_window->pos, primary_size, editor_surface_type_e::primary);

		if (primary_handle.is_null())
		{
			cleanup();
			return false;
		}

		process_t::set_window_maximized(surfaces.get_surface(primary_handle).runtime->window_handle, primary_window->maximized);

		if (layout.windows.empty())
			editor_layout_t::load_surface_default_layout(surfaces.get_surface(primary_handle));
		else
		{
			if (!surfaces.load_surface_dock_layout(surfaces.get_surface(primary_handle), primary_window->dock_layout))
				editor_layout_t::load_surface_default_layout(surfaces.get_surface(primary_handle));

			surfaces.load_primary_main_toolbar(surfaces.get_surface(primary_handle), primary_window->main_toolbar);

			for (const editor_layout_window_t& window : layout.windows)
			{
				if (&window == primary_window)
					continue;

				const vec2u16_t		   secondary_size	= (window.size.x == 0 || window.size.y == 0) ? vec2u16_t{1920, 1080} : window.size;
				const surface_handle_t secondary_handle = surfaces.create_surface(window.pos, secondary_size, editor_surface_type_e::secondary);

				if (secondary_handle.is_null())
				{
					cleanup();
					return false;
				}

				process_t::set_window_maximized(surfaces.get_surface(secondary_handle).runtime->window_handle, window.maximized);

				if (!surfaces.load_surface_dock_layout(surfaces.get_surface(secondary_handle), window.dock_layout))
					surfaces.destroy_surface(secondary_handle);
			}
		}

		surfaces.get_main_surface().primary->set_current_project_name(proj._runtime.name.c_str());

		surfaces.tick_surfaces(0.016f);

		editor_project_cooker_t::get().init();
		_mcp_server.init();

		return true;
	}

	void editor_app_t::uninit_normal_mode()
	{
		_mcp_server.uninit();
		editor_plugin_manager_t::get().begin_shutdown();
		_file_watch_controller.uninit();

		editor_asset_manager_t::get().get_importer().flush();
		_work_controller.wait_for_all();

		editor_project_cooker_t::get().uninit();

		editor_thumbnail_render_service_t::get().uninit();
		editor_asset_thumbnail_manager_t::get().uninit();
		_world_controller.uninit();
		_command_system.uninit();
		editor_plugin_manager_t::get().uninit();

		_stream_notification	   = {};
		_normal_world_load_pending = false;
	}

	void editor_app_t::update_texture_stream_notification(i64 now_us)
	{
		const texture_stream_progress_t	  progress		= resource_manager_t::get().get_texture_streamer().get_progress();
		editor_notification_controller_t& notifications = editor_notification_controller_t::get();

		if (progress.completed == progress.requested || now_us - progress.started_us < EDITOR_TEXTURE_STREAM_DELAY_US)
		{
			if (!_stream_notification.is_null())
			{
				notifications.dismiss_notification(_stream_notification);
				_stream_notification = {};
			}

			return;
		}

		const bool active = notifications.is_active(_stream_notification);

		if (active && _stream_requested == progress.requested && _stream_completed == progress.completed)
			return;

		_stream_requested	   = progress.requested;
		_stream_completed	   = progress.completed;
		const f32 fraction	   = static_cast<f32>(progress.completed) / static_cast<f32>(progress.requested);
		char	  subtitle[64] = {};
		std::snprintf(subtitle, sizeof(subtitle), "%u / %u textures", progress.completed, progress.requested);

		if (active)
		{
			notifications.update_work_notification_progress(_stream_notification, fraction, subtitle);
			return;
		}

		_stream_notification = notifications.push_work_notification({
			.title			   = "Streaming Textures",
			.subtitle		   = subtitle,
			.progress		   = fraction,
			.show_progress_bar = true,
		});
	}

	void editor_app_t::switch_mode(editor_app_mode_e mode)
	{
		if (_mode == mode)
			return;

		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();

		if (_mode == editor_app_mode_e::normal)
			editor_plugin_manager_t::get().begin_shutdown();

		if (mode != editor_app_mode_e::normal)
			surfaces.destroy_all_surfaces();

		if (_mode == editor_app_mode_e::normal)
			uninit_normal_mode();

		if (mode == editor_app_mode_e::splash && !_pending_project_path.empty())
		{
			const string_t target_path = std::move(_pending_project_path);
			_pending_project_path.resize(0);

			if (editor_project_t::get().try_load(target_path.c_str()))
			{
				editor_settings_t::get().record_recent_project(editor_project_t::get()._runtime.path.c_str());
				editor_settings_t::get().save();
			}
			else
			{
				SFG_ERR("failed loading project {0}", target_path.c_str());
				mode = editor_app_mode_e::project_creator;
			}
		}

		if (mode == editor_app_mode_e::splash)
		{
			if (!error_reporting_t::get().set_project_name(editor_project_t::get()._runtime.name.c_str()))
				SFG_THROW("could not open the project error log");
		}
		else if (mode == editor_app_mode_e::project_creator)
		{
			if (!error_reporting_t::get().set_project_name("Editor"))
				SFG_THROW("could not open the editor error log");
		}

		if (mode == editor_app_mode_e::normal)
		{
			if (!init_normal_mode())
			{
				surfaces.destroy_all_surfaces();
				editor_plugin_manager_t::get().begin_shutdown();
				editor_plugin_manager_t::get().uninit();
				_mode = editor_app_mode_e::none;
				return;
			}
		}
		else if (mode == editor_app_mode_e::splash || mode == editor_app_mode_e::project_creator)
		{
			vector_t<monitor_info_t> monitors = {};
			process_t::get_all_monitors(monitors);
			const monitor_info_t& monitor = process_t::find_primary_monitor(monitors);

			const u16		height = static_cast<u16>(static_cast<f32>(monitor.work_size.y) * EDITOR_SPLASH_MONITOR_SCALE);
			const u16		width  = static_cast<u16>(static_cast<f32>(height) * EDITOR_SPLASH_ASPECT_X / EDITOR_SPLASH_ASPECT_Y);
			const vec2u16_t size   = {width, height};
			const vec2i16_t pos	   = {
				static_cast<i16>(monitor.position.x + static_cast<i16>((monitor.work_size.x - width) / 2)),
				static_cast<i16>(monitor.position.y + static_cast<i16>((monitor.work_size.y - height) / 2)),
			};

			surfaces.create_surface(pos, size, mode == editor_app_mode_e::splash ? editor_surface_type_e::splash : editor_surface_type_e::project_creator);

			if (mode == editor_app_mode_e::splash)
			{
				editor_project_t& proj = editor_project_t::get();
				editor_plugin_manager_t::get().init(proj._runtime);

				engine_runtime_t::get().get_resource_file_system().set_mode_directory(proj._runtime.cache_path.c_str(), editor_directories_t::get_editor_resource_cache().c_str());

				_splash_work_status = {};
				_splash_displayed_progress_text.resize(0);
				_splash_work = _work_controller.submit_work({
					.fn =
						[](editor_work_context_t& context, void* user_data) {
							(void)user_data;

							if (!editor_asset_manager_t::get().ensure_project_assets(context))
								return false;

							context.set_progress(0.96f, "Checking thumbnails");
							editor_asset_thumbnail_manager_t::get().enqueue_stale_render_thumbnails();
							editor_plugin_manager_t::get().prepare_startup(context);
							return true;
						},
					.completed =
						[](editor_work_handle_t handle, editor_work_state_e state, void* user_data) {
							editor_app_t& app = *static_cast<editor_app_t*>(user_data);

							SFG_ASSERT(handle == app._splash_work);

							app._splash_work = {};

							if (state == editor_work_state_e::failed)
							{
								editor_plugin_manager_t::get().begin_shutdown();
								editor_plugin_manager_t::get().uninit();
								app.request_switch_mode(editor_app_mode_e::project_creator);
								return;
							}

							editor_plugin_manager_t::get().complete_startup();
							app.request_switch_mode(editor_app_mode_e::normal);
						},
					.user_data		= this,
					.initial_status = "Validating project assets",
				});
			}
		}

		_mode = mode;
	}

	void editor_app_t::request_switch_mode(editor_app_mode_e mode)
	{
		_pending_mode.store(mode, std::memory_order_release);
	}

	void editor_app_t::request_switch_project(const char* path)
	{
		if (path == nullptr || path[0] == '\0')
			return;

		if (_mode == editor_app_mode_e::normal)
		{
			if (_world_controller.is_discard_confirm_pending())
				return;

			_pending_project_path = path;
			_world_controller.confirm_main_world_discard(on_confirm_switch_project, this, on_cancel_switch_project);
			return;
		}

		_pending_project_path = path;
		_pending_mode.store(editor_app_mode_e::splash, std::memory_order_release);
	}

	void editor_app_t::on_confirm_switch_project(void* user_data)
	{
		static_cast<editor_app_t*>(user_data)->_pending_mode.store(editor_app_mode_e::splash, std::memory_order_release);
	}

	void editor_app_t::on_cancel_switch_project(void* user_data)
	{
		static_cast<editor_app_t*>(user_data)->_pending_project_path.resize(0);
	}

	void editor_app_t::set_debug_mode(bool enabled)
	{
		_debug_mode = enabled;
		editor_surface_controller_t::get().set_debug_mode(enabled);
	}

	void editor_app_t::set_text_subpixel_enabled(bool enabled)
	{
		editor_text_rasterization_t::set_subpixel_enabled(enabled);
		editor_surface_controller_t::get().set_text_subpixel_enabled();
	}

	void editor_app_t::create_payload(const char* text, editor_payload_type_e type, void* user_ptr, vec2u16_t size_value)
	{
		_payload_controller.create_payload(text, type, user_ptr, size_value);
	}

	void editor_app_t::tick()
	{
		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();
		bool						 tick	  = true;

#ifdef TRACY_ENABLE
		tracy::SetThreadName("main");
#endif

		const i64 start_cpu_microseconds			 = time_t::get_cpu_microseconds();
		i64		  next_memory_query_cpu_microseconds = start_cpu_microseconds;
		perf_metrics_t::get().set_main_frame_count(0);
		perf_metrics_t::get().set_elapsed_time_microseconds(0);

		while (tick)
		{
			++_tick_count;

			const i64 main_thread_start_us = time_t::get_cpu_microseconds();

			if (main_thread_start_us >= next_memory_query_cpu_microseconds)
			{
				u64		   ram_usage_bytes = 0;
				const bool queried		   = process_t::get_memory_usage_bytes(ram_usage_bytes);

				if (queried)
					perf_metrics_t::get().set_ram_usage_bytes(ram_usage_bytes);

				next_memory_query_cpu_microseconds = main_thread_start_us + EDITOR_MEMORY_QUERY_INTERVAL_US;
			}

			editor_project_t& project = editor_project_t::get();

			render_resources_t::get().recycle_handles();
			frame_allocator_tls_t::reset();
			perf_metrics_t::get().acquire_render_metrics();

			const editor_app_mode_e pending_mode = _pending_mode.exchange(editor_app_mode_e::none, std::memory_order_acquire);

			if (pending_mode != editor_app_mode_e::none)
			{
				switch_mode(pending_mode);
			}

			process_t::pump_os_messages();

			resource_manager_t::get().flush();
			_work_controller.tick();

			if (_mode == editor_app_mode_e::normal)
			{
				_file_watch_controller.tick();
				editor_asset_manager_t::get().process_file_changes(_file_watch_controller.get_changes());
				editor_plugin_manager_t::get().process_file_changes(_file_watch_controller.get_changes());

				if (_normal_world_load_pending && editor_plugin_manager_t::get().is_loaded() && editor_plugin_manager_t::get().is_idle())
				{
					_normal_world_load_pending = false;

					if (!_world_controller.load_main_world(project.settings.last_world_guid))
						_world_controller.load_main_world(NULL_SID);
				}

				editor_asset_manager_t::get().tick();

				if (!editor_asset_manager_t::get().get_importer().is_busy())
					editor_asset_thumbnail_manager_t::get().tick();
			}

			if (_mode == editor_app_mode_e::normal)
			{
				const project_settings_t& settings = engine_runtime_t::get().get_project_settings();

				_world_controller.tick(settings.world_tick_rate, settings.world_physics_rate, settings.max_sim_steps);
				_mcp_server.tick();
				editor_plugin_manager_t::get().tick();
			}

			if (_mode == editor_app_mode_e::splash)
			{
				if (!_splash_work.is_null())
					_work_controller.get_work_status(_splash_work, _splash_work_status);

				for (editor_surface_t& surface : surfaces)
				{
					if (surface.type != editor_surface_type_e::splash)
						continue;

					surface.splash->update_progress(_splash_work_status.progress);

					if (_splash_work_status.text != _splash_displayed_progress_text)
					{
						_splash_displayed_progress_text = _splash_work_status.text;
						surface.splash->update_progress_text(_splash_displayed_progress_text.c_str());
					}

					break;
				}
			}

			if (_mode == editor_app_mode_e::normal)
			{
				_payload_controller.tick();
			}

			const i64 now = time_t::get_cpu_microseconds();
			const f32 dt  = static_cast<f32>(now - _last_tick_us) / 1.0e6f;
			_last_tick_us = now;

			engine_runtime_t::get().tick();
			editor_log_store_t::get().drain();

			if (_mode == editor_app_mode_e::normal)
				update_texture_stream_notification(now);

			surfaces.tick_surfaces(dt);

			if (surfaces.is_empty())
			{
				tick = false;
				break;
			}

			_renderer.ensure_render(_world_controller);

			const i64		frame_end_cpu_microseconds = time_t::get_cpu_microseconds();
			const i64		main_thread_time_us		   = frame_end_cpu_microseconds - main_thread_start_us;
			perf_metrics_t& metrics					   = perf_metrics_t::get();
			metrics.set_main_frame_count(_tick_count);
			metrics.set_elapsed_time_microseconds(frame_end_cpu_microseconds - start_cpu_microseconds);
			metrics.add_metric_main(SFG_PERF_METRIC_MAIN_THREAD_TIME, {.name = "CPU", .value = main_thread_time_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::main_thread});
			metrics.add_metric_main(SFG_PERF_METRIC_MAIN_THREAD_FPS, {.name = "FPS", .value = main_thread_time_us == 0 ? 0 : 1000000 / main_thread_time_us, .category = perf_metric_category_e::main_thread});
			FrameMarkNamed("main");
		}
	}

}
