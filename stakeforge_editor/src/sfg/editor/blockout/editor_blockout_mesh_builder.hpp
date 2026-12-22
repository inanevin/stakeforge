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
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/runtime/resources/resource_handle.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

namespace sfg
{
	struct mesh_def_t;
	struct physics_collision_mesh_def_t;

	struct blockout_solid_t
	{
		vector_t<vec3f_t> positions = {};
		vector_t<u32>	  indices	= {};
		vector_t<u8>	  tri_slots = {};
	};

	struct blockout_uv_params_t
	{
		mat4x3_t		   world_matrix = mat4x3_t::identity;
		vec2f_t			   uv_scale		= vec2f_t::one;
		vec2f_t			   uv_offset	= vec2f_t::zero;
		f32				   uv_rotation	= 0.0f;
		blockout_uv_mode_e uv_mode		= blockout_uv_mode_e::local_box;
	};

	class SFG_EDITOR_API editor_blockout_mesh_builder_t final
	{
	public:
		static inline constexpr u64 DERIVED_GUID_MASK			  = 0xFFFF000000000000ull;
		static inline constexpr u64 DERIVED_MESH_GUID_PREFIX	  = 0xB10C000000000000ull;
		static inline constexpr u64 DERIVED_COLLISION_GUID_PREFIX = 0xB10D000000000000ull;

		editor_blockout_mesh_builder_t()												 = delete;
		~editor_blockout_mesh_builder_t()												 = delete;
		editor_blockout_mesh_builder_t(const editor_blockout_mesh_builder_t&)			 = delete;
		editor_blockout_mesh_builder_t& operator=(const editor_blockout_mesh_builder_t&) = delete;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		static bool				 build_brush_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid, bool smooth_stair_collision = false);
		static bool				 build_mesh_def_from_solid(const blockout_solid_t& solid, const blockout_uv_params_t& uv_params, const char* name, bool optimize_mesh, mesh_def_t& out_mesh_def);
		static bool				 build_collision_def_from_solid(const blockout_solid_t& solid, physics_collision_mesh_def_t& out_collision_def);
		static void				 build_expanded_poly_points(const component_blockout_brush_t& brush, vector_t<vec2f_t>& out_points);
		static void				 ensure_default_poly_points(component_blockout_brush_t& brush);
		static u64				 hash_brush_recipe(const component_blockout_brush_t& brush, const mat4x3_t& world_matrix, bool for_collision);
		static resource_handle_t derive_mesh_guid(u64 recipe_hash);
		static resource_handle_t derive_collision_guid(u64 collision_recipe_hash);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		static inline bool is_derived_mesh_guid(resource_handle_t handle)
		{
			return (handle & DERIVED_GUID_MASK) == DERIVED_MESH_GUID_PREFIX;
		}

		static inline bool is_derived_collision_guid(resource_handle_t handle)
		{
			return (handle & DERIVED_GUID_MASK) == DERIVED_COLLISION_GUID_PREFIX;
		}

		static inline bool is_derived_guid(resource_handle_t handle)
		{
			return is_derived_mesh_guid(handle) || is_derived_collision_guid(handle);
		}
	};
}
