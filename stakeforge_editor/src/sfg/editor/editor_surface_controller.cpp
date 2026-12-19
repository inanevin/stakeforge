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
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_renderer.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_modal_controller.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/ui/notification/editor_notification_overlay.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_panel.hpp"
#include "editor/ui/panels/editor_panel_registry.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/panels/editor_primary_base.hpp"
#include "editor/ui/panels/editor_secondary_base.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_splash_screen.hpp"
#include "editor/ui/widgets/editor_widget_project_creator.hpp"
#include "editor/ui/widgets/editor_widget_world_view.hpp"
#include "editor/ui/widgets/editor_widget_window_frame.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>
#include <tracy/Tracy.hpp>

namespace sfg
{
#define PANEL_WINDOW_DEFAULT_SCALE	0.6f
#define SURFACE_RESIZE_BORDER_WIDTH 4.0f

	namespace
	{
		bool g_focus_main_world_view = false;

		editor_panel_t* find_panel_in_surface(editor_surface_t& surface, sid_t type_id, sid_t sub_item_id)
		{
			if (surface.type == editor_surface_type_e::primary)
				return surface.primary->get_dock_widget().find_panel(type_id, sub_item_id);

			if (surface.type == editor_surface_type_e::secondary)
				return surface.secondary->get_dock_widget().find_panel(type_id, sub_item_id);
			return nullptr;
		}

		bool select_panel_in_surface(editor_surface_t& surface, editor_panel_t* panel)
		{
			if (surface.type == editor_surface_type_e::primary)
				return surface.primary->get_dock_widget().select_panel(panel);

			if (surface.type == editor_surface_type_e::secondary)
				return surface.secondary->get_dock_widget().select_panel(panel);
			return false;
		}

		bool add_panel_to_existing_type_leaf(editor_surface_t& surface, editor_panel_t* panel)
		{
			if (surface.type == editor_surface_type_e::primary)
				return surface.primary->get_dock_widget().dock_node_add_panel_to_existing_type_leaf(panel);

			if (surface.type == editor_surface_type_e::secondary)
				return surface.secondary->get_dock_widget().dock_node_add_panel_to_existing_type_leaf(panel);
			return false;
		}

		void on_project_selected(const char* path, void* user_data)
		{
			static_cast<editor_app_t*>(user_data)->request_switch_project(path);
		}
	}

	void editor_surface_controller_t::init(editor_renderer_t& renderer, editor_payload_controller_t& payload_controller)
	{
		_renderer			= &renderer;
		_payload_controller = &payload_controller;

		_debug_mode				= false;
		_force_close_primary	= false;
		_cursor_capture_surface = {};
		_cursor_capture			= editor_cursor_capture_e::none;
	}

	void editor_surface_controller_t::uninit()
	{
		SFG_ASSERT(_surfaces.empty());

		_surfaces.resize_zero();

		_renderer			= nullptr;
		_payload_controller = nullptr;

		_debug_mode				= false;
		_force_close_primary	= false;
		_cursor_capture_surface = {};
		_cursor_capture			= editor_cursor_capture_e::none;
	}

	bool editor_surface_controller_t::load_surface_dock_layout(editor_surface_t& surface, const string_t& dock_layout)
	{
		const nlohmann::json doc = nlohmann::json::parse(dock_layout, nullptr, false);

		if (doc.is_discarded() || !doc.is_object())
			return false;

		if (surface.type == editor_surface_type_e::primary)
			return surface.primary->get_dock_widget().from_json(doc);

		if (surface.type == editor_surface_type_e::secondary)
		{
			const bool loaded = surface.secondary->get_dock_widget().from_json(doc);

			if (loaded)
				surface.secondary->get_dock_widget().remember_window_size();

			return loaded;
		}

		return false;
	}

	void editor_surface_controller_t::load_primary_main_toolbar(editor_surface_t& surface, const string_t& main_toolbar)
	{
		const nlohmann::json doc = nlohmann::json::parse(main_toolbar, nullptr, false);

		if (doc.is_discarded() || !doc.is_object())
			return;

		surface.primary->get_main_toolbar().deserialize(doc);
	}

	void editor_surface_controller_t::set_debug_mode(bool enabled)
	{
		_debug_mode = enabled;

		for (editor_surface_t& surface : _surfaces)
			surface.ui->set_debug_draw(enabled);
	}

	void editor_surface_controller_t::set_text_subpixel_enabled()
	{
		const ui::glyph_raster_mode_e raster_mode = editor_text_rasterization_t::get_rasterization_type();

		for (editor_surface_t& surface : _surfaces)
			surface.ui->get_paint().set_text_raster_mode(raster_mode);
	}

