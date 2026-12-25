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

#include <sfg/core/data/span.hpp>
#include <sfg/core/runtime/resources/resource_handle.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class world_debug_draw_t;
	class world_t;
	struct editor_world_snapshot_data_t;
	class mat4x3_t;
	struct component_system_transform_t;
	struct vec2u16_t;
	struct aabb_t;
	struct vec3f_t;
	enum class debug_draw_depth_e : u8;
	enum class editor_world_preview_environment_e : u8;

	struct editor_preview_scene_t
	{
		entity_id_t environment = NULL_ENTITY_ID;
		entity_id_t ground		= NULL_ENTITY_ID;
	};

	class SFG_EDITOR_API editor_world_util_t final
	{
	public:
		editor_world_util_t() = delete;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Returns the axis-aligned bounds of a local box after an affine transformation.</summary>
		static aabb_t transform_bounds(const aabb_t& local, const mat4x3_t& matrix);

		static aabb_t get_focus_bounds(const world_t& world, span_t<const entity_id_t> selected);

		/// <summary>Collects mesh bounds in world space or in the supplied reference frame.</summary>
		static bool get_entity_tree_mesh_bounds(const world_t& world, entity_id_t root, aabb_t& out_bounds, const mat4x3_t* world_to_frame = nullptr);
		/// <summary>Sets the preview skeleton and adds or removes its optional skinned mesh.</summary>
		static void		   set_skeleton_preview(world_t& world, entity_id_t entity, resource_handle_t skeleton, resource_handle_t mesh);
		static entity_id_t install_default_scene_light(world_t& world);
		static void		   apply_preview_environment(world_t& world, editor_preview_scene_t& scene, editor_world_preview_environment_e environment, f32 spotlight_y = 5.0f);
		static void		   update_preview_spotlight_height(world_t& world, const editor_preview_scene_t& scene, f32 spotlight_y);
		static void		   collect_component_icons(world_t& world, entity_id_t editor_camera_entity, editor_world_snapshot_data_t& snapshot);
		static void		   draw_selection_gizmos(world_t& world, span_t<const entity_id_t> selected_entities, const vec2u16_t& render_resolution);
		static void		   draw_bounding_boxes(world_t& world, entity_id_t editor_camera_entity);
		static void		   draw_transform_axes(world_debug_draw_t& debug_draw, const mat4x3_t& transform, f32 axis_length, f32 thickness_px, debug_draw_depth_e depth);

	private:
		static void draw_constraint_gizmos(world_t& world, entity_id_t entity, const component_system_transform_t& transform, world_debug_draw_t& debug_draw);
	};
}
