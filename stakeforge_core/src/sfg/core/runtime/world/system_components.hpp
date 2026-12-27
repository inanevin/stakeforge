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

#include "core/audio/audio_engine.hpp"
#include "core/common/type_id.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/aabb.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec3f.hpp"
#include "core/memory/chunk_handle.hpp"
#include "core/runtime/animation/common_animation.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/world_camera_types.hpp"
#include "world_canvas_types.hpp"
#include "core/runtime/resources/common_resources.hpp"

namespace JPH
{
	class CharacterVirtual;
	class Constraint;
	class Ragdoll;
}

namespace sfg
{
	namespace ui
	{
		class ui_context_t;
	}

	struct world_canvas_events_t;

	/// <summary>[Engine Internal] Enumerates the constraint slot indices tracked inside <see cref="component_system_constraints_t"/>.</summary>
	enum class system_constraint_type_e : u8
	{
		fixed,
		distance,
		point,
		hinge,
		cone,
		slider,
		swing_twist,
		six_dof,
		pulley,
		vehicle,
		count,
	};

	/// <summary>[Engine Internal] Live Jolt constraint pointer and target entity reference for a single constraint slot.</summary>
	struct system_constraint_slot_t
	{
		JPH::Constraint* constraint	   = nullptr;
		entity_id_t		 target_entity = NULL_ENTITY_ID;
	};

	/// <summary>[Engine Internal] Dirty, interpolation-snap, and physics-sync flags on <see cref="component_system_transform_t"/>.</summary>
	enum system_transform_flags_e : u16
	{
		system_transform_flag_dirty				   = 1 << 0,
		system_transform_flag_snap_interpolation   = 1 << 1,
		system_transform_flag_physics_pose_pending = 1 << 2,
	};

	/// <summary>[Engine Internal] Cached previous and current world-space transforms maintained by <see cref="world_t"/> for rendering, physics, and interpolation.</summary>
	struct component_system_transform_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_transform";

