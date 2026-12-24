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

#include "core/math/mat4x3.hpp"
#include "core/math/vec2f.hpp"
#include "core/data/span.hpp"
#include "core/data/vector.hpp"
#include "core/memory/dynamic_gen_pool.hpp"
#include "core/memory/pool_handle.hpp"
#include "core/memory/chunk_allocator.hpp"
#include "core/common/size_definitions.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/resource_reload_listener.hpp"
#include "core/runtime/animation/common_animation.hpp"

namespace sfg
{
	class world_t;
	struct skeleton_runtime_t;
	struct animation_runtime_t;
	struct component_bone_overrides_t;
	struct component_system_skinned_mesh_renderer_t;
	struct component_system_animation_slot_t;
	struct component_system_bone_overrides_t;

	/// <summary>[Engine Internal] Type tag distinguishing <see cref="animator_state_handle_t"/> from other pool handles.</summary>
	struct animator_state_tag_t
	{
	};

	/// <summary>[Engine Internal] Type tag distinguishing <see cref="animator_library_handle_t"/> from other pool handles.</summary>
	struct animator_library_tag_t
	{
	};

	/// <summary>Opaque generational handle referencing a runtime animation state inside <see cref="animation_processor_t"/>.</summary>
	typedef pool_handle_t<u32, animator_state_tag_t> animator_state_handle_t;

	/// <summary>Opaque generational handle referencing a runtime animation library instance inside <see cref="animation_processor_t"/>.</summary>
	typedef pool_handle_t<u32, animator_library_tag_t> animator_library_handle_t;

	/// <summary>[Engine Internal] Runtime playback state for a single clip entry inside an <see cref="animator_state_t"/>.</summary>
	struct animator_clip_t
	{
		resource_handle_t clip_handle	 = NULL_RESOURCE_HANDLE;
		vec2f_t			  blend_position = vec2f_t::zero;
		f32				  speed			 = 1.0f;
		f32				  start_time	 = 0.0f;
		u32				  last_sample	 = UINT32_MAX;
	};

	/// <summary>[Engine Internal] Active cross-fade transition state between animation states on a layer.</summary>
	struct animator_state_switch_t
	{
		animator_state_handle_t target_state = {};
		f32						duration	 = 0.0f;
		f32						current_time = 0.0f;
		bool					active		 = false;
	};

	/// <summary>[Engine Internal] Runtime state node holding blend-space clips, Delaunay triangulation handle, and current normalized phase.</summary>
	struct animator_state_t
	{
		animator_clip_t				   clips[MAX_ANIMATION_LIBRARY_STATE_CLIPS];
		chunk_handle32_t			   delaunay_triangles	= {};
		vec2f_t						   blend_position_value = vec2f_t::zero;
		sid_t						   name_hash			= NULL_SID;
		u32							   triangle_count		= 0;
		u32							   layer_index			= 0;
		u32							   clip_count			= 0;
		f32							   speed				= 0.0f;
		f32							   current_phase		= 0.0f;
		animation_library_blend_type_e blend_type			= animation_library_blend_type_e::no_blend;
		bool						   loop					= false;
	};

	/// <summary>[Engine Internal] Runtime animation layer holding its bone mask, active state, transition switch, and blend weight.</summary>
	struct animator_layer_t
	{
		animator_state_switch_t current_switch = {};
		sid_t					name_hash	   = NULL_SID;
		skeleton_mask_t			mask		   = {};
		chunk_handle32_t		state_handles  = {};
		animator_state_handle_t active_state   = {};
		u32						state_count	   = 0;
		f32						weight		   = 0.0f;
	};

	/// <summary>[Engine Internal] Runtime animation library instance bound to a skeleton and up to <see cref="MAX_ANIMATION_LIBRARY_LAYERS"/> blend layers.</summary>
	struct animator_library_t
	{
		resource_handle_t skeleton_handle					   = NULL_RESOURCE_HANDLE;
		animator_layer_t  layers[MAX_ANIMATION_LIBRARY_LAYERS] = {};
		u32				  layer_count						   = 0;
	};

