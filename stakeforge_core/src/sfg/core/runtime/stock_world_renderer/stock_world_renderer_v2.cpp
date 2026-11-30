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

#include "stock_world_renderer_v2.hpp"
#include "stock_world_renderer_v2_gpu_data.hpp"
#include "stock_world_renderer_v2_passes.hpp"

#include "core/data/span.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/io/assert.hpp"
#include "core/math/math.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/engine/perf_metrics.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

#include <cstdio>
#include <execution>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		static constexpr u8 SNAPSHOT_SLOT_MASK	= 0x3;
		static constexpr u8 SNAPSHOT_FRESH_FLAG = 0x80;
	}

	void stock_world_renderer_v2_t::init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config)
	{
		_core_context.init(config, debug_draw_config);
		_prepare.init(config);
		_shaders.init();

		for (stock_world_renderer_v2_snapshot_t& snapshot : _snapshot_slots)
		{
			snapshot.init(config, debug_draw_config);
			snapshot.timing	   = {};
			snapshot.main_view = {
				.near_plane	 = 0.1f,
				.far_plane	 = 1000.0f,
				.fov_degrees = 60.0f,
			};
		}

		_draw_call_count = 0;
		_producer_slot	 = 0;
		_consumer_slot	 = 1;
		_snapshot_mailbox.store(2, std::memory_order_relaxed);
	}

	void stock_world_renderer_v2_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		_shaders.uninit();
		_prepare.uninit();
		_core_context.uninit();

		for (stock_world_renderer_v2_snapshot_t& snapshot : _snapshot_slots)
			snapshot.uninit();

		_snapshot_mailbox.store(0, std::memory_order_relaxed);
		_draw_call_count = 0;
		_producer_slot	 = 0;
		_consumer_slot	 = 0;
	}

	void stock_world_renderer_v2_t::resize(vec2u16_t size)
	{
		_core_context.resize(size);
		_prepare.reset_history();
	}

	void stock_world_renderer_v2_t::collect_timings(u8 frame_index)
	{
		gfx_backend&	backend			 = gfx_backend::get();
		perf_metrics_t& metrics			 = perf_metrics_t::get();
		i64				graphics_time_us = 0;

		struct timing_command_t
		{
			const char*	 name	 = nullptr;
			gfx_handle_t command = {};
			u32			 index	 = 0;
		};

		const timing_command_t commands[] = {
			{
				.name	 = "Prepare",
				.command = _core_context.get_command_buffer_prepare(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_PREPARE,
			},
			{
				.name	 = "Depth",
				.command = _core_context.get_command_buffer_depth(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_DEPTH,
			},
			{
				.name	 = "Gbuffer",
				.command = _core_context.get_command_buffer_gbuffer(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_GBUFFER,
			},
			{
				.name	 = "Clustered lighting",
				.command = _core_context.get_command_buffer_clustered_lighting(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_CLUSTERED_LIGHTING,
			},
			{
				.name	 = "Lighting",
				.command = _core_context.get_command_buffer_lighting(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_LIGHTING,
			},
			{
				.name	 = "Forward",
				.command = _core_context.get_command_buffer_forward(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_FORWARD,
			},
			{
				.name	 = "Post",
				.command = _core_context.get_command_buffer_post(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_POST,
			},
			{
				.name	 = "Finalize",
				.command = _core_context.get_command_buffer_finalize(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_FINALIZE,
			},
			{
				.name	 = "Reflection capture",
				.command = _core_context.get_reflection_context().get_command_buffer_graphics(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_REFLECTION_GRAPHICS,
			},
			{
				.name	 = "Reflection filter",
				.command = _core_context.get_reflection_context().get_command_buffer_compute(frame_index),
				.index	 = SFG_PERF_METRIC_GPU_REFLECTION_COMPUTE,
			},
		};

		for (const timing_command_t& command : commands)
		{
			perf_metric_t metric{.unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
			const bool	  collected = backend.get_timing(command.command, metric);

			if (!collected)
				continue;

			std::snprintf(metric.name, sizeof(metric.name), "%s", command.name);
			metrics.add_metric_render(command.index, metric);

			if (metric.queue == gpu_timing_queue_e::graphics)
				graphics_time_us += metric.value;
		}

		if (_core_context.get_shadow_context().get_view_max() != 0)
		{
			perf_metric_t metric{.name = "Shadows", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
			const bool	  collected = backend.get_timing(_core_context.get_shadow_context().get_command_buffer(frame_index), metric);

			if (collected)
			{
				metrics.add_metric_render(SFG_PERF_METRIC_GPU_SHADOWS, metric);

				if (metric.queue == gpu_timing_queue_e::graphics)
					graphics_time_us += metric.value;
			}
		}

		if (_core_context.get_ssao_context().is_created())
		{
			perf_metric_t metric{.name = "SSAO", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
			const bool	  collected = backend.get_timing(_core_context.get_ssao_context().get_command_buffer(frame_index), metric);

			if (collected)
			{
				metrics.add_metric_render(SFG_PERF_METRIC_GPU_SSAO, metric);

				if (metric.queue == gpu_timing_queue_e::graphics)
					graphics_time_us += metric.value;
			}
		}

		if (_core_context.get_post_context().is_bloom_created())
		{
			perf_metric_t metric{.name = "Bloom", .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu, .detail_type = perf_metric_detail_type_e::detailed};
			const bool	  collected = backend.get_timing(_core_context.get_post_context().get_bloom_command_buffer(frame_index), metric);

			if (collected)
			{
				metrics.add_metric_render(SFG_PERF_METRIC_GPU_BLOOM, metric);

				if (metric.queue == gpu_timing_queue_e::graphics)
					graphics_time_us += metric.value;
			}
		}

		graphics_time_us += _core_context.get_gi_context().collect_timings(frame_index);
		metrics.add_metric_render(SFG_PERF_METRIC_GPU_GRAPHICS_TOTAL, {.name = "Graphics total", .value = graphics_time_us, .queue = gpu_timing_queue_e::graphics, .unit = perf_metric_unit_e::milliseconds, .category = perf_metric_category_e::gpu});
	}

	u8 stock_world_renderer_v2_t::produce_snapshot(world_t& world, const project_settings_t& project_settings, const world_renderer_snapshot_timing_t& timing)
	{
		ZoneScoped;

		_snapshot_slots[_producer_slot].release_resources();
		stock_world_renderer_v2_snapshot_t::produce(world, _snapshot_slots[_producer_slot], project_settings);
		_snapshot_slots[_producer_slot].timing = timing;
		return _producer_slot;
	}

	void stock_world_renderer_v2_t::publish_snapshot()
	{
		ZoneScoped;

		_snapshot_slots[_producer_slot].retain_resources();
		const u8 previous = _snapshot_mailbox.exchange(_producer_slot | SNAPSHOT_FRESH_FLAG, std::memory_order_acq_rel);
		_producer_slot	  = previous & SNAPSHOT_SLOT_MASK;
	}

	void stock_world_renderer_v2_t::acquire_snapshot()
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		u8 current = _snapshot_mailbox.load(std::memory_order_acquire);

		while (current & SNAPSHOT_FRESH_FLAG)
		{
			if (_snapshot_mailbox.compare_exchange_weak(current, _consumer_slot, std::memory_order_acq_rel, std::memory_order_acquire))
			{
				_consumer_slot = current & SNAPSHOT_SLOT_MASK;
				break;
			}
		}

		_core_context.tick_optional_contexts(_snapshot_slots[_consumer_slot]);
	}

	void stock_world_renderer_v2_t::build_render_view(const world_renderer_camera_t& camera, const vec2u16_t& resolution, f32 interpolation_alpha, world_renderer_view_t& out_view) const
	{
		ZoneScoped;

		const vec3f_t p	  = vec3f_t::lerp(camera.prev_pos, camera.pos, interpolation_alpha);
		const quat_t  rot = quat_t::slerp(camera.prev_rot, camera.rot, interpolation_alpha);

		out_view.view		   = mat4x4_t::view(rot, p);
		out_view.inv_view	   = out_view.view.inverse();
		out_view.proj		   = mat4x4_t::perspective_reverse_z(camera.fov_degrees, static_cast<f32>(resolution.x) / static_cast<f32>(resolution.y), camera.near_plane, camera.far_plane);
		out_view.view_proj	   = out_view.proj * out_view.view;
		out_view.frustum	   = frustum_t::extract(out_view.view_proj);
		out_view.inv_proj	   = out_view.proj.inverse();
		out_view.inv_view_proj = out_view.view_proj.inverse();
		out_view.pos		   = p;
		out_view.near_plane	   = camera.near_plane;
		out_view.far_plane	   = camera.far_plane;
		out_view.fov_rads	   = camera.fov_degrees * DEG_2_RAD;
	}

	void stock_world_renderer_v2_t::render_scene(f32 interpolation_alpha, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		_draw_call_count = 0;

		const stock_world_renderer_v2_snapshot_t& snapshot = _snapshot_slots[_consumer_slot];
		world_renderer_view_t&					  view	   = _render_views[frame_index];

		build_render_view(snapshot.main_view, _core_context.get_size(), interpolation_alpha, view);

		stock_world_renderer_v2_passes_t::record_prepare(_core_context, _prepare, snapshot, view, interpolation_alpha, frame_index);

		gfx_backend&	   backend						= gfx_backend::get();
		const gfx_handle_t queue_gfx					= backend.get_queue_gfx();
		const gfx_handle_t queue_compute				= backend.get_queue_compute();
		const gfx_handle_t cmd_prepare					= _core_context.get_command_buffer_prepare(frame_index);
		const gfx_handle_t cmd_depth					= _core_context.get_command_buffer_depth(frame_index);
		const gfx_handle_t cmd_gbuffer					= _core_context.get_command_buffer_gbuffer(frame_index);
		const gfx_handle_t cmd_lighting					= _core_context.get_command_buffer_lighting(frame_index);
		const gfx_handle_t cmd_forward					= _core_context.get_command_buffer_forward(frame_index);
		const gfx_handle_t cmd_clustered_lighting		= _core_context.get_command_buffer_clustered_lighting(frame_index);
		const gfx_handle_t clustered_lighting_semaphore = _core_context.get_clustered_lighting_semaphore(frame_index);
		const u64		   prepare_ready				= _core_context.next_clustered_lighting_semaphore_value(frame_index);
		const u64		   clustered_lighting_ready		= _core_context.next_clustered_lighting_semaphore_value(frame_index);

		backend.submit_commands(queue_gfx, &cmd_prepare, 1);
		backend.queue_signal(queue_gfx, &clustered_lighting_semaphore, &prepare_ready, 1);

		if (SFG_IS_RENDER_THREAD())
		{
			perf_metrics_t& metrics = perf_metrics_t::get();
			metrics.add_metric_render(SFG_PERF_METRIC_WORLD_VISIBLE_RENDERABLES, {.name = "Visible renderables", .value = _prepare.get_visible_renderables_count(), .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
			metrics.add_metric_render(SFG_PERF_METRIC_WORLD_BONES, {.name = "Bones", .value = static_cast<i64>(snapshot.bones.size()), .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
			metrics.add_metric_render(SFG_PERF_METRIC_WORLD_LIGHTS, {.name = "Lights", .value = static_cast<i64>(snapshot.lights.size()), .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
			metrics.add_metric_render(SFG_PERF_METRIC_WORLD_PROBES, {.name = "Probes", .value = _prepare.get_reflection_probe_count(), .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
		}

		const bool has_shadows	  = _core_context.get_shadow_context().get_view_max() > 0 && _prepare.get_shadow_views().size != 0;
		const bool ssao_active	  = snapshot.post_process.ssao.enabled != 0 && _core_context.get_ssao_context().is_created();
		const bool gi_active	  = _core_context.get_gi_context().is_active();
		const bool bloom_active	  = snapshot.post_process.bloom.enabled != 0 && _core_context.get_post_context().is_bloom_created();
		const bool has_reflection = _prepare.get_reflection_capture().allocation != nullptr;

		const u32 render_task_indices[5] = {0, 1, 2, 3, 4};
		const u32 first_phase_task_count = 3u + static_cast<u32>(ssao_active) + static_cast<u32>(has_reflection);
		u32		  task_draw_counts[5]	 = {};

		std::for_each(std::execution::par, render_task_indices, render_task_indices + first_phase_task_count, [&](u32 task_index) {
			render_access_scope_t render_scope = {};

			switch (task_index)
			{
			case 0:
				task_draw_counts[task_index] += stock_world_renderer_v2_passes_t::record_depth_prepass(_core_context, _prepare, frame_index, global_cbv_index, global_layout);

				if (has_shadows)
					task_draw_counts[task_index] += stock_world_renderer_v2_passes_t::record_shadows(_core_context, _prepare, frame_index, global_cbv_index, global_layout);

				return;
			case 1:
				task_draw_counts[task_index] += stock_world_renderer_v2_passes_t::record_gbuffer(_core_context, _prepare, frame_index, global_cbv_index, global_layout);
				return;
			case 2:
				stock_world_renderer_v2_passes_t::record_clustered_lighting(_core_context, _prepare, _shaders, frame_index, global_cbv_index);
				return;
			default:
				break;
			}

			if (ssao_active && task_index == 3u)
			{
				stock_world_renderer_v2_passes_t::record_ssao(_core_context, _shaders, frame_index, global_cbv_index);
				return;
			}

			SFG_ASSERT(has_reflection && task_index == (ssao_active ? 4u : 3u));

			task_draw_counts[task_index] += stock_world_renderer_v2_passes_t::record_reflection_capture(_core_context, _prepare, snapshot, frame_index, global_cbv_index, global_layout);
			stock_world_renderer_v2_passes_t::record_reflection_prefilter(_core_context, _prepare, _shaders, frame_index, global_cbv_index);
		});

		for (u32 count : task_draw_counts)
			_draw_call_count += count;

		const gfx_handle_t depth_gbuffer_commands[2] = {cmd_depth, cmd_gbuffer};
		backend.submit_commands(queue_gfx, depth_gbuffer_commands, 2);

		backend.queue_wait(queue_compute, &clustered_lighting_semaphore, &prepare_ready, 1);
		backend.submit_commands(queue_compute, &cmd_clustered_lighting, 1);
		backend.queue_signal(queue_compute, &clustered_lighting_semaphore, &clustered_lighting_ready, 1);

		if (gi_active)
			_core_context.get_gi_context().begin_compute(frame_index);

		gfx_handle_t ssao_semaphore = {};
		u64			 ssao_ready		= 0;

		if (ssao_active)
		{
			const stock_world_renderer_v2_ssao_context_t& ssao_context	= _core_context.get_ssao_context();
			const gfx_handle_t							  cmd_ssao		= ssao_context.get_command_buffer(frame_index);
			const u64									  gbuffer_ready = ssao_context.next_semaphore_value(frame_index);

			ssao_semaphore = ssao_context.get_semaphore(frame_index);
			ssao_ready	   = ssao_context.next_semaphore_value(frame_index);

			backend.queue_signal(queue_gfx, &ssao_semaphore, &gbuffer_ready, 1);
			backend.queue_wait(queue_compute, &ssao_semaphore, &gbuffer_ready, 1);
			backend.submit_commands(queue_compute, &cmd_ssao, 1);
			backend.queue_signal(queue_compute, &ssao_semaphore, &ssao_ready, 1);
		}

		if (has_shadows)
		{
			const gfx_handle_t cmd_shadows = _core_context.get_shadow_context().get_command_buffer(frame_index);
			backend.submit_commands(queue_gfx, &cmd_shadows, 1);
		}

		backend.queue_wait(queue_gfx, &clustered_lighting_semaphore, &clustered_lighting_ready, 1);

		gfx_handle_t reflection_semaphore	 = {};
		u64			 reflection_filter_ready = 0;

		if (has_reflection)
		{
			const stock_world_renderer_v2_reflection_context_t& reflection_context		 = _core_context.get_reflection_context();
			const gfx_handle_t									cmd_reflection_graphics	 = reflection_context.get_command_buffer_graphics(frame_index);
			const gfx_handle_t									cmd_reflection_compute	 = reflection_context.get_command_buffer_compute(frame_index);
			const u64											reflection_capture_ready = reflection_context.next_semaphore_value(frame_index);

			reflection_semaphore	= reflection_context.get_semaphore(frame_index);
			reflection_filter_ready = reflection_context.next_semaphore_value(frame_index);

			backend.submit_commands(queue_gfx, &cmd_reflection_graphics, 1);
			backend.queue_signal(queue_gfx, &reflection_semaphore, &reflection_capture_ready, 1);
			backend.queue_wait(queue_compute, &reflection_semaphore, &reflection_capture_ready, 1);
			backend.submit_commands(queue_compute, &cmd_reflection_compute, 1);
			backend.queue_signal(queue_compute, &reflection_semaphore, &reflection_filter_ready, 1);
		}

		if (ssao_active)
			backend.queue_wait(queue_gfx, &ssao_semaphore, &ssao_ready, 1);

		{
			render_access_scope_t render_scope = {};

			_core_context.get_gi_context().render(_core_context, _shaders, snapshot, view, frame_index, global_cbv_index);
			_draw_call_count += stock_world_renderer_v2_passes_t::record_lighting(_core_context, _shaders, snapshot, frame_index, global_cbv_index, global_layout);
			_draw_call_count += stock_world_renderer_v2_passes_t::record_forward(_core_context, _prepare, snapshot, view, frame_index, global_cbv_index, global_layout);
		}

		if (has_reflection)
			backend.queue_wait(queue_gfx, &reflection_semaphore, &reflection_filter_ready, 1);

		if (_core_context.get_gi_context().is_active())
		{
			backend.submit_commands(queue_gfx, &cmd_lighting, 1);
			_core_context.get_gi_context().capture_history(_core_context, frame_index);
			backend.submit_commands(queue_gfx, &cmd_forward, 1);
		}
		else
		{
			const gfx_handle_t lighting_forward_commands[2] = {cmd_lighting, cmd_forward};
			backend.submit_commands(queue_gfx, lighting_forward_commands, 2);
		}

		if (bloom_active)
		{
			const stock_world_renderer_v2_post_context_t& post_context	  = _core_context.get_post_context();
			const gfx_handle_t							  bloom_semaphore = post_context.get_bloom_semaphore(frame_index);
			const u64									  lighting_ready  = post_context.next_bloom_semaphore_value(frame_index);
			const u64									  bloom_ready	  = post_context.next_bloom_semaphore_value(frame_index);
			const gfx_handle_t							  cmd_bloom		  = post_context.get_bloom_command_buffer(frame_index);

			backend.queue_signal(queue_gfx, &bloom_semaphore, &lighting_ready, 1);

			stock_world_renderer_v2_passes_t::record_bloom(_core_context, _shaders, frame_index, global_cbv_index);

			backend.queue_wait(queue_compute, &bloom_semaphore, &lighting_ready, 1);
			backend.submit_commands(queue_compute, &cmd_bloom, 1);
			backend.queue_signal(queue_compute, &bloom_semaphore, &bloom_ready, 1);
			backend.queue_wait(queue_gfx, &bloom_semaphore, &bloom_ready, 1);
		}
	}

	void stock_world_renderer_v2_t::render_post_process(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		_draw_call_count += stock_world_renderer_v2_passes_t::record_post_process(_core_context, _shaders, _snapshot_slots[_consumer_slot], frame_index, global_cbv_index, global_layout);

		gfx_backend&	   backend = gfx_backend::get();
		const gfx_handle_t command = _core_context.get_command_buffer_post(frame_index);
		backend.submit_commands(backend.get_queue_gfx(), &command, 1);
	}

	void stock_world_renderer_v2_t::render_finalize(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		ZoneScoped;

		_draw_call_count += stock_world_renderer_v2_passes_t::record_finalize(_core_context, _prepare, _shaders, _snapshot_slots[_consumer_slot], _render_views[frame_index], frame_index, global_cbv_index, global_layout);

		gfx_backend&	   backend = gfx_backend::get();
		const gfx_handle_t command = _core_context.get_command_buffer_finalize(frame_index);
		backend.submit_commands(backend.get_queue_gfx(), &command, 1);

		if (SFG_IS_RENDER_THREAD())
			perf_metrics_t::get().add_metric_render(SFG_PERF_METRIC_WORLD_DRAW_CALLS, {.name = "World draw calls", .value = _draw_call_count, .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
	}

	void stock_world_renderer_v2_t::draw_selection(gfx_handle_t cmd, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		_draw_call_count += stock_world_renderer_v2_passes_t::record_selection(cmd, _core_context, _prepare, selected_entities, frame_index, global_cbv_index, global_layout);

		if (SFG_IS_RENDER_THREAD())
			perf_metrics_t::get().add_metric_render(SFG_PERF_METRIC_WORLD_DRAW_CALLS, {.name = "World draw calls", .value = _draw_call_count, .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
	}

	void stock_world_renderer_v2_t::draw_entity_ids(gfx_handle_t cmd, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		_draw_call_count += stock_world_renderer_v2_passes_t::record_entity_ids(cmd, _core_context, _prepare, frame_index, global_cbv_index, global_layout);

		if (SFG_IS_RENDER_THREAD())
			perf_metrics_t::get().add_metric_render(SFG_PERF_METRIC_WORLD_DRAW_CALLS, {.name = "World draw calls", .value = _draw_call_count, .category = perf_metric_category_e::draw, .detail_type = perf_metric_detail_type_e::detailed});
	}
}
