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

#include "game_renderer.hpp"
#include "game_world_controller.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/gfx/common/barrier_description.hpp>
#include <sfg/core/gfx/common/commands.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/gfx/common/texture_queue.hpp>
#include <sfg/core/gfx/util/gfx_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/memory/frame_allocator.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/time.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/engine/perf_metrics.hpp>
#include <sfg/core/runtime/render/render_globals.hpp>
#include <sfg/core/runtime/render/render_resources.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <tracy/Tracy.hpp>

namespace sfg
{
#define GAME_BLIT_SHADER TO_SIDC("shaders/game_blit.hlsl")

	namespace
	{
		struct game_global_buffer_data_t
		{
			f32 delta_time	 = 0.0f;
			f32 elapsed_time = 0.0f;
		};
	}

	bool game_renderer_t::init(window_runtime_t& window, game_world_controller_t& world_controller, const game_renderer_config_t& config)
	{
		SFG_ASSERT(config.frame_budget_bytes != 0);
		SFG_ASSERT(window.window_handle != nullptr);
		SFG_ASSERT(window.platform_handle != nullptr);
		SFG_ASSERT(world_controller.is_initialized());

		render_resources_t&		  render_resources = render_resources_t::get();
		const shader_internals_t* blit_shader	   = resource_manager_t::get().find_internals<shader_internals_t>(GAME_BLIT_SHADER);

		if (blit_shader == nullptr)
			return false;

		_blit_shader = render_resources.get_shader_hw(blit_shader->find_pso(0));

		if (_blit_shader.is_null())
			return false;

		_frame_budget_bytes = config.frame_budget_bytes;
		_world_controller	= &world_controller;
		_size				= window.size;
		_is_fullscreen		= config.is_fullscreen;
		_minimized			= window.has_flag(window_runtime_flags_e::minimized);

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
		{
			per_frame_data_t& pfd	   = _pfd[frame_index];
			pfd.semaphore_frame.sem	   = backend.create_semaphore();
			pfd.semaphore_transfer.sem = backend.create_semaphore();
			pfd.semaphore_world.sem	   = backend.create_semaphore();
			pfd.cmd_gfx				   = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "game_gfx",
			});

