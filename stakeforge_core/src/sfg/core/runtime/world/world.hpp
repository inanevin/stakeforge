// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/vector.hpp"
#include "core/data/string.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec3f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/resource_type.hpp"
#include "core/runtime/world/ecs_table.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/environment_debug_view.hpp"
#include "core/runtime/world/system_components.hpp"
#include "core/runtime/animation/animation_processor.hpp"
#include "core/runtime/world/world_audio_controller.hpp"
#include "core/runtime/world/world_canvas_controller.hpp"
#include "core/runtime/world/world_debug_draw.hpp"
#include "core/runtime/world/world_particle_simulation.hpp"
#include "core/runtime/world/world_screen.hpp"
#include "core/runtime/physics/physics_world.hpp"

namespace sfg
{
	struct world_renderer_camera_t;
	class mat4x3_t;
	class istream_t;
	struct world_init_config_t;
	struct component_hierarchy_t;
	struct prefab_internals_t;

	enum class world_stats_debug_type_e : u8
	{
		none,
		light,
		detailed,
	};

	struct prefab_spawn_params_t
	{
		entity_id_t parent		= NULL_ENTITY_ID;
		vec3f_t		local_pos	= vec3f_t::zero;
		quat_t		local_rot	= {};
		vec3f_t		local_scale = vec3f_t::one;
	};

	class SFG_API world_t
	{
		friend class world_component_util_t;

	public:
		world_t();
		~world_t();
		world_t(const world_t&)				= delete;
		world_t& operator=(const world_t&)	= delete;
		world_t(world_t&& other)			= delete;
		world_t& operator=(world_t&& other) = delete;

		struct world_resource_t
		{
			resource_handle_t handle = NULL_RESOURCE_HANDLE;
			resource_type_e	  type	 = resource_type_e::invalid;
			bool			  loaded = false;
		};

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void  init(const world_init_config_t& config);
		void  uninit();
		void  begin_play();
		void  end_play();
		void  pause_audio();
		void  resume_audio();
		void  set_time_scale(f32 time_scale);
		void  reset_world_state();
		void  load_level(sid_t name_hash);
		sid_t consume_requested_level_load();
		void  tick_physics(f32 dt);
		void  tick_animation_logic(f32 dt);
		void  on_animation_callback(entity_id_t entity, sid_t event);
		void  tick_logic(f32 dt);
		bool  refresh_main_camera(world_renderer_camera_t& out_view);
		void  tick_post(f32 dt);
		void  update();
		void  draw_stats(resource_handle_t font);
		void  key_event(u16 key, u16 scan_code, u8 action);
		void  focus_event(bool focused);
		void  mouse_button_event(u8 button, u8 action, f32 position_x, f32 position_y);
		void  mouse_move_event(f32 position_x, f32 position_y, f32 delta_x, f32 delta_y);
		void  mouse_wheel_event(f32 position_x, f32 position_y, f32 delta);

		// -----------------------------------------------------------------------------
		// entity
		// -----------------------------------------------------------------------------

		void							  recreate_physical(entity_id_t id);
		entity_guid_t					  generate_guid() const;
		entity_id_t						  create_entity(const char* name = nullptr, entity_guid_t guid = NULL_ENTITY_GUID);
		void							  destroy_entity(entity_id_t id);
		void							  destroy_entity_tree(entity_id_t id);
		void							  set_entity_name(entity_id_t id, const char* name);
		void							  set_entity_enabled(entity_id_t id, bool enabled, bool recurse_children = true);
		entity_id_t						  get_entity_parent(entity_id_t id) const;
		entity_guid_t					  get_entity_guid(entity_id_t id) const;
		entity_id_t						  find_by_guid(entity_guid_t guid) const;
		entity_id_t						  find_by_name(const char* name) const;
		entity_id_t						  find_by_tag(u32 tag_index) const;
		entity_id_t						  find_by_component(sid_t type_id) const;
		template <typename T> entity_id_t find_by_component() const
		{
			return find_by_component(type_id_t<T>::value);
		}
		void attach_to(entity_id_t id, entity_id_t parent);
		void detach(entity_id_t id);

		// -----------------------------------------------------------------------------
		// resource
		// -----------------------------------------------------------------------------

		bool									 add_resource(resource_type_e type, resource_handle_t handle);
		void									 scan_for_resources(entity_id_t entity, bool omit_children = false);
		void									 load_all_used_resources();
		void									 unload_all_used_resources();
		void									 clear_used_resources();
		inline const vector_t<world_resource_t>& get_used_resources() const
		{
			return _used_resources;
		}

		// -----------------------------------------------------------------------------
		// transformation
		// -----------------------------------------------------------------------------

