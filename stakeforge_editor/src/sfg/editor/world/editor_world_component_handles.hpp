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

#include <sfg/core/data/ostream.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec2u16.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class editor_world_edit_context_t;
	class world_t;
	struct world_renderer_view_t;

	class SFG_EDITOR_API editor_world_component_handles_t final
	{
	public:
		editor_world_component_handles_t()													 = default;
		~editor_world_component_handles_t()													 = default;
		editor_world_component_handles_t(const editor_world_component_handles_t&)			 = delete;
		editor_world_component_handles_t& operator=(const editor_world_component_handles_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(world_t& world, const editor_world_edit_context_t& context);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void update_hover(const world_renderer_view_t& view, vec2u16_t resolution, vec2f_t relative_position);
		void clear_hover();
		bool begin_action(const world_renderer_view_t& view, vec2u16_t resolution, vec2f_t relative_position);
		void update_action(const world_renderer_view_t& view, vec2u16_t resolution, vec2f_t relative_position);
		void end_action();
		void cancel_action();
		void draw_debug(const world_renderer_view_t& view, vec2u16_t resolution) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline bool is_hovered() const
		{
			return _hovered_id != INVALID_HANDLE_ID;
		}

		inline bool is_action_active() const
		{
			return _action_active;
		}

	private:
		static inline constexpr u32 INVALID_HANDLE_ID = 0xFFFFFFFFu;
		static inline constexpr u32 MAX_HANDLES		  = 64;

		enum class handle_kind_e : u8
		{
			invalid,
			decal_half_extent,
			reflection_probe_extent,
			post_process_extent,
			physical_box_extent,
			physical_sphere_radius,
			physical_capsule_radius,
			physical_capsule_half_height,
			physical_cylinder_radius,
			physical_cylinder_half_height,
			compound_box_extent,
			compound_sphere_radius,
			compound_capsule_radius,
			compound_capsule_half_height,
			compound_cylinder_radius,
			compound_cylinder_half_height,
			character_mover_radius,
			character_mover_half_height,
			light_point_range,
			light_spot_range,
			light_spot_cone,
			light_area_size,
			audio_min_distance,
			audio_max_distance,
			particle_box_extent,
			particle_sphere_radius,
			particle_cone_length,
			particle_cone_angle,
			line_point,
			blockout_face_pull,
			blockout_ramp_curve,
			blockout_stair_steps,
			blockout_cylinder_inner_radius,
			blockout_cylinder_bowl_curve,
			blockout_arch_height,
			blockout_poly_point,
			blockout_poly_fillet,
		};

		enum class drag_mode_e : u8
		{
			axis_scalar,
			free_point,
		};

		struct handle_desc_t
		{
			vec3f_t		  position			= vec3f_t::zero;
			vec3f_t		  drag_axis			= vec3f_t::up;
			vec3f_t		  ref_origin		= vec3f_t::zero;
			vec3f_t		  ref_axis			= vec3f_t::forward;
			sid_t		  component_type	= 0;
			u32			  id				= INVALID_HANDLE_ID;
			f32			  value_scale		= 1.0f;
			f32			  current_value		= 0.0f;
			u8			  axis_index		= 0;
			u8			  sub_index			= 0;
			i8			  sign				= 1;
			handle_kind_e kind				= handle_kind_e::invalid;
			drag_mode_e	  drag_mode			= drag_mode_e::axis_scalar;
			bool		  supports_alt		= false;
			bool		  is_collider		= false;
			bool		  is_accent_magenta = false;
		};

		entity_id_t resolve_target_entity() const;
		u32			collect_handles(entity_id_t entity, handle_desc_t* out_handles, u32 max_handles) const;
		bool		find_handle_by_id(entity_id_t entity, u32 id, handle_desc_t& out_handle) const;
		void		restore_initial_state();
		void		clear_action();

	private:
		ostream_t						   _initial_component_stream = {};
		ostream_t						   _initial_transform_stream = {};
		world_t*						   _world					 = nullptr;
		const editor_world_edit_context_t* _context					 = nullptr;
		handle_desc_t					   _active_handle			 = {};
		vec3f_t							   _initial_handle_position	 = vec3f_t::zero;
		vec3f_t							   _initial_plane_normal	 = vec3f_t::forward;
		vec3f_t							   _initial_plane_point		 = vec3f_t::zero;
		vec3f_t							   _initial_entity_local_pos = vec3f_t::zero;
		vec3f_t							   _initial_local_offset	 = vec3f_t::zero;
		vec3f_t							   _initial_line_world_pos	 = vec3f_t::zero;
		vec3f_t							   _active_readout_pos		 = vec3f_t::zero;
		char							   _active_readout[96]		 = {};
		sid_t							   _active_component_type	 = 0;
		entity_id_t						   _active_entity			 = NULL_ENTITY_ID;
		u32								   _active_selection_gen	 = 0;
		u32								   _hovered_id				 = INVALID_HANDLE_ID;
		f32								   _initial_axis_param		 = 0.0f;
		f32								   _initial_value			 = 0.0f;
		f32								   _initial_secondary_value	 = 0.0f;
		bool							   _has_initial_transform	 = false;
		bool							   _transform_modified		 = false;
		bool							   _plane_valid				 = false;
		bool							   _axis_valid				 = false;
		bool							   _action_active			 = false;
	};
}