	/// <summary>[Engine Internal] Single active animation clip sample passed to <see cref="animation_processor_t::set_pose_override"/>.</summary>
	struct animation_clip_input_t
	{
		resource_handle_t animation	  = NULL_RESOURCE_HANDLE;
		f32				  sample_time = 0.0f;
		f32				  weight	  = 1.0f;
		bool			  in_place	  = false;
	};

	/// <summary>
	/// Evaluates skeletal animation players, layered blend-space state machines, skinning matrices, notify events, and bone-slot attachments for a <see cref="world_t"/>.
	/// </summary>
	class SFG_API animation_processor_t final
	{
	public:
		animation_processor_t()												 = default;
		~animation_processor_t()											 = default;
		animation_processor_t(const animation_processor_t& other)			 = delete;
		animation_processor_t& operator=(const animation_processor_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Binds this processor to <paramref name="world"/>, registers resource reload listening, and initializes bone/aux chunk allocators.</summary>
		void init(world_t& world, size_t animation_processor_page_size);

		/// <summary>[Engine Internal] Releases all pools, chunk allocators, and reload listener registrations.</summary>
		void uninit();

		/// <summary>[Engine Internal] Resets all allocated runtime libraries, states, and bone pose buffers without tearing down allocators.</summary>
		void clear();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Advances animation library state machines and single-clip players by <paramref name="dt"/> seconds and dispatches animation events.</summary>
		void tick(f32 dt);

		/// <summary>[Engine Internal] Computes final GPU skinning matrices for all skinned mesh renderers (integrating active ragdolls when present).</summary>
		void calculate_skinning_matrices(f32 dt);

		/// <summary>[Engine Internal] Applies pending gameplay bone overrides to skinned mesh renderers and restores clean poses when overrides are cleared.</summary>
		void apply_bone_overrides();

		/// <summary>Resets the skinned mesh renderer on <paramref name="entity"/> back to its skeleton's bind pose.</summary>
		void reset_skinning_pose(entity_id_t entity);

		/// <summary>[Engine Internal] Evaluates up to two overlapping animation clips onto <paramref name="entity"/>'s skinned mesh renderer, blending smoothly by <paramref name="total_weight"/>.</summary>
		bool set_pose_override(entity_id_t entity, entity_id_t owner, const animation_clip_input_t* clips, u32 clip_count, f32 total_weight);

		/// <summary>[Engine Internal] Releases any pose override on <paramref name="entity"/>, marking its animator dirty or resetting to bind pose if none is attached.</summary>
		void clear_pose_override(entity_id_t entity, entity_id_t owner);

		/// <summary>[Engine Internal] Skins pending clip overrides for immediate scrub evaluation.</summary>
		void flush_pose_overrides();

		/// <summary>[Engine Internal] Detaches any slot attachments and frees animation allocations associated with <paramref name="id"/>.</summary>
		void destroy_entity(entity_id_t id);

		/// <summary>
		/// Searches <paramref name="skeleton_handle"/> for a joint whose name hash matches <paramref name="joint_name_hash"/>.
		/// Returns <see cref="SKELETON_JOINT_NO_PARENT"/> (<c>UINT32_MAX</c>) if the skeleton is not loaded or no joint matches.
		/// </summary>
		u32 find_joint_index(resource_handle_t skeleton_handle, sid_t joint_name_hash) const;

		/// <summary>
		/// Searches the skeleton bound to <paramref name="entity"/> for a joint whose name hash matches <paramref name="joint_name_hash"/>.
		/// Works even before the first animation tick (for example inside <c>begin_play</c>). Returns <c>UINT32_MAX</c> if not found.
		/// </summary>
		u32 find_joint_index(entity_id_t entity, sid_t joint_name_hash) const;

		/// <summary>
		/// Writes the entity/model-space transform of <paramref name="joint_index"/> on <paramref name="entity"/> into <paramref name="out_transform"/>.
		/// Use <see cref="bone_pose_source_e::animated"/> inside <c>tick_post_animation</c> to read the pre-override pose without feedback loops.
		/// </summary>
		bool get_bone_transform_model(entity_id_t entity, u32 joint_index, mat4x3_t& out_transform, bone_pose_source_e source = bone_pose_source_e::final) const;

		/// <summary>
		/// Writes the world-space transform matrix of <paramref name="joint_index"/> on <paramref name="entity"/> into <paramref name="out_transform"/>.
		/// Use <see cref="bone_pose_source_e::animated"/> inside <c>tick_post_animation</c> to read the pre-override pose without feedback loops.
		/// </summary>
		bool get_bone_transform_abs(entity_id_t entity, u32 joint_index, mat4x3_t& out_transform, bone_pose_source_e source = bone_pose_source_e::final) const;

		/// <summary>
		/// Decomposes the world-space transform of <paramref name="joint_index"/> on <paramref name="entity"/> into <paramref name="out_pos"/>, <paramref name="out_rot"/>, and <paramref name="out_scale"/>.
		/// </summary>
		bool get_bone_transform_abs(entity_id_t entity, u32 joint_index, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, bone_pose_source_e source = bone_pose_source_e::final) const;

		/// <summary>
		/// Immediately evaluates <see cref="component_bone_overrides_t"/> for <paramref name="entity"/> into its skinning buffer.
		/// Useful inside <c>tick_post_animation</c> when chaining dependent overrides (for example overriding a spine bone before reading the updated head transform).
		/// </summary>
		void evaluate_bone_overrides(entity_id_t entity);

		/// <summary>
		/// Attaches <paramref name="attached_entity"/> to the named skeleton socket/slot <paramref name="slot_name"/> on <paramref name="animated_entity"/>.
		/// Returns false if <paramref name="animated_entity"/> has no animation library/player or the slot cannot be resolved.
		/// </summary>
		bool attach_entity_to_slot(entity_id_t animated_entity, sid_t slot_name, entity_id_t attached_entity);

		/// <summary>Detaches <paramref name="attached_entity"/> from any skeleton slot it is currently following.</summary>
		void detach_entity_from_slot(entity_id_t attached_entity);

		/// <summary>[Engine Internal] Updates world transforms of all slot-attached entities from their parent animated skeletons.</summary>
		void sync_slot_attachments();

		/// <summary>Transitions <paramref name="layer_index"/> of <paramref name="library"/> to <paramref name="state"/> over <paramref name="transition_duration"/> seconds (0 switches immediately).</summary>
		void switch_layer_state(animator_library_handle_t library, u32 layer_index, animator_state_handle_t state, f32 transition_duration);

		/// <summary>Searches <paramref name="library"/> for a state matching <paramref name="name_hash"/> (restricted to <paramref name="layer"/> if not <c>UINT32_MAX</c>). Returns null handle if not found.</summary>
		animator_state_handle_t find_state_handle(animator_library_handle_t library, sid_t name_hash, u32 layer = UINT32_MAX);

		/// <summary>Sets the blend weight of <paramref name="layer_index"/> in <paramref name="library"/> (typically [0, 1]). Returns false if <paramref name="layer_index"/> is out of bounds.</summary>
		bool set_layer_weight(animator_library_handle_t library, u32 layer_index, f32 weight);

		/// <summary>Sets the 1D (X) or 2D (X, Y) blend-space parameter value evaluated by <paramref name="state"/>.</summary>
		inline void set_state_blend_value(animator_state_handle_t state, const vec2f_t& value)
		{
			_states.get(state).blend_position_value = value;
		}

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the state handle at <paramref name="state_index"/> on <paramref name="layer_index"/> of <paramref name="library"/>. Asserts valid indices.</summary>
		inline animator_state_handle_t get_state_handle(animator_library_handle_t library, u32 layer_index, u32 state_index) const
		{
			const animator_library_t& animation = _libraries.get(library);

			SFG_ASSERT(layer_index < animation.layer_count);

			const animator_layer_t& layer = animation.layers[layer_index];

			SFG_ASSERT(state_index < layer.state_count);

			return _aux.get<animator_state_handle_t>(layer.state_handles)[state_index];
		}

		/// <summary>Returns a read-only view of the computed skinning matrices stored in bone chunk <paramref name="handle"/>.</summary>
		inline span_t<const mat4x3_t> get_skinning_matrices(chunk_handle32_t handle) const
		{
			return {
				.data = _bone_aux.get<mat4x3_t>(handle),
				.size = handle.size / sizeof(mat4x3_t),
			};
		}

	private:
		struct event_interval_t
		{
			u32	 previous_sample  = 0;
			u32	 sample			  = 0;
			u32	 start_sample	  = 0;
			u32	 end_sample		  = 0;
			i32	 loop_count		  = 0;
			bool include_previous = false;
			bool reverse		  = false;
		};

		struct process_state_params_t
		{
			animator_state_t&	   state;
			decomposed_bone_t*	   decomposed;
			decomposed_bone_t*	   scratch;
			const skeleton_mask_t& mask;
			skeleton_mask_t&	   out_position_mask;
			skeleton_mask_t&	   out_rotation_mask;
			skeleton_mask_t&	   out_scale_mask;
			u32					   joint_count;
			f32					   dt;
			entity_id_t			   entity;
			bool				   sample_animation;
		};

		struct blend_decomposed_params_t
		{
			decomposed_bone_t*		 store;
			const decomposed_bone_t* target;
			const skeleton_mask_t&	 target_position_writes;
			const skeleton_mask_t&	 target_rotation_writes;
			const skeleton_mask_t&	 target_scale_writes;
			u32						 joint_count;
			f32						 blend;
		};

		void			  alloc_for_entity(entity_id_t id);
		void			  dealloc_entity(entity_id_t id);
		resource_handle_t resolve_entity_skeleton(entity_id_t entity) const;
		static bool		  resolve_slot_attachment(component_system_animation_slot_t& attachment, resource_handle_t skeleton_handle, const skeleton_runtime_t& skeleton);
		static void		  on_resource_reload(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data);
		void			  dealloc_for_entity(entity_id_t id);
		void			  alloc_for_skinned_renderer(entity_id_t id);
		void			  dealloc_for_skinned_renderer(entity_id_t id);
		void			  restore_entity_unoverridden_pose(entity_id_t entity, component_system_skinned_mesh_renderer_t& renderer);
		void			  evaluate_entity_bone_overrides(
			entity_id_t entity, const component_bone_overrides_t& comp_overrides, component_system_bone_overrides_t& sys_overrides, component_system_skinned_mesh_renderer_t& renderer, mat4x3_t* propagated_model, mat4x3_t* final_model);
		void reset_skinned_renderer_pose(component_system_skinned_mesh_renderer_t& renderer, const skeleton_runtime_t& skeleton);
		void tick_players(f32 dt);
		void alloc_for_player(entity_id_t id);
		void dealloc_for_player(entity_id_t id);
		void process_state(const process_state_params_t& params);
		void dispatch_animation_events(entity_id_t entity, const animation_runtime_t& animation, const event_interval_t& interval);
		void reset_state(animator_state_t& state);
		u32	 get_count_for_lib_alloc(u32 skeleton_joint_count);
		void blend_decomposed(const blend_decomposed_params_t& params);

		void skin_pose(component_system_skinned_mesh_renderer_t& renderer, const skeleton_runtime_t& skeleton, const decomposed_bone_t* decomposed, bool in_place);

	private:
		vector_t<entity_id_t>												_pending_poses	   = {};
		world_t*															_world			   = nullptr;
		chunk_allocator_t													_aux			   = {};
		chunk_allocator_t													_bone_aux		   = {};
		chunk_allocator_t													_decomposition_aux = {};
		dynamic_gen_pool_t<animator_state_t, u32, animator_state_tag_t>		_states;
		dynamic_gen_pool_t<animator_library_t, u32, animator_library_tag_t> _libraries;
		resource_reload_listener_handle_t									_resource_reload_listener = {};
		u32																	_frame_counter			  = 0;
	};
}
