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

#include "core/data/span.hpp"

namespace sfg
{
	void stock_world_renderer_v2_t::init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config)
	{
		_shaders.init();
	}

	void stock_world_renderer_v2_t::uninit()
	{
		_shaders.uninit();
	}

	void stock_world_renderer_v2_t::resize(vec2u16_t size)
	{
	}

	void stock_world_renderer_v2_t::collect_timings(u8 frame_index)
	{
	}

	u8 stock_world_renderer_v2_t::produce_snapshot(world_t& world, const project_settings_t& project_settings, const world_renderer_snapshot_timing_t& timing)
	{
		return 0;
	}

	void stock_world_renderer_v2_t::publish_snapshot()
	{
	}

	void stock_world_renderer_v2_t::acquire_snapshot()
	{
	}

	void stock_world_renderer_v2_t::build_render_view(const world_renderer_camera_t& camera, const vec2u16_t& resolution, f32 interpolation_alpha, world_renderer_view_t& out_view) const
	{
	}

	void stock_world_renderer_v2_t::render_scene(f32 interpolation_alpha, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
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