		mat4x3_t prev_abs_mat	= mat4x3_t::identity;
		mat4x3_t abs_mat		= mat4x3_t::identity;
		quat_t	 prev_abs_rot	= quat_t::identity;
		quat_t	 abs_rot		= quat_t::identity;
		vec3f_t	 prev_abs_pos	= vec3f_t::zero;
		vec3f_t	 prev_abs_scale = vec3f_t::one;
		vec3f_t	 abs_pos		= vec3f_t::zero;
		vec3f_t	 abs_scale		= vec3f_t::one;
		u16		 flags			= system_transform_flag_dirty;
	};

	SFG_DEFINE_TYPE_ID(component_system_transform_t);

	/// <summary>[Engine Internal] Cached local or world-space bounding box synchronized for culling and picking.</summary>
	struct component_system_aabb_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_aabb";

		aabb_t bounds		  = {};
		bool   is_world_space = false;
	};

	SFG_DEFINE_TYPE_ID(component_system_aabb_t);

	/// <summary>[Engine Internal] Per-instance skeletal pose buffers owned by <see cref="animation_processor_t"/>.</summary>
	struct component_system_skeleton_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_skeleton";

		resource_handle_t skeleton					= NULL_RESOURCE_HANDLE;
		chunk_handle32_t  local_pose				= {};
		chunk_handle32_t  model_pose				= {};
		chunk_handle32_t  skinning_matrices			= {};
		vec2f_t			  motion_reference_position = vec2f_t::zero;
		u32				  motion_joint_index		= UINT32_MAX;
		u32				  joint_count				= 0;
		bool			  in_place					= false;
		bool			  needs_evaluation			= true;
		bool			  needs_skinning			= true;
		bool			  ragdoll_active			= false;
	};

	SFG_DEFINE_TYPE_ID(component_system_skeleton_t);

	/// <summary>[Engine Internal] Cached nearest skeleton owner for a renderable mesh.</summary>
	struct component_system_skinned_mesh_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_skinned_mesh_renderer";

		entity_id_t skeleton_entity = NULL_ENTITY_ID;
	};

	SFG_DEFINE_TYPE_ID(component_system_skinned_mesh_renderer_t);

	/// <summary>[Engine Internal] Optional blended local pose supplied by a sequence player.</summary>
	struct component_system_pose_override_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_pose_override";

		chunk_handle32_t local_pose = {};
		entity_id_t		 owner		= NULL_ENTITY_ID;
		bool			 in_place	= false;
	};

	SFG_DEFINE_TYPE_ID(component_system_pose_override_t);

	/// <summary>[Engine Internal] Live Jolt ragdoll handle and joint pose buffers owned by <see cref="physics_world_t"/>.</summary>
	struct component_system_ragdoll_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_ragdoll";

		JPH::Ragdoll*	  ragdoll			= nullptr;
		mat4x3_t		  entity_from_root	= mat4x3_t::identity;
		aabb_t			  world_bounds		= {};
		chunk_handle32_t  frozen_local_pose = {};
		chunk_handle32_t  joint_global_pose = {};
		chunk_handle32_t  part_joints		= {};
		resource_handle_t ragdoll_resource	= NULL_RESOURCE_HANDLE;
		resource_handle_t physical_material = NULL_RESOURCE_HANDLE;
		resource_handle_t skeleton			= NULL_RESOURCE_HANDLE;
		u32				  joint_count		= 0;
		u8				  collision_layer	= 0;
	};

	SFG_DEFINE_TYPE_ID(component_system_ragdoll_t);

	/// <summary>[Engine Internal] Runtime particle buffer chunk handle and emitter playback counters owned by <see cref="world_particle_simulation_t"/>.</summary>
	struct component_system_particle_emitter_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_particle_emitter";

		aabb_t			 bounds				  = {};
		chunk_handle32_t particles			  = {};
		f32				 emitter_age		  = 0.0f;
		f32				 emission_accumulator = 0.0f;
		u32				 particle_count		  = 0;
		u32				 max_particles		  = 0;
		u32				 spawn_serial		  = 0;
		u32				 instance_seed		  = 0;
		u32				 elapsed_steps		  = 0;
		u32				 completed_loops	  = 0;
		u32				 pending_burst_count  = 0;
		u8				 burst_emitted		  = 0;
		u8				 paused				  = 0;
		u8				 playing			  = 0;
	};

	SFG_DEFINE_TYPE_ID(component_system_particle_emitter_t);

	/// <summary>[Engine Internal] Resolved GPU texture handle and UV subrect cached for a sprite renderer.</summary>
	struct component_system_sprite_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_sprite_renderer";

		render_resource_handle_t texture	  = {};
		vec2f_t					 uv_start	  = vec2f_t::zero;
		vec2f_t					 uv_size	  = vec2f_t::zero;
		vec2u16_t				 texture_size = vec2u16_t::zero;
	};

	SFG_DEFINE_TYPE_ID(component_system_sprite_renderer_t);

	/// <summary>[Engine Internal] Runtime playback cursor owned by <see cref="animation_processor_t"/> for single-clip players.</summary>
	struct component_system_animation_player_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_animation_player";

		resource_handle_t animation		   = NULL_RESOURCE_HANDLE;
		sid_t			  mask			   = NULL_SID;
		f32				  sample_time	   = 0.0f;
		f32				  last_sample_time = -1.0f;
		u32				  mask_index	   = UINT32_MAX;
	};

	SFG_DEFINE_TYPE_ID(component_system_animation_player_t);

	/// <summary>[Engine Internal] Runtime animation library handle and distance-throttling state owned by <see cref="animation_processor_t"/>.</summary>
	struct component_system_animation_library_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_animation_library";

		resource_handle_t animation_library = NULL_RESOURCE_HANDLE;
		pool_handle32_t	  lib_alloc			= {};
		bool			  sample_this_frame = false;
	};

	SFG_DEFINE_TYPE_ID(component_system_animation_library_t);

	/// <summary>[Engine Internal] Resolved bone-socket attachment binding an entity to an animated skeleton joint.</summary>
	struct component_system_animation_slot_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_animation_slot";

		mat4x3_t		  skinning_to_slot = mat4x3_t::identity;
		resource_handle_t skeleton		   = NULL_RESOURCE_HANDLE;
		sid_t			  slot_name		   = NULL_SID;
		entity_id_t		  animated_entity  = NULL_ENTITY_ID;
		u32				  joint_index	   = UINT32_MAX;
	};

	SFG_DEFINE_TYPE_ID(component_system_animation_slot_t);

	/// <summary>[Engine Internal] Cached joint index resolutions for <see cref="component_bone_overrides_t"/> owned by <see cref="animation_processor_t"/>.</summary>
	struct component_system_bone_overrides_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_bone_overrides";

		resource_handle_t skeleton							 = NULL_RESOURCE_HANDLE;
		sid_t			  resolved_bones[MAX_BONE_OVERRIDES] = {};
		u32				  joint_indices[MAX_BONE_OVERRIDES]	 = {};
		u16				  resolved_count					 = 0;
	};

	SFG_DEFINE_TYPE_ID(component_system_bone_overrides_t);

	/// <summary>[Engine Internal] Playback state and auxiliary binding and snapshot storage owned by <see cref="world_sequence_controller_t"/>.</summary>
	struct component_system_sequence_player_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_sequence_player";

		resource_handle_t		 sequence		   = NULL_RESOURCE_HANDLE;
		chunk_handle32_t		 bindings		   = {};
		chunk_handle32_t		 snapshot		   = {};
		camera_override_handle_t camera_override   = {};
		f32						 current_time	   = 0.0f;
		f32						 previous_time	   = -1.0f;
		u32						 table_revision	   = 0;
		u32						 snapshot_count	   = 0;
		bool					 playing		   = false;
		bool					 started		   = false;
		bool					 bindings_dirty	   = true;
		bool					 snapshot_captured = false;
	};

	SFG_DEFINE_TYPE_ID(component_system_sequence_player_t);

	/// <summary>[Engine Internal] Live <see cref="audio_voice_handle_t"/> and playback sync state owned by <see cref="world_audio_controller_t"/>.</summary>
	struct component_system_audio_source_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_audio_source";

		audio_voice_handle_t voice				= {};
		resource_handle_t	 audio				= NULL_RESOURCE_HANDLE;
		audio_bus_e			 bus				= audio_bus_e::sfx;
		bool				 play_requested		= false;
		bool				 resume_after_pause = false;
	};

	SFG_DEFINE_TYPE_ID(component_system_audio_source_t);

	/// <summary>[Engine Internal] Live <see cref="ui::ui_context_t"/> and event queue owned by <see cref="world_canvas_controller_t"/> for a UI canvas entity.</summary>
	struct component_system_canvas_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_canvas";

		ui::ui_context_t*	   context		  = nullptr;
		world_canvas_events_t* events		  = nullptr;
		component_canvas_t	   config		  = {};
		resource_handle_t	   spawned_widget = NULL_RESOURCE_HANDLE;
		entity_id_t			   entity		  = NULL_ENTITY_ID;
		bool				   widget_spawned = false;
	};

	SFG_DEFINE_TYPE_ID(component_system_canvas_t);

	/// <summary>[Engine Internal] Live Jolt rigid body ID or virtual character controller state owned by <see cref="physics_world_t"/>.</summary>
	struct component_system_physics_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_physics";

		JPH::CharacterVirtual* character				 = nullptr;
		quat_t				   local_rotation			 = quat_t::identity;
		vec3f_t				   local_position			 = vec3f_t::zero;
		vec3f_t				   half_extent				 = {0.5f, 0.5f, 0.5f};
		vec3f_t				   last_ground_velocity		 = vec3f_t::zero;
		resource_handle_t	   physical_material		 = NULL_RESOURCE_HANDLE;
		resource_handle_t	   collision_mesh			 = NULL_RESOURCE_HANDLE;
		f32					   mass						 = 1.0f;
		f32					   gravity_factor			 = 1.0f;
		f32					   linear_damping			 = 0.05f;
		f32					   angular_damping			 = 0.05f;
		f32					   radius					 = 0.5f;
		f32					   half_height				 = 0.5f;
		u32					   body_id					 = UINT32_MAX;
		entity_id_t			   single_sub_entity		 = NULL_ENTITY_ID;
		u8					   shape					 = 0;
		u8					   motion_type				 = 0;
		u8					   collision_layer			 = 0;
		bool				   is_sensor				 = false;
		bool				   motion_quality_continuous = false;
		bool				   allow_sleep				 = true;
	};

	SFG_DEFINE_TYPE_ID(component_system_physics_t);

	/// <summary>[Engine Internal] Active Jolt constraint slots attached to an entity, owned by <see cref="physics_world_t"/>.</summary>
	struct component_system_constraints_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_constraints";

		system_constraint_slot_t slots[static_cast<u32>(system_constraint_type_e::count)] = {};
		u16						 active_mask											  = 0;
	};

	SFG_DEFINE_TYPE_ID(component_system_constraints_t);

	/// <summary>[Engine Internal] Countdown timer state tracking pending entity auto-destruction from <see cref="component_destroyer_t"/>.</summary>
	struct component_system_destroyer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_system_destroyer";

		f32 timer	 = 0.0f;
		f32 end_time = 0.0f;
	};

	SFG_DEFINE_TYPE_ID(component_system_destroyer_t);

	/// <summary>[Engine Internal] Static reflection registrar for system runtime components.</summary>
	struct system_component_reflection_t
	{
		system_component_reflection_t();
	};

}
