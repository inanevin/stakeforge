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

#include "editor/blockout/editor_blockout_controller.hpp"
#include "editor/blockout/editor_blockout_tool.hpp"
#include "editor/world/editor_world_camera.hpp"
#include "editor/world/editor_world_component_handles.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/world/editor_world_gizmo.hpp"
#include "editor/world/editor_world_entity_gizmo.hpp"
#include "editor/world/editor_world_handle.hpp"
#include "editor/world/editor_world_input_controller.hpp"
#include "editor/world/editor_world_placement_controller.hpp"
#include "editor/world/editor_world_render_context.hpp"
#include "editor/world/editor_world_sequence_controller.hpp"
#include <sfg/core/data/atomic.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_config.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer.hpp>
#include <sfg/core/vendor/nhlohmann/json_fwd.hpp>

namespace sfg
{
	struct aabb_t;
	struct physics_raycast_t;
	struct world_renderer_view_t;

	struct editor_world_pick_request_t
	{
		vec2f_t relative_position	  = vec2f_t::zero;
		vec2f_t box_end_position	  = vec2f_t::zero;
		u32		id					  = 0;
		bool	incremental_selection = false;
		bool	is_box				  = false;
	};

	struct editor_world_surface_request_t
	{
		vec2f_t relative_position = vec2f_t::zero;
		u32		id				  = 0;
		bool	active			  = false;
	};

	struct editor_world_surface_hit_t
	{
		vec3f_t		world_position = vec3f_t::zero;
		vec3f_t		world_normal   = vec3f_t::up;
		entity_id_t entity_id	   = NULL_ENTITY_ID;
		u8			material_slot  = 0;
		bool		valid		   = false;
		bool		hit_surface	   = false;
	};

	struct editor_world_gizmo_snapshot_data_t
	{
		quat_t							prev_rotation = quat_t::identity;
		quat_t							rotation	  = quat_t::identity;
		vec3f_t							prev_position = vec3f_t::zero;
		vec3f_t							position	  = vec3f_t::zero;
		editor_transform_control_type_e control_type  = editor_transform_control_type_e::invalid;
		editor_gizmo_axis_e				hovered_axis  = editor_gizmo_axis_e::invalid;
		editor_gizmo_axis_e				active_axis	  = editor_gizmo_axis_e::invalid;
	};

	struct editor_world_grid_snapshot_data_t
	{
		f32	 scale	 = 1.0f;
		bool enabled = false;
	};

	struct editor_world_icon_t
	{
		vec3f_t					 previous_position = vec3f_t::zero;
		vec3f_t					 position		   = vec3f_t::zero;
		vec2f_t					 size_px		   = vec2f_t::zero;
		vec2f_t					 screen_offset	   = vec2f_t::zero;
		render_resource_handle_t texture		   = {};
		entity_id_t				 entity_id		   = NULL_ENTITY_ID;
	};

	struct editor_world_snapshot_data_t
	{
		vector_t<editor_world_icon_t>	   icons = {};
		vector_t<entity_id_t>			   selected_entities;
		editor_world_gizmo_snapshot_data_t gizmo		   = {};
		editor_gizmo_snap_grid_t		   snap_grid	   = {};
		editor_world_pick_request_t		   pick_request	   = {};
		editor_world_surface_request_t	   surface_request = {};
		editor_world_grid_snapshot_data_t  grid			   = {};
		editor_world_view_e				   world_view	   = editor_world_view_e::lit;
	};