	bool editor_surface_controller_t::focus_main_world_view()
	{
		editor_panel_world_t* const world_panel = static_cast<editor_panel_world_t*>(find_panel(EDITOR_PANEL_TYPE_WORLD));
		if (world_panel == nullptr)
			return false;

		world_panel->get_ui().get_input().set_focus(world_panel->get_world_view().get_view_widget(), false);
		return true;
	}

	void editor_surface_controller_t::request_focus_main_world_view()
	{
		g_focus_main_world_view = true;
	}

	void editor_surface_controller_t::begin_editor_camera_cursor_capture(window_runtime_t& runtime)
	{
		SFG_ASSERT(_cursor_capture == editor_cursor_capture_e::none);

		capture_cursor(get_surface_handle_by_runtime(runtime), editor_cursor_capture_e::editor_camera);
	}

	void editor_surface_controller_t::end_editor_camera_cursor_capture(window_runtime_t& runtime)
	{
		SFG_ASSERT(_cursor_capture == editor_cursor_capture_e::editor_camera);
		SFG_ASSERT(_cursor_capture_surface == get_surface_handle_by_runtime(runtime));

		release_cursor();
	}

	void editor_surface_controller_t::capture_cursor(surface_handle_t surface_handle, editor_cursor_capture_e capture)
	{
		SFG_ASSERT(_cursor_capture == editor_cursor_capture_e::none);
		SFG_ASSERT(capture != editor_cursor_capture_e::none);

		editor_surface_t& surface = _surfaces.get(surface_handle);

		process_t::set_cursor_confinement(surface.runtime->window_handle, window_cursor_confinement_e::pointer);
		process_t::set_cursor_visible(surface.runtime->window_handle, false);
		_cursor_capture_surface = surface_handle;
		_cursor_capture			= capture;
	}

	void editor_surface_controller_t::release_cursor()
	{
		SFG_ASSERT(_cursor_capture != editor_cursor_capture_e::none);

		editor_surface_t& surface = _surfaces.get(_cursor_capture_surface);

		process_t::set_cursor_confinement(surface.runtime->window_handle, window_cursor_confinement_e::none);
		process_t::set_cursor_visible(surface.runtime->window_handle, true);
		_cursor_capture_surface = {};
		_cursor_capture			= editor_cursor_capture_e::none;
	}

	bool editor_surface_controller_t::is_any_modal_active() const
	{
		for (const editor_surface_t& surface : _surfaces)
		{
			if (surface.modal_controller->is_visible())
				return true;
		}

		return false;
	}

	void editor_surface_controller_t::on_window_event(void* hwnd, const window_event_t& ev, void* user_data)
	{
		window_runtime_t&			 runtime  = *static_cast<window_runtime_t*>(user_data);
		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();

		if (ev.type == window_event_type_e::resize)
		{
			editor_surface_t& surface = surfaces.get_surface_by_runtime(runtime);

			if (surface.type == editor_surface_type_e::secondary)
				surface.secondary->get_dock_widget().remember_window_size();
		}

		surfaces._input_router.on_window_event(runtime, ev);
	}

	bool editor_surface_controller_t::on_window_client_hit_test(window_runtime_t& runtime, const vec2i16_t& pos, void*)
	{
		editor_surface_t& surface = editor_surface_controller_t::get().get_surface_by_runtime(runtime);

		if (surface.type == editor_surface_type_e::splash || surface.type == editor_surface_type_e::project_creator)
			return false;

		if (surface.type == editor_surface_type_e::primary)
			return surface.primary->is_window_drag_region(pos);

		if (surface.type == editor_surface_type_e::secondary)
			return surface.window_frame->is_window_drag_region(pos);
		return false;
	}

	void editor_surface_controller_t::on_surface_root_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		window_runtime_t& runtime	= *static_cast<window_runtime_t*>(user_data);
		runtime.resize_border_width = runtime.has_flag(window_runtime_flags_e::maximized) ? 0 : static_cast<u16>(math::ceil(SURFACE_RESIZE_BORDER_WIDTH * ui.get_dpi_scale()));

		const f32	  margin  = static_cast<f32>(runtime.resize_border_width) / ui.get_ui_scale();
		const vec4f_t margins = {margin, margin, margin, margin};