		void				  set_entity_pos_local(entity_id_t id, const vec3f_t& pos);
		void				  set_entity_rot_local(entity_id_t id, const quat_t& rot);
		void				  set_entity_scale_local(entity_id_t id, const vec3f_t& scale);
		void				  mark_entity_teleported(entity_id_t id);
		const vec3f_t&		  get_entity_pos_local(entity_id_t id) const;
		const quat_t&		  get_entity_rot_local(entity_id_t id) const;
		const vec3f_t&		  get_entity_scale_local(entity_id_t id) const;
		inline const vec3f_t& get_entity_pos_last_abs(entity_id_t id) const
		{
			return _system_components.transform_table->get_as_const<component_system_transform_t>(id).abs_pos;
		}

		inline const quat_t& get_entity_rot_last_abs(entity_id_t id) const
		{
			return _system_components.transform_table->get_as_const<component_system_transform_t>(id).abs_rot;
		}

		inline const vec3f_t& get_entity_scale_last_abs(entity_id_t id) const
		{
			return _system_components.transform_table->get_as_const<component_system_transform_t>(id).abs_scale;
		}

		static inline vec3f_t abs_pos_to_local(const vec3f_t& pos, const mat4x3_t& parent_abs_matrix)
		{
			return parent_abs_matrix.inverse() * pos;
		}

		static inline quat_t abs_rot_to_local(const quat_t& rot, const quat_t& parent_abs_rot)
		{
			return parent_abs_rot.inverse() * rot;
		}

		static inline vec3f_t abs_scale_to_local(const vec3f_t& scale, const vec3f_t& parent_abs_scale)
		{
			return {scale.x / parent_abs_scale.x, scale.y / parent_abs_scale.y, scale.z / parent_abs_scale.z};
		}

		void	 calculate_entity_abs_transform(entity_id_t id, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, mat4x3_t& out_matrix) const;
		void	 calculate_entity_parent_abs_transform(entity_id_t id, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, mat4x3_t& out_matrix) const;
		mat4x3_t calculate_entity_abs_matrix(entity_id_t id) const;
		mat4x3_t calculate_entity_parent_abs_matrix(entity_id_t id) const;
		void	 update_world_transforms();
		void	 update_world_transforms_for_tick();
		void	 update_world_transforms_from_physics();

		// -----------------------------------------------------------------------------
		// tables
		// -----------------------------------------------------------------------------

		ecs_component_table_t&				   add_component_table(const ecs_component_type_desc_t& desc);
		void								   refresh_component_table_cache();
		const ecs_component_table_t*		   find_component_table(sid_t type_id) const;
		ecs_component_table_t*				   find_component_table(sid_t type_id);
		const ecs_component_table_t&		   get_component_table(sid_t type_id) const;
		ecs_component_table_t&				   get_component_table(sid_t type_id);
		const vector_t<ecs_component_table_t>& get_component_tables() const;
		const char*							   get_entity_name(entity_id_t id) const;
		void								   begin_component_query();
		void								   end_component_query();

		inline bool is_alive(entity_id_t id) const
		{
			return _engine_components.alive_table->has(id);
		}

		inline bool is_entity_enabled(entity_id_t id) const
		{
			return !_engine_components.disabled_table->has(id);
		}

		template <typename T> const ecs_component_table_t& get_component_table() const
		{
			return get_component_table(type_id_t<T>::value);
		}

		template <typename T> ecs_component_table_t& get_component_table()
		{
			return get_component_table(type_id_t<T>::value);
		}

		template <typename T> const ecs_component_table_t* find_component_table() const
		{
			return find_component_table(type_id_t<T>::value);
		}

		template <typename T> ecs_component_table_t* find_component_table()
		{
			return find_component_table(type_id_t<T>::value);
		}

		inline bool is_component_query_active() const
		{
			return _active_component_query_count != 0;
		}

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline world_debug_draw_t& get_debug_draw()
		{
			return _debug_draw;
		}

		inline const world_debug_draw_t& get_debug_draw() const
		{
			return _debug_draw;
		}

		inline physics_world_t& get_physics()
		{
			return _physics_world;
		}

		inline const physics_world_t& get_physics() const
		{
			return _physics_world;
		}

		inline animation_processor_t& get_animation_processor()
		{
			return _animation_processor;
		}

		inline const animation_processor_t& get_animation_processor() const
		{
			return _animation_processor;
		}

		inline world_audio_controller_t& get_audio_controller()
		{
			return _audio_controller;
		}

		inline const world_audio_controller_t& get_audio_controller() const
		{
			return _audio_controller;
		}

		inline world_canvas_controller_t& get_canvas_controller()
		{
			return _canvas_controller;
		}

