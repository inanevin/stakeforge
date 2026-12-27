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

#include "post_process_settings.hpp"

#include "core/common/sfg_exports.hpp"

#include "core/common/type_id.hpp"
#include "core/audio/audio_engine.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/math/color.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/animation/common_animation.hpp"
#include "core/runtime/physics/physics_types.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "world_canvas_types.hpp"
#include "world_gi_settings.hpp"
#include "environment_debug_view.hpp"
#include "directional_shadow_settings.hpp"

namespace sfg
{
	/// <summary>Maximum number of submesh material override slots on a mesh or skinned mesh renderer.</summary>
#define SFG_MESH_RENDERER_MAX_MATERIALS 128

	/// <summary>Maximum number of actor slot bindings stored on a <see cref="component_sequence_player_t"/>.</summary>
#define SFG_SEQUENCE_PLAYER_MAX_BINDINGS 64

	/// <summary>Intrusive scene-graph hierarchy links (parent, first child, and sibling list) maintained by <see cref="world_t::attach_to"/> and <see cref="world_t::detach"/>.</summary>
	struct component_hierarchy_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_hierarchy";

		entity_id_t first_child	 = NULL_ENTITY_ID;
		entity_id_t parent		 = NULL_ENTITY_ID;
		entity_id_t next_sibling = NULL_ENTITY_ID;
		entity_id_t prev_sibling = NULL_ENTITY_ID;
	};

	SFG_DEFINE_TYPE_ID(component_hierarchy_t);

	/// <summary>Persistent 64-bit unique identifier for an entity, preserved across save/load and prefab instantiation.</summary>
	struct component_guid_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_guid";

		entity_guid_t guid = NULL_ENTITY_GUID;
	};

	SFG_DEFINE_TYPE_ID(component_guid_t);

	/// <summary>Entity's local-space translation, rotation, and scale relative to its parent (or world space if root).</summary>
	struct component_transform_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_transform";

		vec3f_t pos	  = vec3f_t::zero;
		quat_t	rot	  = {};
		vec3f_t scale = vec3f_t::one;
	};

	SFG_DEFINE_TYPE_ID(component_transform_t);

	/// <summary>Null-terminated display name (up to 63 characters) attached to an entity.</summary>
	struct SFG_API component_name_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_name";

		char text[64] = {};
	};

	SFG_DEFINE_TYPE_ID(component_name_t);

	/// <summary>Renders a static mesh resource with per-submesh material overrides, shadow casting, and optional dynamic GI participation.</summary>
	struct component_mesh_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_mesh_renderer";

		inplace_vector_t<resource_handle_t, SFG_MESH_RENDERER_MAX_MATERIALS> materials	  = {};
		resource_handle_t													 mesh		  = NULL_RESOURCE_HANDLE;
		bool																 cast_shadows = true;
		bool																 dynamic_gi	  = false;
	};

	SFG_DEFINE_TYPE_ID(component_mesh_renderer_t);

	/// <summary>Renders a 2D textured quad/sprite in world space using a texture, material, and normalized UV subrect.</summary>
	struct component_sprite_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_sprite_renderer";

		resource_handle_t texture		   = NULL_RESOURCE_HANDLE;
		resource_handle_t material		   = NULL_RESOURCE_HANDLE;
		vec4f_t			  uv_rect		   = {0.0f, 0.0f, 1.0f, 1.0f};
		bool			  is_linear_sample = false;
		bool			  cast_shadows	   = true;
	};

	SFG_DEFINE_TYPE_ID(component_sprite_renderer_t);

	/// <summary>Projects a deferred box decal onto scene geometry within <see cref="half_extents"/>, faded by surface angle and sorted by <see cref="sort_order"/>.</summary>
	struct component_decal_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_decal_renderer";

		resource_handle_t texture			 = DEFAULT_DECAL_TEXTURE_ASSET_GUID;
		resource_handle_t material			 = DEFAULT_DECAL_MATERIAL_ASSET_GUID;
		color_t			  tint				 = color_t::white;
		vec4f_t			  uv_rect			 = {0.0f, 0.0f, 1.0f, 1.0f};
		vec3f_t			  half_extents		 = {0.5f, 0.5f, 0.1f};
		f32				  opacity			 = 1.0f;
		f32				  angle_fade_degrees = 60.0f;
		i32				  sort_order		 = 0;
	};

	SFG_DEFINE_TYPE_ID(component_decal_renderer_t);

	/// <summary>Renders a camera-facing ribbon polyline of up to <see cref="MAX_POINTS"/> control points with tapered width and color gradient.</summary>
	struct component_line_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME	= "component_line_renderer";
		static inline constexpr u32			MAX_POINTS	= 16;
		static inline constexpr f32			MITER_LIMIT = 2.0f;

		inplace_vector_t<vec3f_t, MAX_POINTS> positions		 = {vec3f_t::zero, vec3f_t{0.0f, 1.0f, 0.0f}};
		resource_handle_t					  material		 = DEFAULT_LINE_MATERIAL_ASSET_GUID;
		color_t								  start_color	 = color_t::white;
		color_t								  end_color		 = color_t::white;
		f32									  start_width	 = 0.1f;
		f32									  end_width		 = 0.1f;
		f32									  texture_tiling = 1.0f;
		bool								  world_space	 = false;
		bool								  closed		 = false;
	};

	SFG_DEFINE_TYPE_ID(component_line_renderer_t);

	/// <summary>Emitter volume shape used to sample initial particle spawn positions.</summary>
	enum class particle_spawn_shape_e : u8
	{
		point,
		box,
		sphere,
		cone,
	};

	SFG_DEFINE_TYPE_ID(particle_spawn_shape_e);

	/// <summary>Samples launch velocity independently of the volume used for spawn positions.</summary>
	enum class particle_velocity_mode_e : u8
	{
		xyz,
		directional,
	};

	SFG_DEFINE_TYPE_ID(particle_velocity_mode_e);

	/// <summary>Chooses the authored seed or a new seed for each emitter instance. Replaying an instance preserves its seed.</summary>
	enum class particle_seed_mode_e : u8
	{
		fixed,
		random_per_instance,
	};

	SFG_DEFINE_TYPE_ID(particle_seed_mode_e);

	/// <summary>Coordinate space in which spawned particles simulate after emission.</summary>
	enum class particle_simulation_space_e : u8
	{
		local,
		world,
	};

	SFG_DEFINE_TYPE_ID(particle_simulation_space_e);

	/// <summary>Billboard orientation rule for rendered particle quads.</summary>
	enum class particle_alignment_e : u8
	{
		camera,
		velocity,
		vertical,
		horizontal,
	};

	SFG_DEFINE_TYPE_ID(particle_alignment_e);

	/// <summary>Emission repetition policy for a <see cref="component_particle_emitter_t"/>.</summary>
	enum class particle_loop_mode_e : u8
	{
		once,
		loop,
		loop_count,
	};

	SFG_DEFINE_TYPE_ID(particle_loop_mode_e);

	/// <summary>CPU-simulated billboard particle emitter with spawn shape, velocity/drag/gravity, bursts, and curve-driven over-lifetime modulation.</summary>
	struct component_particle_emitter_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_particle_emitter";

		resource_handle_t texture					 = DEFAULT_SPRITE_CIRCLE_ASSET_GUID;
		resource_handle_t material					 = DEFAULT_PARTICLE_MATERIAL_ASSET_GUID;
		resource_handle_t acceleration_over_lifetime = NULL_RESOURCE_HANDLE;
		resource_handle_t color_over_lifetime		 = NULL_RESOURCE_HANDLE;
		resource_handle_t size_over_lifetime		 = NULL_RESOURCE_HANDLE;
		resource_handle_t opacity_over_lifetime		 = NULL_RESOURCE_HANDLE;
		vec4f_t			  uv_rect					 = {0.0f, 0.0f, 1.0f, 1.0f};
		vec3f_t			  velocity_min				 = {0.0f, 1.0f, 0.0f};
		vec3f_t			  velocity_max				 = {0.0f, 2.0f, 0.0f};
		vec3f_t			  velocity_direction		 = vec3f_t::up;
		vec3f_t			  acceleration_amplitude	 = vec3f_t::one;
		vec3f_t			  box_half_extents			 = {0.5f, 0.5f, 0.5f};
		color_t			  start_color_min			 = color_t::white;
		color_t			  start_color_max			 = color_t::white;
		color_t			  color_amplitude			 = color_t::white;

		/// <summary>Maximum deviation from the local launch direction in degrees. 180 covers the full sphere.</summary>
		f32 velocity_cone_angle_degrees = 30.0f;

		f32							speed_min			 = 1.0f;
		f32							speed_max			 = 2.0f;
		f32							lifetime_min		 = 1.0f;
		f32							lifetime_max		 = 2.0f;
		f32							start_size_min		 = 0.1f;
		f32							start_size_max		 = 0.2f;
		f32							size_amplitude		 = 1.0f;
		f32							velocity_stretch	 = 0.0f;
		f32							opacity_amplitude	 = 1.0f;
		f32							start_rotation_min	 = 0.0f;
		f32							start_rotation_max	 = 0.0f;
		f32							angular_velocity_min = 0.0f;
		f32							angular_velocity_max = 0.0f;
		f32							emission_rate		 = 20.0f;
		f32							duration			 = 5.0f;
		f32							start_delay			 = 0.0f;
		f32							shape_radius		 = 0.5f;
		f32							cone_length			 = 1.0f;
		f32							cone_angle_degrees	 = 25.0f;
		f32							gravity_multiplier	 = 0.0f;
		f32							drag				 = 0.0f;
		u32							max_particles		 = 1024;
		u32							burst_count			 = 0;
		u32							random_seed			 = 1;
		u32							loop_count			 = 1;
		particle_spawn_shape_e		shape				 = particle_spawn_shape_e::point;
		particle_velocity_mode_e	velocity_mode		 = particle_velocity_mode_e::xyz;
		particle_seed_mode_e		seed_mode			 = particle_seed_mode_e::fixed;
		particle_simulation_space_e simulation_space	 = particle_simulation_space_e::world;
		particle_alignment_e		alignment			 = particle_alignment_e::camera;
		particle_loop_mode_e		loop_mode			 = particle_loop_mode_e::loop;
		bool						play_on_create		 = true;
		bool						prewarm				 = false;
		bool						is_linear_sample	 = true;
	};

	SFG_DEFINE_TYPE_ID(component_particle_emitter_t);

	/// <summary>Owns a skeleton instance shared by skinned meshes on this entity and its descendants.</summary>
	struct component_skeleton_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_skeleton";

		resource_handle_t skeleton = NULL_RESOURCE_HANDLE;
	};

	SFG_DEFINE_TYPE_ID(component_skeleton_t);

	/// <summary>Renders a skinned mesh using the nearest skeleton on this entity or its ancestors.</summary>
	struct component_skinned_mesh_renderer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_skinned_mesh_renderer";

		inplace_vector_t<resource_handle_t, SFG_MESH_RENDERER_MAX_MATERIALS> materials	  = {};
		resource_handle_t													 mesh		  = NULL_RESOURCE_HANDLE;
		bool																 cast_shadows = true;
	};

	SFG_DEFINE_TYPE_ID(component_skinned_mesh_renderer_t);

	/// <summary>Tag marking an entity's renderable geometry as a first-person view model drawn in a dedicated foreground pass so it cannot be occluded by world geometry.</summary>
	struct component_view_model_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_view_model";
	};

	SFG_DEFINE_TYPE_ID(component_view_model_t);

	/// <summary>Attaches a physics ragdoll definition and collision layer to a skeleton owner.</summary>
	struct component_ragdoll_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_ragdoll";

		resource_handle_t ragdoll		  = NULL_RESOURCE_HANDLE;
		u8				  collision_layer = 0;
	};

	SFG_DEFINE_TYPE_ID(component_ragdoll_t);

	/// <summary>Single-clip skeletal animation player supporting looping, speed scaling, bone masking, and normalized scrubbing.</summary>
	struct component_animation_player_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_animation_player";

		resource_handle_t animation		   = NULL_RESOURCE_HANDLE;
		sid_t			  mask			   = NULL_SID;
		f32				  scrub_ratio	   = 0.0f;
		f32				  speed_multiplier = 1.0f;
		bool			  is_looping	   = false;
		bool			  is_scrub		   = false;
		bool			  in_place		   = false;
	};

	SFG_DEFINE_TYPE_ID(component_animation_player_t);

	/// <summary>Layered state-machine and 1D/2D blend-space skeletal animator driven by an animation library asset, with distance throttling and frustum culling.</summary>
	struct component_animation_library_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_animation_library";

		resource_handle_t animation_library		   = NULL_RESOURCE_HANDLE;
		f32				  throttle_begin_distance  = 20.0f;
		f32				  throttle_full_distance   = 100.0f;
		f32				  cull_angle_limit		   = 100.0f;
		u32				  tick_blanks			   = 1;
		u32				  max_throttle_tick_blanks = 30;
		bool			  use_throttle			   = false;
		bool			  use_cull				   = false;
		bool			  in_place				   = false;
	};

	SFG_DEFINE_TYPE_ID(component_animation_library_t);

	SFG_DEFINE_TYPE_ID(bone_override_space_e);

	/// <summary>Single skeleton joint override entry within <see cref="component_bone_overrides_t"/>.</summary>
	struct bone_override_entry_t
	{
		quat_t	rotation = quat_t::identity;
		vec3f_t position = vec3f_t::zero;
		vec3f_t scale	 = vec3f_t::one;

		/// <summary>Name hash (<c>sid_t</c>) of the target skeleton joint, or <see cref="NULL_SID"/> when unassigned.</summary>
		sid_t bone = NULL_SID;

		/// <summary>Blend factor in <c>[0, 1]</c> interpolating from the animated pose (0) to the overridden transform (1).</summary>
		f32 weight = 1.0f;

		bone_override_space_e space				= bone_override_space_e::world;
		bool				  override_position = false;
		bool				  override_rotation = false;
		bool				  override_scale	= false;

		/// <summary>When true, descendant joints inherit this bone's overridden transform; when false, descendants follow the un-overridden animated parent.</summary>
		bool propagate_children = true;
	};

	SFG_DEFINE_TYPE_ID(bone_override_entry_t);

	/// <summary>Applies per-joint absolute transform overrides in model or world space on top of the skeleton owner's animated or bind pose.</summary>
	struct component_bone_overrides_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_bone_overrides";

		inplace_vector_t<bone_override_entry_t, MAX_BONE_OVERRIDES> overrides = {};
	};

	SFG_DEFINE_TYPE_ID(component_bone_overrides_t);

	/// <summary>Binds a named sequence actor slot (<see cref="slot_id"/>) to a target entity in the world via persistent <see cref="entity_guid_t"/>.</summary>
	struct sequence_slot_binding_t
	{
		sid_t		  slot_id		= NULL_SID;
		entity_guid_t target_entity = NULL_ENTITY_GUID;

		bool operator==(const sequence_slot_binding_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(sequence_slot_binding_t);

	/// <summary>Plays a <see cref="resource_type_e::sequence"/> asset driving transforms, reflected component properties, entity enabled state, audio/particle triggers, camera cuts, and custom game events.</summary>
	struct component_sequence_player_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_sequence_player";

		/// <summary>Assigns or clears a slot. Returns false when adding a binding would exceed capacity.</summary>
		SFG_API bool bind(sid_t slot, entity_guid_t target);

		/// <summary>Returns the target GUID or NULL_ENTITY_GUID for an unbound slot.</summary>
		SFG_API entity_guid_t get_binding(sid_t slot) const;

		inplace_vector_t<sequence_slot_binding_t, SFG_SEQUENCE_PLAYER_MAX_BINDINGS> bindings = {};
		resource_handle_t															sequence = NULL_RESOURCE_HANDLE;
		f32																			speed	 = 1.0f;

		/// <summary>Higher values take precedence over other registered camera requests.</summary>
		i16 camera_priority = 0;

		bool play_on_start	 = false;
		bool loop			 = false;
		bool restore_on_stop = false;
	};

	SFG_DEFINE_TYPE_ID(component_sequence_player_t);

	/// <summary>Audio emitter playing an audio resource on a mixer bus with optional 3D spatialization, attenuation, and Doppler shift.</summary>
	struct component_audio_source_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_audio_source";

		resource_handle_t	audio		   = NULL_RESOURCE_HANDLE;
		f32					volume		   = 1.0f;
		f32					pitch		   = 1.0f;
		f32					min_distance   = 1.0f;
		f32					max_distance   = 100.0f;
		f32					rolloff		   = 1.0f;
		f32					doppler_factor = 1.0f;
		audio_attenuation_e attenuation	   = audio_attenuation_e::inverse;
		audio_bus_e			bus			   = audio_bus_e::sfx;
		bool				play_on_start  = true;
		bool				looping		   = false;
		bool				spatialized	   = true;
	};

	SFG_DEFINE_TYPE_ID(component_audio_source_t);

	/// <summary>Marks an entity as the 3D audio listener; the highest-<see cref="priority"/> active listener is used by <see cref="world_audio_controller_t"/>.</summary>
	struct component_audio_listener_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_audio_listener";

		i8 priority = 0;
	};

	SFG_DEFINE_TYPE_ID(component_audio_listener_t);

	/// <summary>Perspective camera. The highest priority number wins automatic camera selection.</summary>
	struct component_camera_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_camera";

		f32 fov_degrees = 60.0f;
		f32 near_plane	= 0.1f;
		f32 far_plane	= 1000.0f;
		i8	priority	= 0;

		/// <summary>Set to false for cameras used only through explicit cuts or blends.</summary>
		bool automatic = true;
	};

	SFG_DEFINE_TYPE_ID(component_camera_t);

	/// <summary>Light source geometry and attenuation kind.</summary>
	enum class light_type_e : u8
	{
		directional,
		point,
		spot,
		area,
	};

	SFG_DEFINE_TYPE_ID(light_type_e);

	SFG_DEFINE_TYPE_ID(shadow_filter_e);
	SFG_DEFINE_TYPE_ID(directional_shadow_settings_t);

	/// <summary>Realtime directional, point, spot, or rectangular area light source with optional shadows and projection cookie.</summary>
	struct component_light_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_light";

		resource_handle_t			  cookie_texture		  = NULL_RESOURCE_HANDLE;
		color_t						  color					  = color_t::white;
		vec2f_t						  area_size				  = {1.0f, 1.0f};
		directional_shadow_settings_t directional_shadows	  = {};
		f32							  intensity				  = 1.0f;
		f32							  range					  = 10.0f;
		f32							  inner_cone_degrees	  = 30.0f;
		f32							  outer_cone_degrees	  = 45.0f;
		f32							  area_shadow_fov_degrees = 150.0f;
		f32							  shadow_near_plane		  = 0.1f;
		f32							  shadow_bias			  = 0.001f;
		f32							  shadow_normal_bias	  = 0.01f;
		u16							  shadow_resolution		  = 1024;
		light_type_e				  type					  = light_type_e::point;
		bool						  cast_shadows			  = false;
		bool						  two_sided				  = false;
	};

	SFG_DEFINE_TYPE_ID(component_light_t);

	/// <summary>Screen-space ambient occlusion (GTAO/SSAO) parameters within <see cref="component_post_process_t"/>.</summary>
	struct post_process_ssao_t
	{
		f32	 radius_world			  = 0.75f;
		f32	 bias					  = 0.1f;
		f32	 intensity				  = 1.0f;
		f32	 power					  = 2.0f;
		f32	 random_rotation_strength = 1.0f;
		f32	 blur_sharpness			  = 16.0f;
		f32	 small_scale			  = 1.0f;
		f32	 large_scale			  = 1.0f;
		u32	 direction_count		  = 8;
		u32	 step_count				  = 4;
		bool enabled				  = true;
	};

	SFG_DEFINE_TYPE_ID(post_process_ssao_t);

	/// <summary>HDR bloom strength and downsample/upsample filter radius parameters.</summary>
	struct post_process_bloom_t
	{
		f32	 strength	   = 0.025f;
		f32	 filter_radius = 0.005f;
		bool enabled	   = true;
	};

	SFG_DEFINE_TYPE_ID(post_process_bloom_t);

	/// <summary>Subpixel Morphological Anti-Aliasing (SMAA) edge-detection settings.</summary>
	struct post_process_smaa_t
	{
		f32	 threshold = 0.1f;
		bool enabled   = true;
	};

	SFG_DEFINE_TYPE_ID(post_process_smaa_t);

	/// <summary>Post-processing volume. The first enabled global volume wins, otherwise the first box containing the view position applies without blending.</summary>
	struct component_post_process_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_post_process";

		resource_handle_t lut_texture = NULL_RESOURCE_HANDLE;

		/// <summary>Local box half-size along each axis. Ignored for global volumes.</summary>
		vec3f_t extents = {5.0f, 5.0f, 5.0f};

		post_process_ssao_t			 ssao				  = {};
		post_process_smaa_t			 smaa				  = {};
		post_process_bloom_t		 bloom				  = {};
		post_process_auto_exposure_t auto_exposure		  = {};
		post_process_lpm_t			 lpm				  = {};
		f32							 lut_strength		  = 1.0f;
		f32							 exposure_ev		  = 0.0f;
		f32							 saturation			  = 1.0f;
		f32							 temperature		  = 0.0f;
		f32							 tint				  = 0.0f;
		f32							 reinhard_white_point = 6.0f;
		exposure_mode_e				 exposure_mode		  = exposure_mode_e::fixed;
		tonemap_mode_e				 tonemap_mode		  = tonemap_mode_e::reinhard;
		bool						 is_global			  = true;
	};

	SFG_DEFINE_TYPE_ID(component_post_process_t);
	SFG_DEFINE_TYPE_ID(world_gi_settings_t);
	SFG_DEFINE_TYPE_ID(environment_debug_view_e);

	/// <summary>World environment lighting component configuring the skybox material, ambient fallback color, and Brixelizer GI settings.</summary>
	struct component_environment_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_environment";

		resource_handle_t	skybox_material = NULL_RESOURCE_HANDLE;
		color_t				ambient_color	= color_t::black;
		world_gi_settings_t gi				= {};
		f32					intensity		= 1.0f;
	};

	SFG_DEFINE_TYPE_ID(component_environment_t);

	/// <summary>Distance/height attenuation model for atmospheric fog.</summary>
	enum class fog_type_e : u8
	{
		linear,
		exponential,
		exponential_squared,
		exponential_height,
	};

	SFG_DEFINE_TYPE_ID(fog_type_e);

	/// <summary>Global distance or height-based atmospheric fog parameters.</summary>
	struct component_fog_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_fog";

		color_t	   color		  = color_t::gray;
		f32		   intensity	  = 1.0f;
		f32		   density		  = 0.01f;
		f32		   start_distance = 0.0f;
		f32		   end_distance	  = 100.0f;
		f32		   height		  = 0.0f;
		f32		   height_falloff = 0.1f;
		f32		   max_opacity	  = 1.0f;
		fog_type_e type			  = fog_type_e::exponential;
	};

	SFG_DEFINE_TYPE_ID(component_fog_t);

	/// <summary>Target aspect ratio preset for screen letterboxing or pillarboxing on <see cref="component_screen_t"/>.</summary>
	enum class screen_letterbox_type_e : u8
	{
		aspect_2_39_1,
		aspect_2_35_1,
		aspect_21_9,
		aspect_1_85_1,
		aspect_16_9,
		aspect_4_3,
		custom,
	};

	SFG_DEFINE_TYPE_ID(screen_letterbox_type_e);

	/// <summary>Screen-space letterbox/pillarbox bars and fullscreen fade overlay rendered in the finalize pass.</summary>
	struct component_screen_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_screen";

		color_t					fade_color		  = color_t::black;
		color_t					letterbox_color	  = color_t::black;
		f32						fade_opacity	  = 0.0f;
		f32						letterbox_opacity = 0.0f;
		f32						letterbox_amount  = 1.0f;
		f32						letterbox_aspect  = 2.39f;
		screen_letterbox_type_e letterbox_type	  = screen_letterbox_type_e::aspect_2_39_1;
	};

	SFG_DEFINE_TYPE_ID(component_screen_t);

	/// <summary>Selects whether a reflection probe captures only the skybox or the full scene.</summary>
	enum class reflection_probe_capture_type_e : u8
	{
		skybox,
		scene,
	};

	SFG_DEFINE_TYPE_ID(reflection_probe_capture_type_e);

	/// <summary>Selects whether a reflection probe updates manually (on generation bump) or periodically at runtime.</summary>
	enum class reflection_probe_capture_mode_e : u8
	{
		manual,
		realtime,
	};

	SFG_DEFINE_TYPE_ID(reflection_probe_capture_mode_e);

	/// <summary>Local or global parallax-corrected cubemap reflection probe capturing indirect specular and diffuse IBL.</summary>
	struct component_reflection_probe_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_reflection_probe";

		vec3f_t							extents				   = {5.0f, 5.0f, 5.0f};
		f32								resolution			   = 256.0f;
		f32								diffuse_intensity	   = 1.0f;
		f32								specular_intensity	   = 1.0f;
		f32								max_distance		   = 0.0f;
		f32								near_plane			   = 0.1f;
		f32								far_plane			   = 1000.0f;
		u32								generation			   = 0;
		u32								realtime_tick_interval = 30;
		reflection_probe_capture_type_e capture_type		   = reflection_probe_capture_type_e::scene;
		reflection_probe_capture_mode_e capture_mode		   = reflection_probe_capture_mode_e::manual;
		bool							is_global			   = false;
	};

	SFG_DEFINE_TYPE_ID(component_reflection_probe_t);

	/// <summary>Links an entity to its source prefab asset and marks whether it is the root of a prefab instance.</summary>
	struct component_prefab_reference_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_prefab_reference";

		resource_handle_t prefab   = NULL_RESOURCE_HANDLE;
		entity_id_t		  root	   = NULL_ENTITY_ID;
		u32				  local_id = 0;
		bool			  is_root  = false;
	};

	SFG_DEFINE_TYPE_ID(component_prefab_reference_t);

	/// <summary>64-bit bitmask of project-defined gameplay tags assigned to an entity.</summary>
	struct component_entity_tags_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_entity_tags";

		u64 tags = 0;

		bool operator==(const component_entity_tags_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_entity_tags_t);

	/// <summary>Rigid body and collider definition synchronized into Jolt Physics (static, kinematic, dynamic, or sensor trigger).</summary>
	struct component_physical_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_physical";

		vec3f_t				  local_position			= vec3f_t::zero;
		quat_t				  local_rotation			= quat_t::identity;
		vec3f_t				  half_extent				= {0.5f, 0.5f, 0.5f};
		resource_handle_t	  physical_material			= NULL_RESOURCE_HANDLE;
		resource_handle_t	  collision_mesh			= NULL_RESOURCE_HANDLE;
		f32					  mass						= 1.0f;
		f32					  gravity_factor			= 1.0f;
		f32					  linear_damping			= 0.05f;
		f32					  angular_damping			= 0.05f;
		f32					  radius					= 0.5f;
		f32					  half_height				= 0.5f;
		physics_shape_type_e  shape						= physics_shape_type_e::box;
		physics_motion_type_e motion_type				= physics_motion_type_e::static_body;
		u8					  collision_layer			= 0;
		bool				  is_sensor					= false;
		bool				  motion_quality_continuous = false;
		bool				  allow_sleep				= true;

		bool operator==(const component_physical_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_physical_t);

	/// <summary>Child collider shape aggregated into a parent entity's compound rigid body when the parent uses <c>physics_shape_type_e::compound</c>.</summary>
	struct component_compound_shape_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_compound_shape";

		vec3f_t				 local_position = vec3f_t::zero;
		quat_t				 local_rotation = quat_t::identity;
		vec3f_t				 half_extent	= {0.5f, 0.5f, 0.5f};
		resource_handle_t	 collision_mesh = NULL_RESOURCE_HANDLE;
		f32					 radius			= 0.5f;
		f32					 half_height	= 0.5f;
		physics_shape_type_e shape			= physics_shape_type_e::box;

		bool operator==(const component_compound_shape_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_compound_shape_t);

	/// <summary>Welds two rigid bodies together with zero relative translation or rotation.</summary>
	struct component_fixed_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_fixed_constraint";

		quat_t		  local_rotation  = quat_t::identity;
		quat_t		  target_rotation = quat_t::identity;
		vec3f_t		  local_point	  = vec3f_t::zero;
		vec3f_t		  target_point	  = vec3f_t::zero;
		entity_guid_t target_entity	  = NULL_ENTITY_GUID;
		bool		  enabled		  = true;

		bool operator==(const component_fixed_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_fixed_constraint_t);

	/// <summary>Constrains two anchor points on two rigid bodies to stay within [min_distance, max_distance], with optional spring compliance.</summary>
	struct component_distance_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_distance_constraint";

		vec3f_t		  local_point	   = vec3f_t::zero;
		vec3f_t		  target_point	   = vec3f_t::zero;
		entity_guid_t target_entity	   = NULL_ENTITY_GUID;
		f32			  min_distance	   = -1.0f;
		f32			  max_distance	   = -1.0f;
		f32			  spring_frequency = 0.0f;
		f32			  spring_damping   = 0.5f;
		bool		  enabled		   = true;

		bool operator==(const component_distance_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_distance_constraint_t);

	/// <summary>Ball-and-socket constraint locking two body anchor points together while allowing free rotation.</summary>
	struct component_point_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_point_constraint";

		vec3f_t		  local_point	= vec3f_t::zero;
		vec3f_t		  target_point	= vec3f_t::zero;
		entity_guid_t target_entity = NULL_ENTITY_GUID;
		bool		  enabled		= true;

		bool operator==(const component_point_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_point_constraint_t);

	/// <summary>Single-axis rotational joint with angular limits (degrees), friction, spring, and velocity/position motor.</summary>
	struct component_hinge_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_hinge_constraint";

		vec3f_t							 local_point							  = vec3f_t::zero;
		vec3f_t							 target_point							  = vec3f_t::zero;
		vec3f_t							 local_hinge_axis						  = vec3f_t::up;
		vec3f_t							 target_hinge_axis						  = vec3f_t::up;
		vec3f_t							 local_normal_axis						  = vec3f_t::right;
		vec3f_t							 target_normal_axis						  = vec3f_t::right;
		entity_guid_t					 target_entity							  = NULL_ENTITY_GUID;
		f32								 limit_min_degrees						  = -180.0f;
		f32								 limit_max_degrees						  = 180.0f;
		f32								 spring_frequency						  = 0.0f;
		f32								 spring_damping							  = 0.5f;
		f32								 max_friction_torque					  = 0.0f;
		f32								 motor_target_velocity_degrees_per_second = 0.0f;
		f32								 motor_target_angle_degrees				  = 0.0f;
		f32								 motor_frequency						  = 2.0f;
		f32								 motor_damping							  = 1.0f;
		f32								 max_motor_torque						  = 1000.0f;
		physics_constraint_motor_state_e motor_state							  = physics_constraint_motor_state_e::off;
		bool							 enabled								  = true;

		bool operator==(const component_hinge_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_hinge_constraint_t);

	/// <summary>Cone angular limit constraint restricting the angle between two body twist axes to <see cref="half_cone_angle_degrees"/>.</summary>
	struct component_cone_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_cone_constraint";

		vec3f_t		  local_point			  = vec3f_t::zero;
		vec3f_t		  target_point			  = vec3f_t::zero;
		vec3f_t		  local_twist_axis		  = vec3f_t::right;
		vec3f_t		  target_twist_axis		  = vec3f_t::right;
		entity_guid_t target_entity			  = NULL_ENTITY_GUID;
		f32			  half_cone_angle_degrees = 0.0f;
		bool		  enabled				  = true;

		bool operator==(const component_cone_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_cone_constraint_t);

	/// <summary>Prismatic linear joint allowing translation along a single axis with limits, friction, spring, and velocity/position motor.</summary>
	struct component_slider_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_slider_constraint";

		vec3f_t							 local_point		   = vec3f_t::zero;
		vec3f_t							 target_point		   = vec3f_t::zero;
		vec3f_t							 local_slider_axis	   = vec3f_t::right;
		vec3f_t							 target_slider_axis	   = vec3f_t::right;
		vec3f_t							 local_normal_axis	   = vec3f_t::up;
		vec3f_t							 target_normal_axis	   = vec3f_t::up;
		entity_guid_t					 target_entity		   = NULL_ENTITY_GUID;
		f32								 limit_min			   = -1000000.0f;
		f32								 limit_max			   = 1000000.0f;
		f32								 spring_frequency	   = 0.0f;
		f32								 spring_damping		   = 0.5f;
		f32								 max_friction_force	   = 0.0f;
		f32								 motor_target_velocity = 0.0f;
		f32								 motor_target_position = 0.0f;
		f32								 motor_frequency	   = 2.0f;
		f32								 motor_damping		   = 1.0f;
		f32								 max_motor_force	   = 1000.0f;
		physics_constraint_motor_state_e motor_state		   = physics_constraint_motor_state_e::off;
		bool							 enabled			   = true;

		bool operator==(const component_slider_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_slider_constraint_t);

	/// <summary>Spherical swing-twist joint with independent elliptical swing cone and twist angular limits (degrees).</summary>
	struct component_swing_twist_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_swing_twist_constraint";

		vec3f_t		  local_point					 = vec3f_t::zero;
		vec3f_t		  target_point					 = vec3f_t::zero;
		vec3f_t		  local_twist_axis				 = vec3f_t::right;
		vec3f_t		  target_twist_axis				 = vec3f_t::right;
		vec3f_t		  local_plane_axis				 = vec3f_t::up;
		vec3f_t		  target_plane_axis				 = vec3f_t::up;
		entity_guid_t target_entity					 = NULL_ENTITY_GUID;
		f32			  normal_half_cone_angle_degrees = 0.0f;
		f32			  plane_half_cone_angle_degrees	 = 0.0f;
		f32			  twist_min_angle_degrees		 = 0.0f;
		f32			  twist_max_angle_degrees		 = 0.0f;
		f32			  max_friction_torque			 = 0.0f;
		bool		  enabled						 = true;

		bool operator==(const component_swing_twist_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_swing_twist_constraint_t);

	/// <summary>Configurable 6-degree-of-freedom joint with independent per-axis translation limits, rotation limits (degrees), and friction.</summary>
	struct component_six_dof_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_six_dof_constraint";

		quat_t		  local_rotation			 = quat_t::identity;
		quat_t		  target_rotation			 = quat_t::identity;
		vec3f_t		  local_point				 = vec3f_t::zero;
		vec3f_t		  target_point				 = vec3f_t::zero;
		vec3f_t		  translation_limit_min		 = {-1000000.0f, -1000000.0f, -1000000.0f};
		vec3f_t		  translation_limit_max		 = {1000000.0f, 1000000.0f, 1000000.0f};
		vec3f_t		  rotation_limit_min_degrees = {-180.0f, -180.0f, -180.0f};
		vec3f_t		  rotation_limit_max_degrees = {180.0f, 180.0f, 180.0f};
		vec3f_t		  max_translation_friction	 = vec3f_t::zero;
		vec3f_t		  max_rotation_friction		 = vec3f_t::zero;
		entity_guid_t target_entity				 = NULL_ENTITY_GUID;
		bool		  enabled					 = true;

		bool operator==(const component_six_dof_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_six_dof_constraint_t);

	/// <summary>Pulley constraint linking two rigid bodies via fixed world anchor points with configurable mechanical ratio and rope length bounds.</summary>
	struct component_pulley_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_pulley_constraint";

		vec3f_t		  local_body_point	 = vec3f_t::zero;
		vec3f_t		  fixed_point		 = vec3f_t::zero;
		vec3f_t		  target_body_point	 = vec3f_t::zero;
		vec3f_t		  target_fixed_point = vec3f_t::zero;
		entity_guid_t target_entity		 = NULL_ENTITY_GUID;
		f32			  ratio				 = 1.0f;
		f32			  min_length		 = 0.0f;
		f32			  max_length		 = -1.0f;
		bool		  enabled			 = true;

		bool operator==(const component_pulley_constraint_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_pulley_constraint_t);

	/// <summary>Single wheel suspension, steering, tire geometry, and brake configuration inside <see cref="component_vehicle_constraint_t"/>.</summary>
	struct physics_vehicle_wheel_t
	{
		vec3f_t position				  = vec3f_t::zero;
		vec3f_t suspension_direction	  = {0.0f, -1.0f, 0.0f};
		vec3f_t steering_axis			  = vec3f_t::up;
		vec3f_t wheel_up				  = vec3f_t::up;
		vec3f_t wheel_forward			  = vec3f_t::forward;
		f32		suspension_min_length	  = 0.3f;
		f32		suspension_max_length	  = 0.5f;
		f32		suspension_preload_length = 0.0f;
		f32		suspension_frequency	  = 1.5f;
		f32		suspension_damping		  = 0.5f;
		f32		radius					  = 0.3f;
		f32		width					  = 0.1f;
		f32		inertia					  = 0.9f;
		f32		angular_damping			  = 0.2f;
		f32		max_steer_angle_degrees	  = 70.0f;
		f32		max_brake_torque		  = 1500.0f;
		f32		max_hand_brake_torque	  = 4000.0f;

		bool operator==(const physics_vehicle_wheel_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(physics_vehicle_wheel_t);

	/// <summary>Axle differential configuration pairing left/right wheel indices inside <see cref="component_vehicle_constraint_t"/>.</summary>
	struct physics_vehicle_differential_t
	{
		i32 left_wheel_index	= -1;
		i32 right_wheel_index	= -1;
		f32 differential_ratio	= 3.42f;
		f32 engine_torque_ratio = 1.0f;
		f32 limited_slip_ratio	= 1.4f;

		bool operator==(const physics_vehicle_differential_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(physics_vehicle_differential_t);

	/// <summary>Wheeled vehicle constraint configuring up to 16 wheels, 8 differentials, and chassis orientation axes on a dynamic body.</summary>
	struct component_vehicle_constraint_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_vehicle_constraint";

		inplace_vector_t<physics_vehicle_wheel_t, 16>		wheels							= {};
		inplace_vector_t<physics_vehicle_differential_t, 8> differentials					= {};
		vec3f_t												up								= vec3f_t::up;
		vec3f_t												forward							= vec3f_t::forward;
		f32													max_pitch_roll_angle_degrees	= 180.0f;
		f32													differential_limited_slip_ratio = 1.4f;
		u8													collision_layer					= 0;
		bool												enabled							= true;
	};

	SFG_DEFINE_TYPE_ID(component_vehicle_constraint_t);

	/// <summary>Kinematic capsule virtual character controller supporting slope limits, stair stepping, and moving platforms.</summary>
	struct component_character_mover_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_character_mover";

		vec3f_t shape_offset				   = vec3f_t::zero;
		f32		radius						   = 0.4f;
		f32		half_height					   = 0.9f;
		f32		max_slope_degrees			   = 50.0f;
		f32		step_up						   = 0.4f;
		f32		step_down					   = 0.5f;
		f32		min_step_forward			   = 0.02f;
		f32		step_forward_test			   = 0.15f;
		f32		mass						   = 70.0f;
		f32		max_strength				   = 100.0f;
		f32		padding						   = 0.02f;
		f32		predictive_contact_distance	   = 0.1f;
		f32		penetration_recovery_speed	   = 1.0f;
		u8		collision_layer				   = 0;
		bool	enhanced_internal_edge_removal = false;

		bool operator==(const component_character_mover_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(component_character_mover_t);

	/// <summary>[Engine Internal] Tag component present on every currently allocated/alive entity in a <see cref="world_t"/>.</summary>
	struct component_alive_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_alive";
	};

	SFG_DEFINE_TYPE_ID(component_alive_t);

	/// <summary>Tag component marking an entity as disabled (excluded from simulation, rendering, audio, and UI updates).</summary>
	struct component_disabled_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_disabled";
	};

	SFG_DEFINE_TYPE_ID(component_disabled_t);

	/// <summary>Automatically destroys the owning entity after <see cref="destroy_duration"/> seconds (or a random duration in [min_duration, max_duration]).</summary>
	struct component_destroyer_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_destroyer";

		f32	 destroy_duration	= 1.0f;
		f32	 min_duration		= 0.1f;
		f32	 max_duration		= 1.0f;
		bool randomize_duration = false;
	};

	SFG_DEFINE_TYPE_ID(component_destroyer_t);

	/// <summary>Parametric geometry shape generated by a <see cref="component_blockout_brush_t"/>.</summary>
	enum class blockout_shape_e : u8
	{
		box,
		ramp,
		stairs,
		cylinder,
		arch,
		poly_extrude,
	};

	SFG_DEFINE_TYPE_ID(blockout_shape_e);

	/// <summary>Box-projection coordinate space used to generate non-stretching whitebox UVs.</summary>
	enum class blockout_uv_mode_e : u8
	{
		local_box,
		world_box,
	};

	SFG_DEFINE_TYPE_ID(blockout_uv_mode_e);

	/// <summary>Arch brush geometry mode: solid wall with arched opening or solid arch prism.</summary>
	enum class blockout_arch_mode_e : u8
	{
		frame_wall,
		solid_plug,
	};

	SFG_DEFINE_TYPE_ID(blockout_arch_mode_e);

	/// <summary>Under-stair structural geometry style for <see cref="blockout_shape_e::stairs"/>.</summary>
	enum class blockout_stair_style_e : u8
	{
		solid,
		floating,
	};

	SFG_DEFINE_TYPE_ID(blockout_stair_style_e);

	/// <summary>2D footprint control vertex with optional circular corner fillet radius for <see cref="blockout_shape_e::poly_extrude"/>.</summary>
	struct blockout_poly_point_t
	{
		vec2f_t position	  = vec2f_t::zero;
		f32		fillet_radius = 0.0f;

		bool operator==(const blockout_poly_point_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(blockout_poly_point_t);

	/// <summary>Parametric whitebox brush primitive evaluated into derived static and collision meshes.</summary>
	struct component_blockout_brush_t
	{
		static inline constexpr const char* DEBUG_NAME		= "component_blockout_brush";
		static inline constexpr u32			MAX_POLY_POINTS = 24;

		inplace_vector_t<blockout_poly_point_t, MAX_POLY_POINTS> poly_points = {};
		vec3f_t													 size		 = vec3f_t::one;
		vec2f_t													 uv_scale	 = vec2f_t::one;
		vec2f_t													 uv_offset	 = vec2f_t::zero;
		f32														 uv_rotation = 0.0f;
		/// <summary>Curvature tension in [-1, 1] for <see cref="blockout_shape_e::ramp"/> (negative = concave quarterpipe, positive = convex bank).</summary>
		f32 curve = 0.0f;
		/// <summary>Wall curvature in [-1, 1] for <see cref="blockout_shape_e::cylinder"/> (flares wall into a curved bowl/transition).</summary>
		f32 bowl_curve = 0.0f;
		/// <summary>Inner hollow radius in meters for <see cref="blockout_shape_e::cylinder"/> (0 = solid).</summary>
		f32 inner_radius = 0.0f;
		/// <summary>Angular arc sweep in degrees in [15, 360] for <see cref="blockout_shape_e::cylinder"/>.</summary>
		f32 sweep_degrees = 360.0f;
		/// <summary>Normalized arch spring ratio in [0.1, 0.9] controlling where the semicircular arch starts along height.</summary>
		f32 arch_height = 0.5f;
		/// <summary>Frame pillar/lintel thickness in meters for <see cref="blockout_arch_mode_e::frame_wall"/>.</summary>
		f32 arch_wall_thickness = 0.5f;
		/// <summary>Optional edge chamfer width in meters for <see cref="blockout_shape_e::box"/> and <see cref="blockout_shape_e::poly_extrude"/>.</summary>
		f32 bevel_size = 0.0f;
		/// <summary>Underside slab thickness in meters for <see cref="blockout_stair_style_e::floating"/>.</summary>
		f32					   stair_slab_thickness	  = 0.25f;
		u16					   segments				  = 12;
		u16					   step_count			  = 8;
		blockout_shape_e	   shape				  = blockout_shape_e::box;
		blockout_uv_mode_e	   uv_mode				  = blockout_uv_mode_e::local_box;
		blockout_arch_mode_e   arch_mode			  = blockout_arch_mode_e::frame_wall;
		blockout_stair_style_e stair_style			  = blockout_stair_style_e::solid;
		u8					   material_slot_top	  = 0;
		u8					   material_slot_side	  = 0;
		u8					   material_slot_bottom	  = 0;
		bool				   auto_collider		  = true;
		bool				   smooth_stair_collision = true;
	};

	SFG_DEFINE_TYPE_ID(component_blockout_brush_t);

	/// <summary>Tag component excluding an entity (and its transient data) from world serialization and prefab saving.</summary>
	struct component_no_serialize_t
	{
		static inline constexpr const char* DEBUG_NAME = "component_no_serialize";
	};

	SFG_DEFINE_TYPE_ID(component_no_serialize_t);

	/// <summary>[Engine Internal] Static reflection registrar for all built-in engine components.</summary>
	struct engine_component_reflection_t
	{
		engine_component_reflection_t();
	};

}
