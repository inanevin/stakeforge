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

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "world_canvas_types.hpp"
#include "core/math/vec2f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	class world_t;
	struct world_canvas_render_snapshot_t;
	struct world_canvas_draw_snapshot_t;
	struct component_system_canvas_t;
	struct widget_runtime_t;

	namespace ui
	{
		class ui_context;
	}

	class SFG_API world_canvas_controller_t final
	{
	public:
		world_canvas_controller_t()											   = default;
		~world_canvas_controller_t()										   = default;
		world_canvas_controller_t(const world_canvas_controller_t&)			   = delete;
		world_canvas_controller_t& operator=(const world_canvas_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(world_t& world);
		void uninit();
		void clear();
		void clear_widgets();
		void destroy_entity(entity_id_t entity);
		void sync_create_destroy_canvases();
		void tick(f32 dt_seconds);

		// -----------------------------------------------------------------------------
		// rendering
		// -----------------------------------------------------------------------------

		void write_render_snapshot(world_canvas_render_snapshot_t& snapshot) const;

		// -----------------------------------------------------------------------------
		// input
		// -----------------------------------------------------------------------------

		bool key_event(u16 key, u16 scan_code, u8 action);
		bool mouse_button_event(u8 button, u8 action, const vec2f_t& position);
		bool mouse_move_event(const vec2f_t& position);
		bool mouse_wheel_event(const vec2f_t& position, f32 delta);
		bool is_keyboard_focus_active() const;
		void dispatch_events();

		// -----------------------------------------------------------------------------
		// widgets
		// -----------------------------------------------------------------------------

		void respawn_widget(resource_handle_t widget_asset);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		ui::ui_context* get_ui_context(entity_id_t canvas);

	private:
		void					   create_canvas(entity_id_t entity, const component_canvas_t& component);
		void					   destroy_canvas(entity_id_t entity);
		void					   clear_canvas_widgets(component_system_canvas_t& runtime);
		void					   spawn_widget(component_system_canvas_t& runtime, resource_handle_t widget_handle);
		void					   spawn_widget_subtree(component_system_canvas_t& runtime, const widget_runtime_t& widget, ui::widget_id_t parent_id, sid_t first_child_guid, u32& spawned_count);
		bool					   map_position(const component_system_canvas_t& runtime, const vec2f_t& position, vec2f_t& mapped, f32& distance) const;
		component_system_canvas_t* route_pointer(const vec2f_t& position);
		void					   append_runtime(const component_system_canvas_t& runtime, world_canvas_draw_snapshot_t& destination) const;
		static bool				   is_recreation_required(const component_canvas_t& config, const component_canvas_t& other);

		world_t* _world = nullptr;
	};
}