		if (ui.get_tree().in_const(id).child_margins != margins)
			ui.get_tree().in(id).child_margins = margins;
	}

	void editor_surface_controller_t::on_confirm_close_primary(void* user_data)
	{
		editor_surface_controller_t& surfaces = *static_cast<editor_surface_controller_t*>(user_data);
		surfaces._force_close_primary		  = true;
		surfaces.get_main_surface().runtime->set_flag(window_runtime_flags_e::close_requested);
	}

	void editor_surface_controller_t::on_payload_unhandled(const editor_payload_t& payload, void*)
	{
		if (payload.type != editor_payload_type_e::panel)
			return;

		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();
		editor_panel_t*				 panel	  = static_cast<editor_panel_t*>(payload.user_ptr);
		vec2u16_t					 size	  = payload.size_value;

		if (size.x == 0 || size.y == 0)
			size = {640, 480};
		size.y = static_cast<u16>(size.y + editor_theme_t::get().item_height);

		const surface_handle_t surface_handle = surfaces.create_surface(payload.pos, size, editor_surface_type_e::secondary);

		if (surface_handle.is_null())
			return;

		editor_surface_t&		 surface = surfaces.get_surface(surface_handle);
		dock_widget_t&			 dock	 = surface.secondary->get_dock_widget();
		const dock_node_handle_t leaf	 = dock.create_leaf_node(dock.get_root());
		dock.set_root_node(leaf);
		dock.dock_node_add_panel(leaf, panel);
	}

	surface_handle_t editor_surface_controller_t::create_surface(const vec2i16_t& pos, const vec2u16_t& size, editor_surface_type_e type)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		_renderer->end_render();

		if (size.x == 0 || size.y == 0)
		{
			SFG_ERR("can't create a surface with zero size.");
			return {};
		}

		unique_t<window_runtime_t> runtime		= make_unique<window_runtime_t>();
		const window_style_e	   window_style = type == editor_surface_type_e::payload ? window_style_e::alpha : window_style_e::borderless;

		if (!process_t::create_window("Stakeforge Editor", pos, size, window_style, 0.75f, type == editor_surface_type_e::payload, *runtime))
		{
			SFG_ERR("failed creating editor surface window!");
			return {};
		}

		const surface_handle_t handle  = _surfaces.add();
		editor_surface_t&	   surface = _surfaces.get(handle);

		surface.type	= type;
		surface.runtime = std::move(runtime);
		surface.runtime->set_flag(window_runtime_flags_e::high_frequency_input);

		surface.ui = make_unique<ui::ui_context_t>();

		surface.ui->init({
			.canvas =
				{
					.vertex_pool_budget_bytes = 2 << 20,
					.index_pool_budget_bytes  = 1 << 20,
					.draw_capacity			  = 16384,
				},
			.user_ui_scale			   = editor_settings_t::get().configurable.editor_ui_scale,
			.dpi_scale				   = surface.runtime->monitor_info.dpi_scale,
			.max_widgets			   = 48000,
			.text_pool_budget_bytes	   = 1024 * 1024,
			.snapshot_vertex_max_bytes = 2 << 20,
			.snapshot_index_max_bytes  = 1 << 20,
		});

		surface.ui->get_paint().set_pipelines({
			.default_pipeline = "shaders/editor/editor_ui.hlsl"_hs,
			.text_pipeline	  = "shaders/editor/editor_ui_text.hlsl"_hs,
			.texture_pipeline = "shaders/editor/editor_ui_texture.hlsl"_hs,
		});

		surface.ui->set_debug_draw(_debug_mode);

		surface.root = surface.ui->allocate_widget();
		surface.ui->set_widget_debug_name(surface.root, "surface_root");
		surface.ui->get_tree().attach(surface.ui->get_root(), surface.root);

		ui::layout_in_t& surface_root_in = surface.ui->get_tree().in(surface.root);
		surface_root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		surface_root_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		surface_root_in.size_value		 = {1.0f, 1.0f};
		surface_root_in.flow			 = ui::flow_e::column;
		surface_root_in.child_spacing	 = 0.0f;
		surface_root_in.child_margins	 = {0.0f, 0.0f, 0.0f, 0.0f};

		editor_theme_t& theme = editor_theme_t::get();

		if (window_style == window_style_e::borderless)
		{
			surface.ui->get_paint().set_rect(surface.root, {.fill_color_a = theme.color_frame_dark, .fill_color_b = theme.color_frame_dark});
			surface.ui->set_pre_layout_tick(surface.root, on_surface_root_tick, surface.runtime.get());
			on_surface_root_tick(*surface.ui, surface.root, 0.0f, surface.runtime.get());
		}

		surface.content_root = surface.root;

		if (surface.type == editor_surface_type_e::secondary || surface.type == editor_surface_type_e::project_creator)
		{
			surface.window_frame = make_unique<editor_widget_window_frame_t>();
			surface.window_frame->init(*surface.ui, surface.root, {.runtime = surface.runtime.get(), .only_close = surface.type == editor_surface_type_e::project_creator});

			surface.owner_root = surface.ui->allocate_widget();
			surface.ui->set_widget_debug_name(surface.owner_root, "surface_owner_root");
			surface.ui->get_tree().attach(surface.root, surface.owner_root);

			ui::layout_in_t& owner_root_in = surface.ui->get_tree().in(surface.owner_root);
			owner_root_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
			owner_root_in.size_mode_y	   = ui::axis_mode_e::fill;
			owner_root_in.size_value	   = {1.0f, 1.0f};
			owner_root_in.flow			   = ui::flow_e::column;
			owner_root_in.child_margins	   = {1, 1, 1, 1};

			const ui::vg_rect_paint_t owner_paint = {
				.fill_color_a = theme.color_frame_dark,
				.fill_color_b = theme.color_frame_dark,
			};

			surface.ui->get_paint().set_rect(surface.owner_root, owner_paint);

			surface.content_root = surface.ui->allocate_widget();
			surface.ui->set_widget_debug_name(surface.content_root, "surface_content_root");
			surface.ui->get_tree().attach(surface.owner_root, surface.content_root);

			ui::layout_in_t& content_root_in = surface.ui->get_tree().in(surface.content_root);
			content_root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
			content_root_in.size_mode_y		 = ui::axis_mode_e::fill;
			content_root_in.size_value		 = {1.0f, 1.0f};
			content_root_in.flow			 = ui::flow_e::column;
			content_root_in.child_spacing	 = 0.0f;
			content_root_in.child_margins	 = {0.0f, 0.0f, 0.0f, 0.0f};
		}

		surface.tooltip_controller = make_unique<editor_tooltip_controller_t>();
		surface.tooltip_controller->init(*surface.ui);

		surface.modal_controller = make_unique<editor_modal_controller_t>();
		surface.modal_controller->init(*surface.ui);

		surface.popup_controller = make_unique<editor_popup_controller_t>();
		surface.popup_controller->init(*surface.ui);

		surface.action_menu_controller = make_unique<editor_action_menu_controller_t>();
		surface.action_menu_controller->init(*surface.ui);

		if (surface.type == editor_surface_type_e::primary)
		{
			surface.notification_overlay = make_unique<editor_notification_overlay_t>();
			surface.notification_overlay->init(*surface.ui);
			editor_notification_controller_t::get().bind_overlay(*surface.notification_overlay);
		}

		if (surface.type == editor_surface_type_e::primary)
		{
			surface.primary = make_unique<editor_primary_base_t>();
			surface.primary->init(*surface.ui, surface.content_root, *surface.runtime);
		}
		else if (surface.type == editor_surface_type_e::secondary)
		{
			surface.secondary = make_unique<editor_secondary_base_t>();
			surface.secondary->init(*surface.ui, surface.content_root, *surface.runtime);
		}
		else if (surface.type == editor_surface_type_e::splash)
		{
			surface.splash = make_unique<editor_splash_screen_t>();
			surface.splash->init(*surface.ui, surface.content_root, {.owner_size = surface.runtime->size});
		}
		else if (surface.type == editor_surface_type_e::project_creator)
		{
			surface.project_creator = make_unique<editor_widget_project_creator_t>();
			surface.project_creator->init(*surface.ui, surface.content_root, {.on_project_selected = on_project_selected, .user_data = &editor_app_t::get()});
		}

		surface.swapchain	   = _renderer->create_swapchain(surface.runtime->window_handle, surface.runtime->platform_handle, surface.runtime->monitor_info.dpi_scale, surface.runtime->size, surface.ui.get());
		surface.swapchain_size = surface.runtime->size;

		surface.runtime->event_callback			   = &editor_surface_controller_t::on_window_event;
		surface.runtime->event_callback_user_data  = surface.runtime.get();
		surface.runtime->client_hit_test_callback  = &editor_surface_controller_t::on_window_client_hit_test;
		surface.runtime->client_hit_test_user_data = this;

		return handle;
	}

	void editor_surface_controller_t::destroy_surface(surface_handle_t handle)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		_renderer->end_render();

		editor_surface_t& surface = _surfaces.get(handle);

		surface.runtime->event_callback			   = nullptr;
		surface.runtime->event_callback_user_data  = nullptr;
		surface.runtime->client_hit_test_callback  = nullptr;
		surface.runtime->client_hit_test_user_data = nullptr;

		_input_router.release_game_input(handle);
		_input_router.reset_game_cursor(handle);

		if (handle == _cursor_capture_surface)
			editor_widget_world_view_t::reset_camera_input(*surface.runtime);

		if (surface.type == editor_surface_type_e::primary)
		{
			save_layout();
		}
		else if (surface.type == editor_surface_type_e::secondary)
		{
			surface.secondary->get_dock_widget().remember_window_size();
		}

		if (surface.type == editor_surface_type_e::primary)
			surface.primary->uninit();
		else if (surface.type == editor_surface_type_e::secondary)
			surface.secondary->uninit();
		else if (surface.type == editor_surface_type_e::payload)
			_payload_controller->uninit();
		else if (surface.type == editor_surface_type_e::splash)
			surface.splash->uninit();
		else if (surface.type == editor_surface_type_e::project_creator)
			surface.project_creator->uninit();

		if (surface.window_frame)
			surface.window_frame->uninit();

		surface.ui->deallocate_widget(surface.root);

		if (surface.notification_overlay)
		{
			editor_notification_controller_t::get().unbind_overlay(*surface.notification_overlay);
			surface.notification_overlay->uninit();
		}

		surface.tooltip_controller->uninit();
		surface.popup_controller->uninit();
		surface.modal_controller->uninit();
		surface.action_menu_controller->uninit();
		surface.ui->uninit();
		surface.ui.reset();
		_renderer->destroy_swapchain(surface.swapchain);
		surface.swapchain = {};
		process_t::destroy_window(surface.runtime->window_handle);
		_surfaces.remove(handle);
	}

	void editor_surface_controller_t::destroy_all_surfaces()
	{
		frame_vector_t<surface_handle_t> destroy_handles = {};
		frame_vector_t<surface_handle_t> payload_handles = {};

		for (u16 i = 0; i < _surfaces.head(); ++i)
		{
			if (!_surfaces.is_active(i))
				continue;

			const surface_handle_t	handle	= _surfaces.get_handle(i);
			const editor_surface_t& surface = _surfaces.get(handle);

			if (surface.type == editor_surface_type_e::payload)
				payload_handles.push_back(handle);
			else
				destroy_handles.push_back(handle);
		}

		for (surface_handle_t handle : destroy_handles)
			destroy_surface(handle);

		for (surface_handle_t handle : payload_handles)
			destroy_surface(handle);

		_force_close_primary = false;
	}

	void editor_surface_controller_t::tick_surfaces(f32 dt)
	{
		ZoneScoped;

		const f32 editor_ui_scale = editor_settings_t::get().configurable.editor_ui_scale;
		const u16 surface_head	  = _surfaces.head();

		for (u16 i = 0; i < surface_head; ++i)
		{
			if (!_surfaces.is_active(i))
				continue;

			const surface_handle_t handle  = _surfaces.get_handle(i);
			editor_surface_t&	   surface = _surfaces.get(handle);

			if (surface.runtime->has_flag(window_runtime_flags_e::close_requested))
			{
				const bool primary = surface.type == editor_surface_type_e::primary;

				if (primary && editor_world_controller_t::is_initialized() && !_force_close_primary)
				{
					surface.runtime->remove_flag(window_runtime_flags_e::close_requested);
					editor_world_controller_t::get().confirm_main_world_discard(on_confirm_close_primary, this);
				}

				if (!primary || !editor_world_controller_t::is_initialized() || _force_close_primary)
				{
					_force_close_primary = false;
					destroy_surface(handle);

					if (primary)
					{
						destroy_all_surfaces();
						return;
					}

					continue;
				}
			}

			const bool minimized = surface.runtime->has_flag(window_runtime_flags_e::minimized);
			const bool hidden	 = surface.runtime->is_hidden;

			if (minimized != surface.is_minimized)
			{
				surface.is_minimized = minimized;
				_renderer->end_render();
				_renderer->set_swapchain_minimized(surface.swapchain, minimized);

				if (editor_panel_t* panel = find_panel_in_surface(surface, EDITOR_PANEL_TYPE_WORLD, 0))
					static_cast<editor_panel_world_t*>(panel)->set_surface_minimized(minimized);
			}

			if (hidden != surface.is_hidden)
			{
				surface.is_hidden = hidden;
				_renderer->end_render();
				_renderer->set_swapchain_visible(surface.swapchain, !hidden);
			}

			if (!minimized && !hidden && surface.runtime->size != surface.swapchain_size)
			{
				_renderer->end_render();
				_renderer->resize_swapchain(surface.swapchain, surface.runtime->size, surface.runtime->monitor_info.dpi_scale);
				surface.swapchain_size = surface.runtime->size;
			}

			if (!minimized && !hidden)
			{
				const vec4f_t			screen	   = {0.0f, 0.0f, static_cast<f32>(surface.swapchain_size.x), static_cast<f32>(surface.swapchain_size.y)};
				const f32				dpi_scale  = surface.runtime->monitor_info.dpi_scale > 0.0f ? surface.runtime->monitor_info.dpi_scale : 1.0f;
				ui::ui_context_t* const surface_ui = surface.ui.get();

				surface_ui->set_user_ui_scale(editor_ui_scale);
				surface_ui->tick(screen, dpi_scale, dt);
				surface_ui->publish_frame();
			}
		}

		if (g_focus_main_world_view)
		{
			g_focus_main_world_view = false;
			focus_main_world_view();
		}
	}

	void editor_surface_controller_t::save_layout()
	{
		editor_project_t& project = editor_project_t::get();
		editor_layout_t&  layout  = project.layout;
		layout					  = {};

		bool primary_saved = false;

		for (const editor_surface_t& surface : _surfaces)
		{
			if (surface.type == editor_surface_type_e::payload || surface.type == editor_surface_type_e::splash || surface.type == editor_surface_type_e::project_creator)
				continue;

			editor_layout_window_t window = {};
			window.pos					  = surface.runtime->pos;
			window.size					  = surface.runtime->size;
			window.is_primary			  = surface.type == editor_surface_type_e::primary;
			window.maximized			  = surface.runtime->has_flag(window_runtime_flags_e::maximized);

			if (surface.type == editor_surface_type_e::primary)
			{
				window.dock_layout			= string_t(surface.primary->get_dock_widget().to_json().dump());
				nlohmann::json main_toolbar = {};
				surface.primary->get_main_toolbar().serialize(main_toolbar);
				window.main_toolbar = string_t(main_toolbar.dump());
			}
			else if (surface.type == editor_surface_type_e::secondary)
			{
				surface.secondary->get_dock_widget().remember_window_size();
				window.dock_layout = string_t(surface.secondary->get_dock_widget().to_json().dump());
			}

			if (window.is_primary)
			{
				SFG_ASSERT(!primary_saved);
				primary_saved = true;
			}

			layout.windows.push_back(std::move(window));
		}

		project.save(project._runtime.path.c_str());
		editor_settings_t::get().save();
	}

	void editor_surface_controller_t::apply_default_layout()
	{
		frame_vector_t<surface_handle_t> destroy_handles = {};

		for (u16 i = 0; i < _surfaces.head(); ++i)
		{
			if (!_surfaces.is_active(i))
				continue;

			const surface_handle_t	handle	= _surfaces.get_handle(i);
			const editor_surface_t& surface = _surfaces.get(handle);

			if (surface.type == editor_surface_type_e::secondary)
				destroy_handles.push_back(handle);
		}

		for (surface_handle_t handle : destroy_handles)
			destroy_surface(handle);

		editor_layout_t::load_surface_default_layout(get_main_surface());
		save_layout();
	}

	editor_panel_t* editor_surface_controller_t::find_panel(sid_t type_id, surface_handle_t surface_handle, sid_t sub_item_id)
	{
		if (!surface_handle.is_null())
		{
			editor_panel_t* panel = find_panel_in_surface(_surfaces.get(surface_handle), type_id, sub_item_id);

			if (panel != nullptr)
				return panel;

			for (auto it = _surfaces.begin_handle(); it != _surfaces.end_handle(); ++it)
			{
				const surface_handle_t handle = *it;

				if (handle == surface_handle)
					continue;

				panel = find_panel_in_surface(_surfaces.get(handle), type_id, sub_item_id);

				if (panel != nullptr)
					return panel;
			}

			return nullptr;
		}

		surface_handle_t main_surface = {};

		for (auto it = _surfaces.begin_handle(); it != _surfaces.end_handle(); ++it)
		{
			const surface_handle_t handle  = *it;
			editor_surface_t&	   surface = _surfaces.get(handle);

			if (surface.type != editor_surface_type_e::primary)
				continue;

			main_surface		  = handle;
			editor_panel_t* panel = find_panel_in_surface(surface, type_id, sub_item_id);

			if (panel != nullptr)
				return panel;
			break;
		}

		for (auto it = _surfaces.begin_handle(); it != _surfaces.end_handle(); ++it)
		{
			const surface_handle_t handle = *it;

			if (handle == main_surface)
				continue;

			editor_panel_t* panel = find_panel_in_surface(_surfaces.get(handle), type_id, sub_item_id);

			if (panel != nullptr)
				return panel;
		}

		return nullptr;
	}

	editor_panel_t* editor_surface_controller_t::find_panel_on_surface(sid_t type_id, surface_handle_t surface_handle, sid_t sub_item_id)
	{
		return find_panel_in_surface(_surfaces.get(surface_handle), type_id, sub_item_id);
	}

	editor_panel_t* editor_surface_controller_t::create_panel_instance(sid_t type_id, surface_handle_t surface_handle, bool prefer_existing_type_dock, sid_t sub_item_id)
	{
		if (sub_item_id != 0)
		{
			editor_panel_t* panel = find_panel(type_id, surface_handle, sub_item_id);

			if (panel != nullptr)
			{
				for (editor_surface_t& surface : _surfaces)
				{
					if (!select_panel_in_surface(surface, panel))
						continue;

					process_t::bring_to_front(surface.runtime->window_handle);
					return panel;
				}

				SFG_ASSERT(false);
				return nullptr;
			}
		}

		editor_panel_t* panel = editor_panel_registry_t::get().create_panel(type_id);

		if (panel == nullptr)
			return nullptr;

		panel->set_sub_item_id(sub_item_id);

		if (prefer_existing_type_dock)
		{
			if (!surface_handle.is_null())
			{
				editor_surface_t& surface = _surfaces.get(surface_handle);

				if (add_panel_to_existing_type_leaf(surface, panel))
				{
					process_t::bring_to_front(surface.runtime->window_handle);
					return panel;
				}
			}

			for (editor_surface_t& surface : _surfaces)
			{
				if (add_panel_to_existing_type_leaf(surface, panel))
				{
					process_t::bring_to_front(surface.runtime->window_handle);
					return panel;
				}
			}
		}

		const window_runtime_t&								 main_window   = *get_main_surface().runtime;
		const monitor_info_t&								 monitor	   = main_window.monitor_info;
		const hash_map_t<sid_t, editor_panel_window_size_t>& panel_sizes   = editor_settings_t::get().panel_window_sizes;
		const auto											 remembered_it = panel_sizes.find(type_id);
		const editor_panel_window_size_t					 remembered	   = remembered_it != panel_sizes.end() ? remembered_it->second : editor_panel_window_size_t{};
		const f32											 width		   = remembered.width > 0.0f ? remembered.width * monitor.dpi_scale : static_cast<f32>(main_window.size.x) * PANEL_WINDOW_DEFAULT_SCALE;
		const f32											 height		   = remembered.height > 0.0f ? remembered.height * monitor.dpi_scale : static_cast<f32>(main_window.size.y) * PANEL_WINDOW_DEFAULT_SCALE;

		const vec2u16_t size = {
			static_cast<u16>(math::clamp(width + 0.5f, 1.0f, static_cast<f32>(monitor.work_size.x))),
			static_cast<u16>(math::clamp(height + 0.5f, 1.0f, static_cast<f32>(monitor.work_size.y))),
		};

		const vec2i16_t pos = {
			static_cast<i16>(math::clamp(static_cast<i32>(main_window.pos.x) + (static_cast<i32>(main_window.size.x) - size.x) / 2, static_cast<i32>(monitor.position.x), static_cast<i32>(monitor.position.x) + monitor.work_size.x - size.x)),
			static_cast<i16>(math::clamp(static_cast<i32>(main_window.pos.y) + (static_cast<i32>(main_window.size.y) - size.y) / 2, static_cast<i32>(monitor.position.y), static_cast<i32>(monitor.position.y) + monitor.work_size.y - size.y)),
		};

		const surface_handle_t new_surface = create_surface(pos, size, editor_surface_type_e::secondary);

		if (new_surface.is_null())
		{
			editor_panel_registry_t::get().destroy_panel(panel);
			return nullptr;
		}

		editor_surface_t&		 surface = _surfaces.get(new_surface);
		dock_widget_t&			 dock	 = surface.secondary->get_dock_widget();
		const dock_node_handle_t leaf	 = dock.create_leaf_node(dock.get_root());
		dock.set_root_node(leaf);
		dock.dock_node_add_panel(leaf, panel);
		process_t::bring_to_front(surface.runtime->window_handle);

		return panel;
	}

	editor_panel_t* editor_surface_controller_t::show_panel(sid_t type_id, surface_handle_t surface_handle, sid_t sub_item_id)
	{
		const editor_panel_descriptor_t* desc = editor_panel_registry_t::get().find_descriptor(type_id);

		if (desc == nullptr)
			return nullptr;

		if (desc->allows_multiple_instances)
			return create_panel_instance(type_id, surface_handle, true, sub_item_id);

		editor_panel_t* panel = find_panel(type_id, surface_handle, sub_item_id);

		if (panel != nullptr)
		{
			for (editor_surface_t& surface : _surfaces)
			{
				if (!select_panel_in_surface(surface, panel))
					continue;

				process_t::bring_to_front(surface.runtime->window_handle);
				return panel;
			}

			SFG_ASSERT(false);
			return nullptr;
		}

		return create_panel_instance(type_id, surface_handle, true, sub_item_id);
	}

	void editor_surface_controller_t::refresh_panel_title(editor_panel_t* panel)
	{
		for (editor_surface_t& surface : _surfaces)
		{
			if (surface.type == editor_surface_type_e::primary && surface.primary->get_dock_widget().refresh_panel_title(panel))
				return;

			if (surface.type == editor_surface_type_e::secondary && surface.secondary->get_dock_widget().refresh_panel_title(panel))
				return;
		}

		SFG_ASSERT(false);
	}

	void editor_surface_controller_t::request_close_panel(editor_panel_t* panel)
	{
		for (editor_surface_t& surface : _surfaces)
		{
			if (surface.type == editor_surface_type_e::primary && surface.primary->get_dock_widget().request_close_panel(panel))
				return;

			if (surface.type == editor_surface_type_e::secondary && surface.secondary->get_dock_widget().request_close_panel(panel))
				return;
		}

		SFG_ASSERT(false);
	}

	void editor_surface_controller_t::close_panels_of_type(sid_t type_id)
	{
		for (editor_surface_t& surface : _surfaces)
		{
			if (surface.action_menu_controller != nullptr)
				surface.action_menu_controller->close_action_menu();
		}

		if (_payload_controller != nullptr && _payload_controller->is_payload_active() && _payload_controller->get_type() == editor_payload_type_e::panel)
		{
			editor_panel_t* dragged_panel = static_cast<editor_panel_t*>(_payload_controller->get_user_ptr());

			if (dragged_panel->get_type() == type_id)
			{
				_payload_controller->cancel_payload();
				editor_panel_registry_t::get().destroy_panel(dragged_panel);
			}
		}

		for (editor_surface_t& surface : _surfaces)
		{
			if (surface.type == editor_surface_type_e::primary)
				surface.primary->get_dock_widget().close_panels_of_type(type_id);
			else if (surface.type == editor_surface_type_e::secondary)
				surface.secondary->get_dock_widget().close_panels_of_type(type_id);
		}
	}

	editor_surface_t& editor_surface_controller_t::get_main_surface()
	{
		SFG_ASSERT(!_surfaces.empty());

		for (editor_surface_t& surface : _surfaces)
		{
			if (surface.type == editor_surface_type_e::primary)
				return surface;
		}

		SFG_ASSERT(false);
		return *_surfaces.begin();
	}

	editor_surface_t& editor_surface_controller_t::get_surface_by_runtime(window_runtime_t& runtime)
	{
		return _surfaces.get(get_surface_handle_by_runtime(runtime));
	}

	editor_surface_t& editor_surface_controller_t::get_surface_by_ui(ui::ui_context_t& ui)
	{
		for (editor_surface_t& surface : _surfaces)
		{
			if (surface.ui.get() == &ui)
				return surface;
		}

		SFG_ASSERT(false);
		return *_surfaces.begin();
	}

	surface_handle_t editor_surface_controller_t::get_surface_handle_by_runtime(window_runtime_t& runtime)
	{
		for (auto it = _surfaces.begin_handle(); it != _surfaces.end_handle(); ++it)
		{
			const surface_handle_t handle  = *it;
			editor_surface_t&	   surface = _surfaces.get(handle);

			if (surface.runtime.get() == &runtime)
				return handle;
		}

		SFG_ASSERT(false);
		return _surfaces.begin_handle() != _surfaces.end_handle() ? *_surfaces.begin_handle() : surface_handle_t{};
	}
}