			pfd.cmd_resources = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "resource_copies",
			});

			pfd.cmd_gfx_prepare = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "game_prep",
			});
			pfd.cmd_gfx_transit = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "game_transit",
			});
			pfd.cmd_transfer	= backend.create_command_buffer({
				.type		= command_type_e::transfer,
				.debug_name = "game_xfer",
			});

			resource_desc_t global_buffer_desc = {};
			global_buffer_desc.size			   = sizeof(game_global_buffer_data_t);
			global_buffer_desc.flags		   = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
			global_buffer_desc.set_name("game_global");
			pfd.global_buffer = backend.create_resource(global_buffer_desc);
			backend.map_resource(pfd.global_buffer, pfd.mapped_global);
			pfd.global_index = backend.get_resource_gpu_index(pfd.global_buffer);
		}

		bitmask_t<u8> flags = static_cast<u8>(swapchain_flags_e::sf_vsync_every_v_blank);

		if (_is_fullscreen)
			flags.set(static_cast<u8>(swapchain_flags_e::sf_is_full_screen));

		_swapchain		 = backend.create_swapchain({
			.window	   = window.window_handle,
			.os_handle = window.platform_handle,
			.scaling   = window.monitor_info.dpi_scale == 0.0f ? 1.0f : window.monitor_info.dpi_scale,
			.format	   = format_e::r8g8b8a8_srgb,
			.pos	   = vec2u16_t::zero,
			.size	   = _size,
			.flags	   = flags,
		});
		window.swapchain = _swapchain;

		if (!_swapchain.is_null())
			return true;

		for (u32 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
		{
			per_frame_data_t& pfd = _pfd[frame_index];
			backend.destroy_command_buffer(pfd.cmd_gfx);
			backend.destroy_command_buffer(pfd.cmd_resources);
			backend.destroy_command_buffer(pfd.cmd_gfx_prepare);
			backend.destroy_command_buffer(pfd.cmd_gfx_transit);
			backend.destroy_command_buffer(pfd.cmd_transfer);
			backend.destroy_resource(pfd.global_buffer);
			backend.destroy_semaphore(pfd.semaphore_frame.sem);
			backend.destroy_semaphore(pfd.semaphore_transfer.sem);
			backend.destroy_semaphore(pfd.semaphore_world.sem);
			pfd = {};
		}

		_world_controller	= nullptr;
		_blit_shader		= {};
		_frame_budget_bytes = 0;
		_size				= vec2u16_t::zero;
		_is_fullscreen		= false;
		_minimized			= false;

		return false;
	}

	void game_renderer_t::uninit()
	{
		end_render();

		gfx_backend_t& backend = gfx_backend_t::get();

		backend.destroy_swapchain(_swapchain);

		for (u32 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
		{
			per_frame_data_t& pfd = _pfd[frame_index];
			backend.destroy_command_buffer(pfd.cmd_gfx);
			backend.destroy_command_buffer(pfd.cmd_resources);
			backend.destroy_command_buffer(pfd.cmd_gfx_prepare);
			backend.destroy_command_buffer(pfd.cmd_gfx_transit);
			backend.destroy_command_buffer(pfd.cmd_transfer);
			backend.destroy_resource(pfd.global_buffer);
			backend.destroy_semaphore(pfd.semaphore_frame.sem);
			backend.destroy_semaphore(pfd.semaphore_transfer.sem);
			backend.destroy_semaphore(pfd.semaphore_world.sem);
			pfd = {};
		}

		_world_controller	= nullptr;
		_swapchain			= {};
		_blit_shader		= {};
		_size				= vec2u16_t::zero;
		_frame_budget_bytes = 0;
		_previous_time_us	= 0;
		_frame_counter		= 0;
		_elapsed_time		= 0.0f;
		_is_fullscreen		= false;
		_minimized			= false;
	}

	void game_renderer_t::start()
	{
		SFG_ASSERT(!_render_thread_active.load());
		SFG_ASSERT(!_render_thread.joinable());

		_render_thread_active = true;
		_render_thread		  = std::thread(&game_renderer_t::render_loop, this);
	}

	void game_renderer_t::end_render()
	{
		if (!_render_thread_active.load() && !_render_thread.joinable())
			return;

		_render_thread_active = false;

		if (_render_thread.joinable())
			_render_thread.join();

		join();
	}

	void game_renderer_t::join()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			const u8				frame_index = static_cast<u8>((_frame_counter + i) % BACK_BUFFER_COUNT);
			const per_frame_data_t& pfd			= _pfd[frame_index];
			backend.wait_semaphore(pfd.semaphore_frame.sem, pfd.semaphore_frame.value);
		}
	}

	void game_renderer_t::resize(vec2u16_t size, f32 dpi_scale, bool minimized)
	{
		const bool restart_render = _render_thread_active.load();

		end_render();

		_size	   = size;
		_minimized = minimized;

		const vec2u16_t render_size = minimized || size.x == 0 || size.y == 0 ? vec2u16_t{4, 4} : size;
		_world_controller->resize(render_size);

		bitmask_t<u8> flags = static_cast<u8>(swapchain_flags_e::sf_vsync_every_v_blank);

		if (_is_fullscreen)
			flags.set(static_cast<u8>(swapchain_flags_e::sf_is_full_screen));

		gfx_backend_t::get().recreate_swapchain({
			.size	   = render_size,
			.swapchain = _swapchain,
			.scaling   = dpi_scale == 0.0f ? 1.0f : dpi_scale,
			.flags	   = flags,
		});

		if (restart_render)
			start();
	}

	void game_renderer_t::render()
	{
		const i64 render_thread_start_us = time_t::get_cpu_microseconds();
		i64		  render_thread_wait_us	 = 0;

		gfx_backend_t&		backend			 = gfx_backend_t::get();
		render_resources_t& render_resources = render_resources_t::get();

		if (!_minimized)
		{
			const i64 wait_start_us = time_t::get_cpu_microseconds();
			backend.wait_for_swapchain_latency(_swapchain);
			render_thread_wait_us += time_t::get_cpu_microseconds() - wait_start_us;

			backend.get_back_buffer_index(_swapchain);
		}

		const u8		  frame_index = static_cast<u8>(_frame_counter % BACK_BUFFER_COUNT);
		per_frame_data_t& pfd		  = _pfd[frame_index];

		const i64 wait_start_us = time_t::get_cpu_microseconds();
		backend.wait_semaphore(pfd.semaphore_frame.sem, pfd.semaphore_frame.value);
		render_thread_wait_us += time_t::get_cpu_microseconds() - wait_start_us;

		_world_controller->collect_timings(frame_index);

		if (!_minimized)
			_world_controller->acquire_render_world();

		backend.reset_command_buffer(pfd.cmd_resources);
		const bool resources_submitted = render_resources.drain_requests(frame_index, pfd.cmd_resources);
		backend.close_command_buffer(pfd.cmd_resources);

		if (resources_submitted)
			backend.submit_commands(backend.get_queue_gfx(), &pfd.cmd_resources, 1);

		const gfx_handle_t queue_gfx	  = backend.get_queue_gfx();
		const gfx_handle_t queue_transfer = backend.get_queue_transfer();

		const bool uploads_submitted = render_resources.get_texture_upload_queue().submit({
			.queue_gfx		= queue_gfx,
			.queue_transfer = queue_transfer,
			.cmd_prepare	= pfd.cmd_gfx_prepare,
			.cmd_transfer	= pfd.cmd_transfer,
			.cmd_transit	= pfd.cmd_gfx_transit,
			.semaphore		= &pfd.semaphore_transfer,
		});

		if (_minimized)
		{
			if (uploads_submitted || resources_submitted)
			{
				pfd.semaphore_frame.value++;
				backend.queue_signal(queue_gfx, &pfd.semaphore_frame.sem, &pfd.semaphore_frame.value, 1);
			}

			render_resources.drain_destroy_requests();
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

		const i64 now	   = time_t::get_cpu_microseconds();
		const i64 delta_us = _previous_time_us == 0 ? 0 : now - _previous_time_us;
		_previous_time_us  = now;

		const f32 delta_time = time_t::micro_to_s(delta_us);
		_elapsed_time += delta_time;

		const game_global_buffer_data_t global_data{
			.delta_time	  = delta_time,
			.elapsed_time = _elapsed_time,
		};

		SFG_MEMCPY(pfd.mapped_global, &global_data, sizeof(game_global_buffer_data_t));

		pfd.semaphore_world.value++;
		const bool world_submitted = _world_controller->render_world(queue_gfx, pfd.semaphore_world.sem, pfd.semaphore_world.value, frame_index, pfd.global_index, render_globals_t::get_global_bind_layout());

		backend.reset_command_buffer(pfd.cmd_gfx);

		barrier_t barrier = {
			.from_states = resource_state_common,
			.to_states	 = resource_state_render_target,
			.swapchain	 = _swapchain,
			.flags		 = barrier_flags_e::baf_is_swapchain,
		};

		backend.cmd_barrier(pfd.cmd_gfx, {.barriers = &barrier, .barrier_count = 1});

		render_pass_swapchain_attachment_t attachment = {
			.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
			.swapchain	 = _swapchain,
			.load_op	 = load_op_e::clear,
			.store_op	 = store_op_e::store,
			.view_index	 = 0,
		};

		backend.cmd_begin_render_pass_swapchain(pfd.cmd_gfx,
												{
													.color_attachments		= &attachment,
													.color_attachment_count = 1,
												});

		backend.cmd_set_viewport(pfd.cmd_gfx, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = _size.x, .height = _size.y});
		backend.cmd_set_scissors(pfd.cmd_gfx, {.x = 0, .y = 0, .width = _size.x, .height = _size.y});
		backend.cmd_bind_layout(pfd.cmd_gfx, {.layout = render_globals_t::get_global_bind_layout()});

		const gpu_index_t source_texture = _world_controller->get_world_texture_index(frame_index);

		if (source_texture != NULL_GPU_INDEX)
		{
			backend.cmd_bind_constants(pfd.cmd_gfx, {.data = &source_texture, .offset = constant_rp0, .count = 1, .param_index = 0});
			backend.cmd_bind_pipeline(pfd.cmd_gfx, {.pipeline = _blit_shader});
			backend.cmd_draw_instanced(pfd.cmd_gfx, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
		}

		backend.cmd_end_render_pass(pfd.cmd_gfx, {});

		barrier = {
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_common,
			.swapchain	 = _swapchain,
			.flags		 = barrier_flags_e::baf_is_swapchain,
		};

		backend.cmd_barrier(pfd.cmd_gfx, {.barriers = &barrier, .barrier_count = 1});
		backend.close_command_buffer(pfd.cmd_gfx);

		if (world_submitted)
			backend.queue_wait(queue_gfx, &pfd.semaphore_world.sem, &pfd.semaphore_world.value, 1);

		backend.submit_commands(queue_gfx, &pfd.cmd_gfx, 1);
		backend.present(&_swapchain, 1);

		pfd.semaphore_frame.value++;
		backend.queue_signal(queue_gfx, &pfd.semaphore_frame.sem, &pfd.semaphore_frame.value, 1);

		render_resources.drain_destroy_requests();
		_frame_counter++;

		const i64		render_thread_time_us = time_t::get_cpu_microseconds() - render_thread_start_us;
		perf_metrics_t& metrics				  = perf_metrics_t::get();
		metrics.set_render_frame_count(_frame_counter);
		metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_TIME, {.name = "CPU", .value = render_thread_time_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::render_thread});
		metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_WORK_TIME, {.name = "CPU work", .value = render_thread_time_us - render_thread_wait_us, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::render_thread});
		metrics.add_metric_render(SFG_PERF_METRIC_RENDER_THREAD_FPS, {.name = "FPS", .value = render_thread_time_us == 0 ? 0 : 1000000 / render_thread_time_us, .category = perf_metric_category_e::render_thread});
		metrics.publish_render_metrics();
	}

	void game_renderer_t::render_loop()
	{
		frame_allocator_tls_t::init(_frame_budget_bytes);
		g_engine_thread_ids.render_thread_id = SFG_THIS_THREAD_ID();

#ifdef TRACY_ENABLE
		tracy::SetThreadName("render");
#endif

		while (_render_thread_active.load())
		{
			frame_allocator_tls_t::reset();
			render();
			FrameMarkNamed("render");
			time_t::yield_thread();
		}

		g_engine_thread_ids.render_thread_id = 0;
		frame_allocator_tls_t::uninit();
	}
}
