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

#include "editor/editor_exports.hpp"

#include "editor/world/editor_world_handle.hpp"
#include "editor/world/editor_world_placement_controller.hpp"
#include <sfg/core/data/inplace_vector.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec2u16.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

namespace sfg
{
	class editor_world_t;
	struct world_renderer_view_t;

	enum class editor_blockout_tool_mode_e : u8
	{
		select_edit,
		place_box,
		place_ramp,
		place_stairs,
		place_cylinder,
		place_arch,
		draw_poly,
	};

	class SFG_EDITOR_API editor_blockout_tool_t final
	{
	public:
		editor_blockout_tool_t()										 = default;
		~editor_blockout_tool_t()										 = default;
		editor_blockout_tool_t(const editor_blockout_tool_t&)			 = delete;
		editor_blockout_tool_t& operator=(const editor_blockout_tool_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(editor_world_t& editor_world, editor_world_handle_t handle);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void		set_enabled(bool enabled);
		void		set_mode(editor_blockout_tool_mode_e mode);
		void		update_hover(vec2f_t relative_position);
		bool		key_press(u16 key);
		void		cancel_active();
		inline void clear_hover()
		{
			_hover_valid = false;
		}

		bool commit_poly_draw();
		void draw_debug(const world_renderer_view_t& view, vec2u16_t resolution) const;

		static entity_id_t spawn_brush_entity(editor_world_handle_t world_handle, blockout_shape_e shape, const vec3f_t& world_pos, const vec3f_t& size, entity_id_t explicit_parent = NULL_ENTITY_ID);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline bool is_enabled() const
		{
			return _enabled;
		}

		inline editor_blockout_tool_mode_e get_mode() const
		{
			return _mode;
		}

		inline bool is_drawing_active() const
		{
			return _drag_placing || !_poly_points_world.empty();
		}

		inline u32 get_state_generation() const
		{
			return _state_generation;
		}

	private:
		void update_pointer_capture();
		bool resolve_placement_point(vec2f_t relative_position, vec3f_t& out_point);
		void get_footprint(vec3f_t& center, vec3f_t& size) const;

		static bool on_drag_begin(const vec2f_t& relative_position, void* user_data);
		static void on_drag_update(const vec2f_t& relative_position, void* user_data);
		static void on_drag_end(void* user_data);

	private:
		inplace_vector_t<vec3f_t, component_blockout_brush_t::MAX_POLY_POINTS> _poly_points_world = {};
		editor_world_t*														   _editor_world	  = nullptr;
		editor_world_handle_t												   _world_handle	  = {};
		editor_placement_t													   _plane			  = {};
		vec3f_t																   _drag_current	  = vec3f_t::zero;
		vec3f_t																   _hover_point		  = vec3f_t::zero;
		u32																	   _state_generation  = 0;
		editor_blockout_tool_mode_e											   _mode			  = editor_blockout_tool_mode_e::select_edit;
		bool																   _enabled			  = false;
		bool																   _drag_placing	  = false;
		bool																   _hover_valid		  = false;
	};
}
