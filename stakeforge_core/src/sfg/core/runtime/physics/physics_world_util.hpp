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

#ifndef SFG_CORE_BUILDING
#error "physics_world_util.hpp is internal to stakeforge_core and must not be included externally"
#endif

#include "core/math/quat.hpp"
#include "core/math/vec3f.hpp"
#include "core/runtime/physics/physics_types.hpp"
#include "core/runtime/world/system_components.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace JPH
{
	enum class EMotorState;
	class PhysicsSystem;
	class Shape;
	class TwoBodyConstraintSettings;
}

namespace sfg
{
	class world_t;
	struct component_cone_constraint_t;
	struct component_distance_constraint_t;
	struct component_fixed_constraint_t;
	struct component_hinge_constraint_t;
	struct component_physical_t;
	struct component_point_constraint_t;
	struct component_pulley_constraint_t;
	struct component_six_dof_constraint_t;
	struct component_slider_constraint_t;
	struct component_swing_twist_constraint_t;
	struct component_vehicle_constraint_t;

	/// <summary>[Engine Internal] Jolt shape builders, constraint builders, and math/layer conversion helpers used internally by <see cref="physics_world_t"/>.</summary>
	class physics_world_util_t final
	{
	public:
		physics_world_util_t() = delete;

		// -----------------------------------------------------------------------------
		// shapes
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Constructs a Jolt collider shape (primitive, mesh, or compound) for <paramref name="entity"/> scaled by <paramref name="scale"/>.</summary>
		static JPH::RefConst<JPH::Shape> create_shape(world_t& world, entity_id_t entity, const component_physical_t& physical, const vec3f_t& scale);

		// -----------------------------------------------------------------------------
		// constraints
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Creates Jolt constraints for all constraint components attached to <paramref name="entity"/>.</summary>
		static bool create_constraints(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, component_system_constraints_t& system_constraints);

		/// <summary>[Engine Internal] Removes and releases all Jolt constraints tracked in <paramref name="system_constraints"/>.</summary>
		static void destroy_constraints(JPH::PhysicsSystem& system, component_system_constraints_t& system_constraints);

		/// <summary>[Engine Internal] Synchronizes live ECS constraint motor/limit properties onto their active Jolt constraints.</summary>
		static void sync_constraint_properties(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_system_constraints_t& system_constraints);

		// -----------------------------------------------------------------------------
		// conversions
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Converts a Stakeforge <see cref="vec3f_t"/> to a Jolt <c>Vec3</c>.</summary>
		static JPH::Vec3 to_jolt(const vec3f_t& value);

		/// <summary>[Engine Internal] Converts a Stakeforge world position <see cref="vec3f_t"/> to a Jolt <c>RVec3</c>.</summary>
		static JPH::RVec3 to_jolt_position(const vec3f_t& value);

		/// <summary>[Engine Internal] Converts a Stakeforge <see cref="quat_t"/> to a Jolt <c>Quat</c>.</summary>
		static JPH::Quat to_jolt(const quat_t& value);

		/// <summary>[Engine Internal] Converts a Stakeforge <see cref="physics_motion_type_e"/> to a Jolt <c>EMotionType</c>.</summary>
		static JPH::EMotionType to_jolt(physics_motion_type_e motion_type);

		/// <summary>[Engine Internal] Converts a Jolt <c>Vec3</c> back to a Stakeforge <see cref="vec3f_t"/>.</summary>
		static vec3f_t from_jolt(JPH::Vec3Arg value);

		/// <summary>[Engine Internal] Converts a Jolt <c>Quat</c> back to a Stakeforge <see cref="quat_t"/>.</summary>
		static quat_t from_jolt(JPH::QuatArg value);

		/// <summary>[Engine Internal] Encodes a project collision layer index and motion type into a Jolt <c>ObjectLayer</c>.</summary>
		static JPH::ObjectLayer make_object_layer(u8 project_layer, physics_motion_type_e motion_type);

		/// <summary>[Engine Internal] Extracts the project collision layer index from a Jolt <c>ObjectLayer</c>.</summary>
		static u8 get_project_layer(JPH::ObjectLayer layer);

		/// <summary>[Engine Internal] Returns true if <paramref name="layer"/> encodes a moving (dynamic or kinematic) broad-phase layer.</summary>
		static bool is_moving_layer(JPH::ObjectLayer layer);

	private:
		struct constraint_create_context_t
		{
			mat4x3_t	transform		 = mat4x3_t::identity;
			mat4x3_t	target_transform = mat4x3_t::identity;
			quat_t		rotation		 = quat_t::identity;
			quat_t		target_rotation	 = quat_t::identity;
			u32			body_id			 = UINT32_MAX;
			u32			target_body_id	 = UINT32_MAX;
			entity_id_t entity			 = NULL_ENTITY_ID;
			entity_id_t target_entity	 = NULL_ENTITY_ID;
		};

		static JPH::RefConst<JPH::Shape> create_shape_from_properties(
			entity_id_t entity, physics_motion_type_e motion_type, physics_shape_type_e shape_type, const vec3f_t& half_extent, f32 radius, f32 half_height, resource_handle_t collision_mesh, const vec3f_t& scale);
		static JPH::RefConst<JPH::Shape> create_compound_shape(world_t& world, entity_id_t entity, const component_physical_t& physical, const vec3f_t& scale);

		static JPH::EMotorState to_jolt(physics_constraint_motor_state_e motor_state);
		static bool				get_constraint_create_context(world_t& world, entity_id_t entity, entity_guid_t target_guid, constraint_create_context_t& out_context);
		static bool				add_two_body_constraint(JPH::PhysicsSystem& system, const constraint_create_context_t& context, system_constraint_type_e type, const JPH::TwoBodyConstraintSettings& settings, component_system_constraints_t& system_constraints);
		static void				wake_constraint_bodies(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const system_constraint_slot_t& slot);
		static bool				create_fixed_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_fixed_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_distance_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_distance_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_point_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_point_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_hinge_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_hinge_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_cone_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_cone_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_slider_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_slider_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_swing_twist_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_swing_twist_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_six_dof_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_six_dof_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_pulley_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_pulley_constraint_t& component, component_system_constraints_t& system_constraints);
		static bool				create_vehicle_constraint(world_t& world, JPH::PhysicsSystem& system, entity_id_t entity, const component_vehicle_constraint_t& component, component_system_constraints_t& system_constraints);
	};
}
