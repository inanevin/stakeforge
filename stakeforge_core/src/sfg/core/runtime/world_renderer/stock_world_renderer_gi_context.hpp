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

#include "core/gfx/common/gfx_constants.hpp"
#include "core/runtime/project/rendering_project_settings.hpp"

namespace sfg
{
	class stock_world_renderer_context_t;
	struct stock_world_renderer_snapshot_t;
	struct stock_world_renderer_prep_data_t;
	struct world_renderer_view_t;
	struct vec2u16_t;
	struct world_render_context_config_t;
	struct stock_world_renderer_gi_state_t;
	struct render_pass_color_attachment_t;

	class SFG_API stock_world_renderer_gi_context_t final
	{
	public:
		stock_world_renderer_gi_context_t()															 = default;
		~stock_world_renderer_gi_context_t()														 = default;
		stock_world_renderer_gi_context_t(const stock_world_renderer_gi_context_t& other)			 = delete;
		stock_world_renderer_gi_context_t& operator=(const stock_world_renderer_gi_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(const world_render_context_config_t& config);
		void uninit();
		void create_resources(vec2u16_t size);
		void destroy_resources();
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		i64	 collect_timings(u8 frame_index) const;
		void prepare(const stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, const world_renderer_view_t& view, u8 frame_index);
		void begin_compute(u8 frame_index);
		void render(const stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& view, u8 frame_index, gpu_index_t global_cbv_index);
		void finish_compute(const stock_world_renderer_context_t& ctx, gfx_handle_t command, u8 frame_index);
		void capture_history(const stock_world_renderer_context_t& ctx, u8 frame_index);
		void prepare_motion(gfx_handle_t command, render_pass_color_attachment_t& attachment, u8 frame_index) const;
		void finish_motion(gfx_handle_t command) const;
		void prepare_feedback(gfx_handle_t command, render_pass_color_attachment_t& attachment) const;

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		bool is_created() const
		{
			return _state != nullptr;
		}

		bool is_active() const
		{
			return _active && !_failed;
		}

	private:
		stock_world_renderer_gi_state_t* _state				 = nullptr;
		brixelizer_gi_settings_t		 _config			 = {};
		gfx_handle_t					 _prepare_shader	 = {};
		gfx_handle_t					 _environment_shader = {};
		u32								 _mesh_capacity		 = 0;
		u32								 _entity_capacity	 = 0;
		u32								 _bone_capacity		 = 0;
		bool							 _active			 = false;
		bool							 _failed			 = false;
		bool							 _record_timings	 = false;
		bool							 _compute_pending	 = false;
	};
}