		inline const world_canvas_controller_t& get_canvas_controller() const
		{
			return _canvas_controller;
		}

		inline world_stats_debug_type_e get_stats_debug_type() const
		{
			return _stats_debug_type;
		}

		inline void set_stats_debug_type(world_stats_debug_type_e type)
		{
			_stats_debug_type			 = type;
			_stats_debug.next_refresh_us = 0;
		}

		inline environment_debug_view_e get_debug_view() const
		{
			return _debug_view;
		}

		inline void set_debug_view(environment_debug_view_e debug_view)
		{
			_debug_view = debug_view;
		}

		inline bool is_wireframe() const
		{
			return _wireframe;
		}

		inline void set_wireframe(bool wireframe)
		{
			_wireframe = wireframe;
		}

		inline world_screen_t& get_screen()
		{
			return _screen;
		}

		inline const world_screen_t& get_screen() const
		{
			return _screen;
		}

		inline world_particle_simulation_t& get_particle_simulation()
		{
			return _particle_simulation;
		}

		inline const world_particle_simulation_t& get_particle_simulation() const
		{
			return _particle_simulation;
		}

		inline entity_id_t get_main_camera_entity() const
		{
			return _main_camera_entity;
		}

		inline sid_t get_world_name() const
		{
			return _world_name;
		}

		inline void set_world_name(sid_t world_name)
		{
			_world_name = world_name;
		}

		inline sid_t get_requested_level_load() const
		{
			return _requested_level_load;
		}

		inline bool is_playing() const
		{
			return _is_playing;
		}

		inline f32 get_time_scale() const
		{
			return _time_scale;
		}

		inline f32 get_elapsed_time() const
		{
			return _elapsed_time;
		}

		inline f32 get_real_elapsed_time() const
		{
			return _real_elapsed_time;
		}

	private:
		void flush_pressed_keys();
		void update_key_state(u16 key, u16 scan_code, u8 action);
		void update_entity_transform(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty);
		void update_entity_transform_for_tick(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty);
		void update_entity_transform_from_physics(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty);
		void set_entity_snap_interpolation_recursive(entity_id_t id);

	private:
		struct stats_debug_state_t
		{
			string_t text			 = {};
			i64		 next_refresh_us = 0;
		};

		struct world_text_allocation_t
		{
			const char* allocated = nullptr;
		};

		struct engine_components_t
		{
			ecs_component_table_t* hierarchy_table = nullptr;
			ecs_component_table_t* guid_table	   = nullptr;
			ecs_component_table_t* transform_table = nullptr;
			ecs_component_table_t* name_table	   = nullptr;
			ecs_component_table_t* alive_table	   = nullptr;
			ecs_component_table_t* disabled_table  = nullptr;
			ecs_component_table_t* prefab_table	   = nullptr;
		};

		struct system_components_t
		{
			ecs_component_table_t* transform_table = nullptr;
			ecs_component_table_t* aabb_table	   = nullptr;
		};

		struct key_state_t
		{
			u16	 scan_code = 0;
			bool pressed   = false;
		};

	private:
		stats_debug_state_t				_stats_debug = {};
		vector_t<ecs_component_table_t> _component_tables;
		vector_t<entity_id_t>			_entity_free_list;
		vector_t<world_resource_t>		_used_resources;
		world_screen_t					_screen						  = {};
		world_debug_draw_t				_debug_draw					  = {};
		physics_world_t					_physics_world				  = {};
		animation_processor_t			_animation_processor		  = {};
		world_audio_controller_t		_audio_controller			  = {};
		world_canvas_controller_t		_canvas_controller			  = {};
		world_particle_simulation_t		_particle_simulation		  = {};
		engine_components_t				_engine_components			  = {};
		system_components_t				_system_components			  = {};
		key_state_t						_key_states[256]			  = {};
		sid_t							_world_name					  = NULL_SID;
		sid_t							_requested_level_load		  = NULL_SID;
		f32								_elapsed_time				  = 0.0f;
		f32								_real_elapsed_time			  = 0.0f;
		u64								_tick_count					  = 0;
		f32								_time_scale					  = 1.0f;
		entity_id_t						_entity_head				  = 0;
		entity_id_t						_main_camera_entity			  = NULL_ENTITY_ID;
		u32								_play_resource_count		  = 0;
		u32								_active_component_query_count = 0;
		world_stats_debug_type_e		_stats_debug_type			  = world_stats_debug_type_e::none;
		environment_debug_view_e		_debug_view					  = environment_debug_view_e::none;
		bool							_wireframe					  = false;
		bool							_is_playing					  = false;
	};

}
