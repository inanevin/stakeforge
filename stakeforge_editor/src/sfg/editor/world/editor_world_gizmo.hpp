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

#include "editor/world/editor_transform.hpp"
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec2u16.hpp>

namespace sfg
{
	class color_t;
	class world_debug_draw_t;
	struct world_ray_t;
	struct world_renderer_view_t;

	enum class editor_gizmo_axis_e : u8
	{
		x,
		y,
		z,
		central,
		xy,
		yz,
		zx,
		invalid,
	};

	struct editor_gizmo_target_t
	{
		quat_t	rotation	  = quat_t::identity;
		quat_t	prev_rotation = quat_t::identity;
		vec3f_t position	  = vec3f_t::zero;
		vec3f_t prev_position = vec3f_t::zero;
		u32		generation	  = 0;
	};

	struct editor_gizmo_callbacks_t
	{
		bool (*get_target)(void* user_data, editor_gizmo_target_t& target) = nullptr;
		bool (*begin)(void* user_data)									   = nullptr;
		void (*update)(void* user_data, const mat4x3_t& delta)			   = nullptr;
		void (*commit)(void* user_data)									   = nullptr;
		void (*cancel)(void* user_data)									   = nullptr;
		void* user_data													   = nullptr;
		bool  allow_scale												   = true;
	};

	struct editor_gizmo_input_t
	{
		editor_gizmo_target_t			target		   = {};
		const world_renderer_view_t*	view		   = nullptr;
		vec2u16_t						resolution	   = vec2u16_t::zero;
		f32								snap_translate = 0.0f;
		f32								snap_rotate	   = 0.0f;
		f32								snap_scale	   = 0.0f;
		editor_transform_control_type_e control_type   = editor_transform_control_type_e::invalid;
		editor_transform_locality_e		locality	   = editor_transform_locality_e::world;
	};

	struct editor_gizmo_snap_grid_t
	{
		vec3f_t origin	= vec3f_t::zero;
		vec3f_t right	= vec3f_t::zero;
		vec3f_t up		= vec3f_t::zero;
		vec2f_t center	= vec2f_t::zero;
		f32		spacing = 0.0f;
		f32		radius	= 0.0f;
	};

	class SFG_EDITOR_API editor_world_gizmo_t final
	{
	public:
		static inline constexpr f32 PIXEL_SIZE			  = 90.0f;
		static inline constexpr f32 MIN_WORLD_SIZE		  = 0.05f;
		static inline constexpr f32 HIT_RADIUS_PX		  = 8.0f;
		static inline constexpr f32 CENTRAL_SIZE		  = 0.15f;
		static inline constexpr f32 CENTRAL_HIT_RADIUS_PX = 9.0f;
		static inline constexpr f32 PLANE_CENTER		  = 0.30f;
		static inline constexpr f32 PLANE_SIZE			  = 0.18f;
		static inline constexpr f32 PLANE_THICKNESS		  = 0.0125f;

		editor_world_gizmo_t()										 = default;
		~editor_world_gizmo_t()										 = default;
		editor_world_gizmo_t(const editor_world_gizmo_t&)			 = delete;
		editor_world_gizmo_t& operator=(const editor_world_gizmo_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void update_hover(const editor_gizmo_input_t& input, vec2f_t relative_position);
		void clear_hover();
		bool begin_action(const editor_gizmo_input_t& input, const editor_gizmo_callbacks_t& callbacks, vec2f_t relative_position);
		void update_action(const editor_gizmo_input_t& input, vec2f_t relative_position);
		void end_action(const editor_gizmo_input_t& input);
		void cancel_action();
		void draw_action_visualization(world_debug_draw_t& debug_draw, const color_t& line_color, const color_t& text_color, f32 text_size_px) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline editor_gizmo_axis_e get_hovered_axis() const
		{
			return _hovered_axis;
		}

		inline editor_gizmo_axis_e get_active_axis() const
		{
			return _active_axis;
		}

		inline bool is_action_active() const
		{
			return _action_active;
		}

		inline const editor_gizmo_snap_grid_t& get_snap_grid() const
		{
			return _snap_grid;
		}

	private:
		struct frame_t;
		struct hit_t;

		bool  calculate_frame(const editor_gizmo_input_t& input, frame_t& out_frame) const;
		hit_t pick(const frame_t& frame, editor_transform_control_type_e control_type, vec2f_t relative_position) const;
		bool  project_point(const frame_t& frame, const vec3f_t& point, vec2f_t& out_position) const;
		bool  calculate_axis_parameter(const world_ray_t& ray, const vec3f_t& pivot, const vec3f_t& axis, f32& out_parameter) const;
		bool  calculate_rotation_direction(const world_ray_t& ray, const vec3f_t& pivot, const vec3f_t& axis, vec3f_t& out_direction) const;
		bool  calculate_plane_point(const world_ray_t& ray, const vec3f_t& pivot, const vec3f_t& normal, vec3f_t& out_point) const;
		void  update_snap_grid(f32 snap_translate, const vec3f_t& translation);
		void  clear_action();

	private:
		editor_gizmo_callbacks_t		_callbacks					= {};
		editor_gizmo_snap_grid_t		_snap_grid					= {};
		quat_t							_orientation				= quat_t::identity;
		vec3f_t							_initial_rotation_direction = vec3f_t::zero;
		vec3f_t							_initial_plane_point		= vec3f_t::zero;
		vec3f_t							_central_plane_normal		= vec3f_t::zero;
		vec3f_t							_central_plane_right		= vec3f_t::zero;
		vec3f_t							_central_plane_up			= vec3f_t::zero;
		vec3f_t							_snap_grid_right			= vec3f_t::zero;
		vec3f_t							_snap_grid_up				= vec3f_t::zero;
		vec3f_t							_axis_world					= vec3f_t::zero;
		vec3f_t							_pivot						= vec3f_t::zero;
		vec3f_t							_current_translation		= vec3f_t::zero;
		vec3f_t							_current_scale				= vec3f_t::one;
		vec2f_t							_initial_mouse_pixels		= vec2f_t::zero;
		vec2f_t							_rotation_screen_tangent	= vec2f_t::zero;
		vec2f_t							_axis_screen_direction		= vec2f_t::zero;
		f32								_initial_axis_parameter		= 0.0f;
		f32								_axis_pixels_per_world		= 0.0f;
		f32								_world_scale				= 0.0f;
		f32								_rotation_angle_degrees		= 0.0f;
		f32								_current_axis_delta			= 0.0f;
		f32								_current_scale_factor		= 1.0f;
		u32								_target_generation			= 0;
		editor_transform_control_type_e _control_type				= {};
		editor_transform_locality_e		_locality					= {};
		editor_gizmo_axis_e				_hovered_axis				= editor_gizmo_axis_e::invalid;
		editor_gizmo_axis_e				_active_axis				= editor_gizmo_axis_e::invalid;
		bool							_axis_parameter_valid		= false;
		bool							_rotation_plane_valid		= false;
		bool							_central_plane_valid		= false;
		bool							_action_active				= false;
	};
}
