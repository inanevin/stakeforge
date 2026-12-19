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
#include "editor/editor_renderer.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_world_controller.hpp"
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/gfx/common/barrier_description.hpp>
#include <sfg/core/gfx/common/commands.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/gfx/common/shader_description.hpp>
#include <sfg/core/gfx/common/texture_queue.hpp>
#include <sfg/core/gfx/util/gfx_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/platform/time.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/engine/perf_metrics.hpp>
#include <sfg/core/runtime/render/render_globals.hpp>
#include <sfg/core/runtime/render/render_resources.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		struct global_buffer_data_t
		{
			f32 delta_time	 = 0.0f;
			f32 elapsed_time = 0.0f;
		};
	}

	bool editor_renderer_t::init(const editor_renderer_config_t& config)
	{
		SFG_ASSERT(config.frame_budget_bytes != 0);

		_frame_budget_bytes = config.frame_budget_bytes;

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; i++)
		{
			per_frame_data_t& pfd	   = _pfd[i];
			pfd.semaphore_frame.sem	   = backend.create_semaphore();
			pfd.semaphore_transfer.sem = backend.create_semaphore();
			pfd.semaphore_world.sem	   = backend.create_semaphore();
			pfd.cmd_gfx				   = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "editor_gfx",
			});

			pfd.cmd_resources = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "resource_copies",
			});

			pfd.cmd_gfx_prepare = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "editor_prep",
			});
			pfd.cmd_gfx_transit = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "editor_transit",
			});
			pfd.cmd_transfer	= backend.create_command_buffer({
				.type		= command_type_e::transfer,
				.debug_name = "editor_xfer",
			});

			resource_desc_t desc = {};
			desc.size			 = sizeof(global_buffer_data_t);
			desc.flags			 = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
			desc.set_name("editor_global");
			pfd.global_buffer = backend.create_resource(desc);
			backend.map_resource(pfd.global_buffer, pfd.mapped_global);
			pfd.global_index = backend.get_resource_gpu_index(pfd.global_buffer);
		}

		_render_targets.reserve(config.surface_initial_capacity);

		return true;
	}

	void editor_renderer_t::uninit()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		join();

		for (ui_preview_target_t& p : _preview_targets)
		{
			p.ui_renderer->uninit();
			delete p.ui_renderer;
			p.ui_renderer = nullptr;
			backend.destroy_texture(p.texture);
		}

		_preview_targets.resize(0);

		for (surface_render_target_t& t : _render_targets)
		{
			t.ui_renderer->uninit();
			delete t.ui_renderer;
			t.ui_renderer = nullptr;

			backend.destroy_swapchain(t.swapchain);
		}

		for (u32 i = 0; i < BACK_BUFFER_COUNT; i++)
		{
			per_frame_data_t& pfd = _pfd[i];

			backend.destroy_resource(pfd.global_buffer);
			backend.destroy_command_buffer(pfd.cmd_gfx);
			backend.destroy_command_buffer(pfd.cmd_resources);
			backend.destroy_command_buffer(pfd.cmd_gfx_prepare);
			backend.destroy_command_buffer(pfd.cmd_gfx_transit);
			backend.destroy_command_buffer(pfd.cmd_transfer);
			backend.destroy_semaphore(pfd.semaphore_frame.sem);
			backend.destroy_semaphore(pfd.semaphore_transfer.sem);
			backend.destroy_semaphore(pfd.semaphore_world.sem);
			pfd = {};
		}

		_render_targets.resize(0);
		_frame_counter		= 0;
		_frame_budget_bytes = 0;
		_frame_index		= 0;
	}

	void editor_renderer_t::join()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; i++)
		{
			const u8				frame_index = static_cast<u8>((_frame_counter + i) % BACK_BUFFER_COUNT);
			const per_frame_data_t& pfd			= _pfd[frame_index];
			backend.wait_semaphore(pfd.semaphore_frame.sem, pfd.semaphore_frame.value);
		}
	}

	gfx_handle_t editor_renderer_t::create_swapchain(void* window_handle, void* platform_handle, f32 dpi_scale, vec2u16_t size, ui::ui_context_t* ui)
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		bitmask_t<u8> flags = static_cast<u8>(swapchain_flags_e::sf_vsync_every_v_blank);

		const gfx_handle_t swapchain = backend.create_swapchain({
			.window	   = window_handle,
			.os_handle = platform_handle,
			.scaling   = dpi_scale == 0.0f ? 1.0f : dpi_scale,
			.format	   = format_e::b8g8r8a8_srgb,
			.pos	   = vec2u16_t::zero,
			.size	   = size,
			.flags	   = flags,
		});

		ui::ui_renderer_t* ui_renderer = new ui::ui_renderer_t{};

		ui_renderer->init({
			.vertex_buffer_max_bytes = ui->get_snapshot_vertex_max_bytes(),
			.index_buffer_max_bytes	 = ui->get_snapshot_index_max_bytes(),
		});

		_render_targets.push_back({
			.swapchain	 = swapchain,
			.ui			 = ui,
			.ui_renderer = ui_renderer,
			.size		 = size,
			.minimized	 = false,
			.visible	 = true,
		});

		return swapchain;
	}

	void editor_renderer_t::resize_swapchain(gfx_handle_t swapchain, vec2u16_t size, f32 dpi_scale)
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		auto it	 = std::find_if(_render_targets.begin(), _render_targets.end(), [swapchain](const surface_render_target_t& t) -> bool { return t.swapchain == swapchain; });
		it->size = size;

		bitmask_t<u8> flags = static_cast<u8>(swapchain_flags_e::sf_vsync_every_v_blank);

		backend.recreate_swapchain({
			.size	   = (size.x == 0 || size.y == 0) ? vec2u16_t(4, 4) : size,
			.swapchain = swapchain,
			.scaling   = dpi_scale == 0.0f ? 1.0f : dpi_scale,
			.flags	   = flags,
		});
	}

	void editor_renderer_t::destroy_swapchain(gfx_handle_t swapchain)
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		if (swapchain.is_null())
			return;

		auto it = std::find_if(_render_targets.begin(), _render_targets.end(), [swapchain](const surface_render_target_t& t) -> bool { return t.swapchain == swapchain; });

		it->ui_renderer->uninit();
		delete it->ui_renderer;
		it->ui_renderer = nullptr;

		backend.destroy_swapchain(swapchain);
		_render_targets.erase(it);
	}

	void editor_renderer_t::set_swapchain_minimized(gfx_handle_t handle, bool is_minimized)
	{
		auto it		  = std::find_if(_render_targets.begin(), _render_targets.end(), [handle](const surface_render_target_t& t) -> bool { return t.swapchain == handle; });
		it->minimized = is_minimized;
	}

	void editor_renderer_t::set_swapchain_visible(gfx_handle_t handle, bool visible)
	{
		auto it		= std::find_if(_render_targets.begin(), _render_targets.end(), [handle](const surface_render_target_t& t) -> bool { return t.swapchain == handle; });
		it->visible = visible;
	}

	u32 editor_renderer_t::create_ui_preview_target(vec2u16_t size, ui::ui_context_t* ui)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		SFG_ASSERT(ui != nullptr);

		end_render();

		gfx_backend_t&	backend		 = gfx_backend_t::get();
		const vec2u16_t clamped_size = {size.x == 0 ? static_cast<u16>(4) : size.x, size.y == 0 ? static_cast<u16>(4) : size.y};

		texture_desc_t desc{
			.texture_format = format_e::r8g8b8a8_srgb,
			.initial_states = resource_state_ps_resource,
			.size			= clamped_size,
			.flags			= texture_flags_e::tf_render_target | texture_flags_e::tf_sampled | texture_flags_e::tf_is_2d,
			.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::render_target}},
			.view_count		= 2,
		};

		desc.set_name("editor_ui_preview");

		const gfx_handle_t texture	 = backend.create_texture(desc);
		const gpu_index_t  gpu_index = backend.get_texture_gpu_index(texture, 0);

		ui::ui_renderer_t* ui_renderer = new ui::ui_renderer_t{};

		ui_renderer->init({
			.vertex_buffer_max_bytes = ui->get_snapshot_vertex_max_bytes(),
			.index_buffer_max_bytes	 = ui->get_snapshot_index_max_bytes(),
		});

		const u32 id = _next_preview_id++;

		_preview_targets.push_back({
			.texture	 = texture,
			.ui			 = ui,
			.ui_renderer = ui_renderer,
			.gpu_index	 = gpu_index,
			.size		 = clamped_size,
			.id			 = id,
		});

		return id;
	}

	void editor_renderer_t::resize_ui_preview_target(u32 id, vec2u16_t size)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		const auto it = std::find_if(_preview_targets.begin(), _preview_targets.end(), [id](const ui_preview_target_t& p) { return p.id == id; });

		if (it == _preview_targets.end())
			return;

		const vec2u16_t clamped_size = {size.x == 0 ? static_cast<u16>(4) : size.x, size.y == 0 ? static_cast<u16>(4) : size.y};

		if (it->size == clamped_size)
			return;

		end_render();

		gfx_backend_t& backend = gfx_backend_t::get();
		backend.destroy_texture(it->texture);

		texture_desc_t desc{
			.texture_format = format_e::r8g8b8a8_srgb,
			.initial_states = resource_state_ps_resource,
			.size			= clamped_size,
			.flags			= texture_flags_e::tf_render_target | texture_flags_e::tf_sampled | texture_flags_e::tf_is_2d,
			.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::render_target}},
			.view_count		= 2,
		};

		desc.set_name("editor_ui_preview");

		it->texture	  = backend.create_texture(desc);
		it->gpu_index = backend.get_texture_gpu_index(it->texture, 0);
		it->size	  = clamped_size;
	}

	void editor_renderer_t::destroy_ui_preview_target(u32 id)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (id == 0)
			return;

		end_render();

		const auto it = std::find_if(_preview_targets.begin(), _preview_targets.end(), [id](const ui_preview_target_t& p) { return p.id == id; });

		if (it == _preview_targets.end())
			return;

		it->ui_renderer->uninit();
		delete it->ui_renderer;
		it->ui_renderer = nullptr;

		gfx_backend_t::get().destroy_texture(it->texture);
		_preview_targets.erase(it);
	}

	gpu_index_t editor_renderer_t::get_ui_preview_gpu_index(u32 id) const
	{
		const auto it = std::find_if(_preview_targets.begin(), _preview_targets.end(), [id](const ui_preview_target_t& p) { return p.id == id; });
		return it != _preview_targets.end() ? it->gpu_index : NULL_GPU_INDEX;
	}

	void editor_renderer_t::render(editor_world_controller_t& world_controller)
	{
		ZoneScoped;

		const i64 render_thread_start_us = time_t::get_cpu_microseconds();
		i64		  render_thread_wait_us	 = 0;

		gfx_backend_t& backend = gfx_backend_t::get();

		/* figure out swapchain list */
		struct rt_t
		{
			ui::vg_draw_snapshot_t ui_snapshot = {};
			ui::ui_renderer_t*	   ui_renderer = nullptr;
			gfx_handle_t		   swapchain   = {};
			vec2u16_t			   size		   = vec2u16_t::zero;
		};

		struct preview_rt_t
		{
			ui::vg_draw_snapshot_t ui_snapshot = {};
			ui::ui_renderer_t*	   ui_renderer = nullptr;
			gfx_handle_t		   texture	   = {};
			vec2u16_t			   size		   = vec2u16_t::zero;
		};

		frame_vector_t<rt_t>		 render_targets	 = {};
		frame_vector_t<preview_rt_t> preview_targets = {};
		frame_vector_t<gfx_handle_t> present_list	 = {};

		for (const surface_render_target_t& t : _render_targets)
		{
			if (t.minimized || !t.visible)
				continue;

			const i64 wait_start_us = time_t::get_cpu_microseconds();
			backend.wait_for_swapchain_latency(t.swapchain);
			render_thread_wait_us += time_t::get_cpu_microseconds() - wait_start_us;

			backend.get_back_buffer_index(t.swapchain);
			render_targets.push_back({
				.ui_snapshot = t.ui != nullptr ? t.ui->acquire_render_snapshot() : ui::vg_draw_snapshot_t{},
				.ui_renderer = t.ui_renderer,
				.swapchain	 = t.swapchain,
				.size		 = t.size,
			});

			present_list.push_back(t.swapchain);
		}

		texture_queue_t& texture_queue = render_resources_t::get().get_texture_upload_queue();

		/* time calc, globals, frame index */

		_frame_index		  = static_cast<u8>(_frame_counter % BACK_BUFFER_COUNT);
		per_frame_data_t& pfd = _pfd[_frame_index];

		const i64 wait_start_us = time_t::get_cpu_microseconds();
		backend.wait_semaphore(pfd.semaphore_frame.sem, pfd.semaphore_frame.value);
		render_thread_wait_us += time_t::get_cpu_microseconds() - wait_start_us;

		world_controller.collect_timings(_frame_index);
		world_controller.acquire_render_worlds();

		/* render res */

		backend.reset_command_buffer(pfd.cmd_resources);
		const bool resources_submitted = render_resources_t::get().drain_requests(_frame_index, pfd.cmd_resources);
		backend.close_command_buffer(pfd.cmd_resources);

		if (resources_submitted)
			backend.submit_commands(backend.get_queue_gfx(), &pfd.cmd_resources, 1);

		/* graphics & transfer */

		const gfx_handle_t queue_gfx	  = backend.get_queue_gfx();
		const gfx_handle_t queue_transfer = backend.get_queue_transfer();
		const gfx_handle_t cmd			  = pfd.cmd_gfx;
		const gfx_handle_t cmd_prepare	  = pfd.cmd_gfx_prepare;
		const gfx_handle_t cmd_transit	  = pfd.cmd_gfx_transit;
		const gfx_handle_t cmd_transfer	  = pfd.cmd_transfer;

		/* flush uploads, begin graphics & transits */

		const bool uploads_submitted = texture_queue.submit({
			.queue_gfx		= queue_gfx,
			.queue_transfer = queue_transfer,
			.cmd_prepare	= cmd_prepare,
			.cmd_transfer	= cmd_transfer,
			.cmd_transit	= cmd_transit,
			.semaphore		= &pfd.semaphore_transfer,
		});

		if (render_targets.empty())
		{
			if (uploads_submitted || resources_submitted)
			{
				pfd.semaphore_frame.value++;
				backend.queue_signal(queue_gfx, &pfd.semaphore_frame.sem, &pfd.semaphore_frame.value, 1);
			}

			render_resources_t::get().drain_destroy_requests();
			_frame_counter++;

			const i64		render_thread_time_us = time_t::get_cpu_microseconds() - render_thread_start_us;
			perf_metrics_t& metrics				  = perf_metrics_t::get();
			metrics.set_render_frame_count(_frame_counter);
			metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_TIME, {.name = "CPU", .value = render_thread_time_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::render_thread});
			metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_WORK_TIME, {.name = "CPU work", .value = render_thread_time_us - render_thread_wait_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::render_thread});
			metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_FPS, {.name = "FPS", .value = render_thread_time_us == 0 ? 0 : 1000000 / render_thread_time_us, .category = perf_metric_category_e::render_thread});
			metrics.publish_render_metrics();
			return;
		}

		const i64  now		 = time_t::get_cpu_microseconds();
		static i64 prev_time = now;
		const i64  delta	 = now - prev_time;
		prev_time			 = now;

		static f32 elapsed_time = 0.0f;
		elapsed_time += time_t::micro_to_s(delta);

		const f32				   delta_time  = time_t::micro_to_s(delta);
		const global_buffer_data_t global_data = {.delta_time = delta_time, .elapsed_time = elapsed_time};
		SFG_MEMCPY(pfd.mapped_global, &global_data, sizeof(global_buffer_data_t));

		pfd.semaphore_world.value++;

		bool world_submitted = false;

		{
			ZoneScopedN("world_controller_render_worlds");
			world_submitted = world_controller.render_worlds(queue_gfx, pfd.semaphore_world.sem, pfd.semaphore_world.value, _frame_index, pfd.global_index, render_globals_t::get_global_bind_layout());
		}

		backend.reset_command_buffer(cmd);
		backend.cmd_bind_layout(cmd, {.layout = render_globals_t::get_global_bind_layout()});
		backend.cmd_bind_constants(cmd, {.data = &pfd.global_index, .offset = constant_global0, .count = 1, .param_index = 0});

		/* render offscreen ui preview targets */

		for (const ui_preview_target_t& p : _preview_targets)
		{
			preview_targets.push_back({
				.ui_snapshot = p.ui != nullptr ? p.ui->acquire_render_snapshot() : ui::vg_draw_snapshot_t{},
				.ui_renderer = p.ui_renderer,
				.texture	 = p.texture,
				.size		 = p.size,
			});
		}

		for (const preview_rt_t& p : preview_targets)
		{
			barrier_t barrier{
				.from_states = resource_state_ps_resource,
				.to_states	 = resource_state_render_target,
				.texture	 = p.texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};

			backend.cmd_barrier(cmd, {.barriers = &barrier, .barrier_count = 1});

			render_pass_color_attachment_t attachment{
				.clear_color = vec4f_t::zero,
				.texture	 = p.texture,
				.load_op	 = load_op_e::clear,
				.store_op	 = store_op_e::store,
				.view_index	 = 1,
			};

			BEGIN_DEBUG_EVENT((&backend), cmd, "editor_ui_preview");
			backend.cmd_begin_render_pass(cmd,
										  {
											  .color_attachments	  = &attachment,
											  .color_attachment_count = 1,
										  });

			const command_set_viewport_t vp{.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = p.size.x, .height = p.size.y};
			backend.cmd_set_viewport(cmd, vp);
			backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = p.size.x, .height = p.size.y});

			p.ui_renderer->render(cmd, &p.ui_snapshot, _frame_index, p.size);

			backend.cmd_end_render_pass(cmd, {});
			END_DEBUG_EVENT((&backend), cmd);

			barrier = {
				.from_states = resource_state_render_target,
				.to_states	 = resource_state_ps_resource,
				.texture	 = p.texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};

			backend.cmd_barrier(cmd, {.barriers = &barrier, .barrier_count = 1});
		}

		/* render pass per rt */

		for (const rt_t& t : render_targets)
		{
			barrier_t barrier = {
				.from_states = resource_state_common,
				.to_states	 = resource_state_render_target,
				.swapchain	 = t.swapchain,
				.flags		 = barrier_flags_e::baf_is_swapchain,
			};

			backend.cmd_barrier(cmd, {.barriers = &barrier, .barrier_count = 1});

			render_pass_swapchain_attachment_t attachment = {
				.clear_color = vec4f_t(0, 0, 0, 1.0f),
				.swapchain	 = t.swapchain,
				.load_op	 = load_op_e::clear,
				.store_op	 = store_op_e::store,
				.view_index	 = 0,
			};

			BEGIN_DEBUG_EVENT((&backend), cmd, "editor_swapchain");
			backend.cmd_begin_render_pass_swapchain(cmd,
													{
														.color_attachments		= &attachment,
														.color_attachment_count = 1,
													});

			command_set_viewport_t vp = {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = t.size.x, .height = t.size.y};
			backend.cmd_set_viewport(cmd, vp);

			t.ui_renderer->render(cmd, &t.ui_snapshot, _frame_index, t.size);

			backend.cmd_end_render_pass(cmd, {});
			END_DEBUG_EVENT((&backend), cmd);

			barrier = {
				.from_states = resource_state_render_target,
				.to_states	 = resource_state_common,
				.swapchain	 = t.swapchain,
				.flags		 = barrier_flags_e::baf_is_swapchain,
			};

			backend.cmd_barrier(cmd, {.barriers = &barrier, .barrier_count = 1});
		}

		/* submit & present */
		backend.close_command_buffer(cmd);

		if (world_submitted)
			backend.queue_wait(queue_gfx, &pfd.semaphore_world.sem, &pfd.semaphore_world.value, 1);

		backend.submit_commands(queue_gfx, &cmd, 1);
		backend.present(present_list.data(), static_cast<u8>(present_list.size()));

		pfd.semaphore_frame.value++;
		backend.queue_signal(queue_gfx, &pfd.semaphore_frame.sem, &pfd.semaphore_frame.value, 1);

		render_resources_t::get().drain_destroy_requests();
		_frame_counter++;

		const i64		render_thread_time_us = time_t::get_cpu_microseconds() - render_thread_start_us;
		perf_metrics_t& metrics				  = perf_metrics_t::get();
		metrics.set_render_frame_count(_frame_counter);
		metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_TIME, {.name = "CPU", .value = render_thread_time_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::render_thread});
		metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_WORK_TIME, {.name = "CPU work", .value = render_thread_time_us - render_thread_wait_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::render_thread});
		metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_FPS, {.name = "FPS", .value = render_thread_time_us == 0 ? 0 : 1000000 / render_thread_time_us, .category = perf_metric_category_e::render_thread});
		metrics.publish_render_metrics();
	}

	void editor_renderer_t::ensure_render(editor_world_controller_t& world_controller)
	{
		if (_render_thread_active.load())
			return;

		_world_controller	  = &world_controller;
		_render_thread_active = true;
		_render_thread		  = std::thread(&editor_renderer_t::render_loop, this);
	}

	void editor_renderer_t::end_render()
	{
		_render_thread_active = false;

		if (_render_thread.joinable())
			_render_thread.join();

		join();
		_world_controller = nullptr;

		render_resources_t& render_resources = render_resources_t::get();
		gfx_backend_t&		backend			 = gfx_backend_t::get();
		per_frame_data_t&	pfd				 = _pfd[_frame_index];
		const gfx_handle_t	queue_gfx		 = backend.get_queue_gfx();
		backend.reset_command_buffer(pfd.cmd_resources);
		const bool resources_submitted = render_resources.drain_requests(_frame_index, pfd.cmd_resources);
		backend.close_command_buffer(pfd.cmd_resources);

		if (resources_submitted)
			backend.submit_commands(queue_gfx, &pfd.cmd_resources, 1);

		const bool submitted = render_resources.get_texture_upload_queue().submit({
			.queue_gfx		= queue_gfx,
			.queue_transfer = backend.get_queue_transfer(),
			.cmd_prepare	= pfd.cmd_gfx_prepare,
			.cmd_transfer	= pfd.cmd_transfer,
			.cmd_transit	= pfd.cmd_gfx_transit,
			.semaphore		= &pfd.semaphore_transfer,
		});

		if (submitted || resources_submitted)
		{
			pfd.semaphore_frame.value++;
			backend.queue_signal(queue_gfx, &pfd.semaphore_frame.sem, &pfd.semaphore_frame.value, 1);
			backend.wait_semaphore(pfd.semaphore_frame.sem, pfd.semaphore_frame.value);
		}

		render_resources.drain_destroy_requests();
	}

	void editor_renderer_t::render_loop()
	{
		frame_allocator_tls_t::init(_frame_budget_bytes);
		g_engine_thread_ids.render_thread_id = SFG_THIS_THREAD_ID();
#ifdef TRACY_ENABLE
		tracy::SetThreadName("render");
#endif

		while (_render_thread_active.load())
		{
			frame_allocator_tls_t::reset();
			render(*_world_controller);
			FrameMarkNamed("render");
			time_t::yield_thread();
		}

		g_engine_thread_ids.render_thread_id = 0;
		frame_allocator_tls_t::uninit();
	}
}
