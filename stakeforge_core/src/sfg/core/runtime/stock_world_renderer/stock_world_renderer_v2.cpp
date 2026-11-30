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

#include "core/data/inplace_vector.hpp"
#include "core/data/span.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/io/assert.hpp"
#include "core/math/math.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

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
		_core_context.init(config);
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

		_producer_slot = 0;
		_consumer_slot = 1;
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
		_producer_slot = 0;
		_consumer_slot = 0;
	}

	void stock_world_renderer_v2_t::resize(vec2u16_t size)
	{
		_core_context.resize(size);
		_prepare.reset_history();
	}

	void stock_world_renderer_v2_t::collect_timings(u8 frame_index)
	{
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

		const stock_world_renderer_v2_snapshot_t& snapshot = _snapshot_slots[_consumer_slot];
		world_renderer_view_t&					  view	   = _render_views[frame_index];

		build_render_view(snapshot.main_view, _core_context.get_size(), interpolation_alpha, view);

		stock_world_renderer_v2_passes_t::record_prepare(_core_context, _prepare, snapshot, view, interpolation_alpha, frame_index);
		stock_world_renderer_v2_passes_t::record_shadows(_core_context, _prepare, frame_index, global_cbv_index, global_layout);
		stock_world_renderer_v2_passes_t::record_depth_prepass(_core_context, _prepare, frame_index, global_cbv_index, global_layout);
		stock_world_renderer_v2_passes_t::record_gbuffer(_core_context, _prepare, frame_index, global_cbv_index, global_layout);

		inplace_vector_t<gfx_handle_t, 4> cmds = {};
		cmds.push_back(_core_context.get_command_buffer_prepare(frame_index));

		if (_core_context.get_shadow_context().get_view_max() > 0)
			cmds.push_back(_core_context.get_shadow_context().get_command_buffer(frame_index));

		cmds.push_back(_core_context.get_command_buffer_depth(frame_index));
		cmds.push_back(_core_context.get_command_buffer_gbuffer(frame_index));

		gfx_backend& backend = gfx_backend::get();
		backend.submit_commands(backend.get_queue_gfx(), cmds.data(), static_cast<u8>(cmds.size()));
	}

	void stock_world_renderer_v2_t::render_post_process(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
	}

	void stock_world_renderer_v2_t::render_finalize(u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
	}

	void stock_world_renderer_v2_t::draw_selection(gfx_handle_t cmd, span_t<const entity_id_t> selected_entities, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const
	{
	}

	void stock_world_renderer_v2_t::draw_entity_ids(gfx_handle_t cmd, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout) const
	{
	}
}