	class SFG_EDITOR_API editor_world_t final
	{
	public:
		editor_world_t()								  = default;
		~editor_world_t()								  = default;
		editor_world_t(const editor_world_t&)			  = delete;
		editor_world_t& operator=(const editor_world_t&)  = delete;
		editor_world_t(editor_world_t&& other)			  = delete;
		editor_world_t& operator=(editor_world_t&& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(const world_config_t& init_config, editor_world_handle_t handle, editor_world_camera_type_e camera_type, editor_world_edit_type_e edit_type, editor_world_tick_callback_t tick_callback, void* tick_callback_user_data);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void resize(vec2u16_t render_resolution);
		void recreate_camera_entity();
		void update_camera_control();
		void serialize_camera(nlohmann::json& out_json) const;
		void deserialize_camera(const nlohmann::json& in_json);
		void pass_camera_input(const editor_world_camera_input_t& input);
		void reset_camera_input();
		void tick_camera(f32 dt_seconds);
		void fit_camera_to_bounds(const aabb_t& bounds, bool immediate = true);
		void reset_camera(bool immediate = false);
		void set_preview_environment(editor_world_preview_environment_e environment);
		void set_preview_spotlight_height(f32 spotlight_y);
		void align_camera_to_selection();
		void request_camera_axis(editor_world_camera_axis_e axis)
		{
			_requested_camera_axis = axis;
		}
		void update_gizmo_hover(vec2f_t relative_position);
		void clear_gizmo_hover();
		bool begin_gizmo_action(vec2f_t relative_position);
		void update_gizmo_action(vec2f_t relative_position);
		void end_gizmo_action();
		void cancel_gizmo_action();
		void update_component_handle_hover(vec2f_t relative_position);
		void clear_component_handle_hover();
		bool begin_component_handle_action(vec2f_t relative_position);
		void update_component_handle_action(vec2f_t relative_position);
		void end_component_handle_action();
		void cancel_component_handle_action();
		void set_gizmo_callbacks(const editor_gizmo_callbacks_t& callbacks);
		void request_entity_pick(vec2f_t relative_position, bool incremental_selection);
		void request_box_pick(vec2f_t start_relative, vec2f_t end_relative, bool incremental_selection);
		void set_surface_probe(vec2f_t relative_position, bool active, bool is_material_payload = false);
		void clear_surface_probe();
		bool request_asset_drop(const editor_payload_t& payload, vec2f_t relative_position);
		bool repeat_asset_drop(vec2f_t relative_position);
		void end_asset_placement();
		bool resolve_placement(vec2f_t relative_position, editor_placement_t& placement) const;
		bool get_camera_ray(vec2f_t relative_position, physics_raycast_t& ray) const;
		void reset_input();
		void begin_frame();
		void invoke_tick_callback(f32 delta_time);
		void draw_debug();
		void update_world_transforms();
		/// <summary>Synchronizes editable brushes after transforms and editor callbacks have run.</summary>
		void sync_blockouts();
		void update_screen_camera();
		void produce_snapshot(const world_renderer_snapshot_timing_t& timing);
		void render(f32 interpolation_alpha, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the sequence authoring and preview controller for this world.</summary>
		inline editor_world_sequence_controller_t& get_sequence_controller()
		{
			return _sequence_controller;
		}

		inline const editor_world_sequence_controller_t& get_sequence_controller() const
		{
			return _sequence_controller;
		}

		inline world_t& get_world()
		{
			return _world;
		}

		inline const world_t& get_world() const
		{
			return _world;
		}

		inline world_renderer_t& get_world_renderer()
		{
			return *_world_renderer;
		}

		inline editor_world_render_context_t& get_render_context()
		{
			return _render_context;
		}

		inline const editor_world_render_context_t& get_render_context() const
		{
			return _render_context;
		}

		inline editor_world_edit_context_t& get_edit_context()
		{
			return _edit_context;
		}

		inline const editor_world_edit_context_t& get_edit_context() const
		{
			return _edit_context;
		}

		inline editor_world_input_controller_t& get_input_controller()
		{
			return _input_controller;
		}

		inline const editor_world_input_controller_t& get_input_controller() const
		{
			return _input_controller;
		}

		inline editor_world_placement_controller_t& get_placement_controller()
		{
			return _placement;
		}

		inline bool is_placing_assets() const
		{
			return _pending_asset_drop.repeat;
		}

		inline bool is_placing() const
		{
			return !_surface_probe_is_material && (_placement.has_asset() || _blockout_tool.get_mode() != editor_blockout_tool_mode_e::select_edit);
		}

		inline editor_blockout_controller_t& get_blockout_controller()
		{
			return _blockout_controller;
		}

		inline const editor_blockout_controller_t& get_blockout_controller() const
		{
			return _blockout_controller;
		}

		inline editor_blockout_tool_t& get_blockout_tool()
		{
			return _blockout_tool;
		}

		inline const editor_blockout_tool_t& get_blockout_tool() const
		{
			return _blockout_tool;
		}

		inline vec2u16_t get_render_resolution() const
		{
			return _render_resolution;
		}

		bool is_editor_control_enabled() const;

		inline editor_world_camera_type_e get_camera_type() const
		{
			return _camera_type;
		}

		inline editor_world_preview_environment_e get_preview_environment() const
		{
			return _preview_environment;
		}

		inline const quat_t& get_view_rotation() const
		{
			return _view_rotation;
		}

		inline bool is_gizmo_editing_supported() const
		{
			return _custom_gizmo || _edit_context.get_edit_type() == editor_world_edit_type_e::full_control;
		}

		inline bool is_gizmo_scale_allowed() const
		{
			return _gizmo_callbacks.allow_scale;
		}

		inline bool is_gizmo_hovered() const
		{
			return _gizmo.get_hovered_axis() != editor_gizmo_axis_e::invalid;
		}

		inline bool is_component_handle_hovered() const
		{
			return _component_handles.is_hovered();
		}

		inline bool has_custom_gizmo() const
		{
			return _custom_gizmo;
		}

		inline const editor_world_surface_hit_t& get_last_surface_hit() const
		{
			return _last_surface_hit;
		}

	private:
		struct pending_asset_drop_t
		{
			vector_t<sid_t>				asset_guids		  = {};
			vec2f_t						relative_position = vec2f_t::zero;
			editor_placement_settings_t settings		  = {};
			u32							request_id		  = 0;
			u8							wait_frames		  = 0;
			bool						active			  = false;
			bool						repeat			  = false;
		};

		bool					   get_gizmo_input(editor_gizmo_input_t& input) const;
		void					   build_camera_view(world_renderer_view_t& out_view) const;
		bool					   resolve_camera_view(world_renderer_camera_t& camera);
		void					   consume_entity_pick_result();
		void					   consume_surface_result();
		void					   consume_camera_axis_request();
		void					   collect_box_pick_entities(u8 frame_index, vec2f_t start_relative, vec2f_t end_relative, vector_t<entity_id_t>& out_entities);
		editor_world_surface_hit_t sample_surface(u8 frame_index, vec2f_t relative_position) const;
		editor_world_surface_hit_t resolve_fallback_surface_hit(vec2f_t relative_position) const;
		void					   execute_asset_drop(const editor_world_surface_hit_t& hit);

	private:
		editor_world_snapshot_data_t _snapshot_slots[world_renderer_t::SNAPSHOT_SLOT_COUNT]	  = {};
		editor_world_surface_hit_t	 _surface_results[world_renderer_t::SNAPSHOT_SLOT_COUNT]  = {};
		vector_t<entity_id_t>		 _box_pick_results[world_renderer_t::SNAPSHOT_SLOT_COUNT] = {};
		vector_t<u64>				 _box_pick_seen_bits									  = {};
		mat4x4_t					 _readback_inv_view_proj[BACK_BUFFER_COUNT]				  = {};
		vec3f_t						 _readback_view_pos[BACK_BUFFER_COUNT]					  = {};

		world_renderer_t* _world_renderer = nullptr;

		editor_world_tick_callback_t _tick_callback			  = nullptr;
		void*						 _tick_callback_user_data = nullptr;
		editor_world_camera_t*		 _camera				  = nullptr;
		editor_world_camera_type_e	 _camera_type			  = editor_world_camera_type_e::fly;
		editor_world_camera_axis_e	 _requested_camera_axis	  = editor_world_camera_axis_e::invalid;

		editor_world_render_context_t _render_context = {};

		editor_world_entity_gizmo_t _entity_gizmo	 = {};
		editor_gizmo_callbacks_t	_gizmo_callbacks = {};

		editor_world_gizmo_t				_gizmo										 = {};
		editor_world_component_handles_t	_component_handles							 = {};
		editor_world_placement_controller_t _placement									 = {};
		editor_blockout_controller_t		_blockout_controller						 = {};
		editor_blockout_tool_t				_blockout_tool								 = {};
		editor_world_sequence_controller_t	_sequence_controller						 = {};
		editor_world_edit_context_t			_edit_context								 = {};
		editor_world_input_controller_t		_input_controller							 = {};
		world_t								_world										 = {};
		pending_asset_drop_t				_pending_asset_drop							 = {};
		editor_world_surface_hit_t			_last_surface_hit							 = {};
		atomic_t<u64>						_pick_result								 = {};
		atomic_t<u32>						_box_pick_result_id							 = {};
		atomic_t<u32>						_surface_result_id							 = {};
		editor_world_pick_request_t			_pending_pick_request						 = {};
		editor_world_surface_request_t		_pending_surface_request					 = {};
		u32									_last_render_pick_request_id				 = 0;
		u32									_next_pick_request_id						 = 0;
		u32									_last_render_surface_request_id				 = 0;
		u32									_next_surface_request_id					 = 0;
		u32									_last_consumed_surface_result_id			 = 0;
		vec3f_t								_last_fit_bounds_min						 = vec3f_t::zero;
		vec3f_t								_last_fit_bounds_max						 = vec3f_t::zero;
		quat_t								_view_rotation								 = quat_t::identity;
		f32									_preview_spotlight_y						 = 5.0f;
		entity_id_t							_preview_environment_entity					 = NULL_ENTITY_ID;
		entity_id_t							_preview_ground_entity						 = NULL_ENTITY_ID;
		vec2u16_t							_render_resolution							 = vec2u16_t::zero;
		editor_world_preview_environment_e	_preview_environment						 = editor_world_preview_environment_e::dark;
		bool								_object_id_readback_valid[BACK_BUFFER_COUNT] = {};
		bool								_custom_gizmo								 = false;
		bool								_surface_probe_is_material					 = false;
		bool								_has_last_fit_bounds						 = false;
	};
}
