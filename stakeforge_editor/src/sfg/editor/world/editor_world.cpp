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

#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_camera_fly.hpp"
#include "editor/world/editor_world_camera_orbit.hpp"
#include "editor/world/editor_world_rendering.hpp"
#include "editor/world/editor_world_util.hpp"
#include "editor/assets/editor_asset_spawn.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/io/log.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/physics/physics_world.hpp>
#include <sfg/core/runtime/render/render_resources.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_view.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_camera.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/world/world_init_config.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world_screen.hpp>
#include <sfg/core/runtime/world/world_util.hpp>
#include <sfg/core/runtime/stock_world_renderer/stock_world_renderer.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define EDITOR_WORLD_SELECTED_ENTITY_INITIAL_CAPACITY 256
#define EDITOR_WORLD_PICK_RESULT_REQUEST_SHIFT		  32
#define EDITOR_WORLD_CAMERA_AXIS_DEFAULT_DISTANCE	  8.0f
#define EDITOR_WORLD_CAMERA_AXIS_FOCUS_PADDING		  1.1f
#define EDITOR_WORLD_SURFACE_GROUND_MAX_DISTANCE	  200.0f
#define EDITOR_WORLD_SURFACE_FALLBACK_DISTANCE		  5.0f
#define EDITOR_WORLD_SURFACE_DEPTH_EPSILON			  0.000001f
#define EDITOR_WORLD_DROP_MAX_WAIT_FRAMES			  6
#define EDITOR_WORLD_SURFACE_PREVIEW_RADIUS			  0.22f
#define EDITOR_WORLD_SURFACE_PREVIEW_ARROW_LENGTH	  0.45f

	namespace
	{
		void resolve_ray_ground_fallback(const world_ray_t& ray, vec3f_t& out_position, vec3f_t& out_normal)
		{
			out_normal = vec3f_t::up;

			if (math::abs(ray.direction.y) > 0.001f)
			{
				const f32 distance = -ray.origin.y / ray.direction.y;

				if (distance > 0.0f && distance <= EDITOR_WORLD_SURFACE_GROUND_MAX_DISTANCE)
				{
					out_position = ray.origin + ray.direction * distance;
					return;
				}
			}

			out_position = ray.origin + ray.direction * EDITOR_WORLD_SURFACE_FALLBACK_DISTANCE;
		}
	}

	void editor_world_t::init(const world_config_t& init_config, editor_world_handle_t handle, editor_world_camera_type_e camera_type, editor_world_edit_type_e edit_type, editor_world_tick_callback_t tick_callback, void* tick_callback_user_data)
	{
		SFG_ASSERT(init_config.world.render_resolution == init_config.render_context.size);

		_world.init(init_config.world);
		_edit_context.init(edit_type);
		_edit_context.set_world(handle);
		_input_controller.init(*this, handle);
		_sequence_controller.init(*this, handle);
		_entity_gizmo.init(_world, _edit_context);
		_component_handles.init(_world, _edit_context);
		_blockout_controller.init();
		_blockout_tool.init(*this, handle);

		_gizmo_callbacks		 = _entity_gizmo.get_callbacks();
		_custom_gizmo			 = false;
		_tick_callback			 = tick_callback;
		_tick_callback_user_data = tick_callback_user_data;

		_pick_result.store(0, std::memory_order_relaxed);
		_box_pick_result_id.store(0, std::memory_order_relaxed);
		_surface_result_id.store(0, std::memory_order_relaxed);

		_pending_pick_request			 = {};
		_pending_surface_request		 = {};
		_pending_asset_drop				 = {};
		_placement						 = {};
		_last_surface_hit				 = {};
		_last_render_pick_request_id	 = 0;
		_next_pick_request_id			 = 0;
		_last_render_surface_request_id	 = 0;
		_next_surface_request_id		 = 0;
		_last_consumed_surface_result_id = 0;
		_surface_probe_is_material		 = false;
		_has_last_fit_bounds			 = false;
		_last_fit_bounds_min			 = vec3f_t::zero;
		_last_fit_bounds_max			 = vec3f_t::zero;
		_preview_environment_entity		 = NULL_ENTITY_ID;
		_preview_ground_entity			 = NULL_ENTITY_ID;
		_preview_spotlight_y			 = 5.0f;
		_preview_environment			 = editor_world_preview_environment_e::dark;
		_view_rotation					 = quat_t::identity;
		_camera_type					 = camera_type;

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_object_id_readback_valid[i] = false;
			_readback_inv_view_proj[i]	 = mat4x4_t::identity;
			_readback_view_pos[i]		 = vec3f_t::zero;
		}

		for (u32 i = 0; i < world_renderer_t::SNAPSHOT_SLOT_COUNT; ++i)
		{
			_surface_results[i] = {};

			if (edit_type == editor_world_edit_type_e::full_control)
				_box_pick_results[i].reserve(EDITOR_WORLD_SELECTED_ENTITY_INITIAL_CAPACITY);
		}

		if (edit_type == editor_world_edit_type_e::full_control)
		{
			_box_pick_seen_bits.resize((ECS_MAX_ENTITIES + 63u) / 64u, 0ull);
			_pending_asset_drop.asset_guids.reserve(16);
		}

		_render_resolution = init_config.render_context.size;
		_render_context.init(init_config.render_context.size);

		_world_renderer = new stock_world_renderer_t();
		_world_renderer->init(init_config.render_context, init_config.world.debug_draw);

		for (editor_world_snapshot_data_t& snapshot : _snapshot_slots)
		{
			snapshot.selected_entities.reserve(EDITOR_WORLD_SELECTED_ENTITY_INITIAL_CAPACITY);
			snapshot.icons.reserve(16);
		}

		switch (camera_type)
		{
		case editor_world_camera_type_e::orbit:
			_camera = new editor_world_camera_orbit_t();
			break;
		case editor_world_camera_type_e::fly:
			_camera = new editor_world_camera_fly_t();
			break;
		default:
			SFG_ASSERT(false);
			break;
		}

		recreate_camera_entity();
	}

	void editor_world_t::uninit()
	{
		_sequence_controller.uninit();

		SFG_ASSERT(_camera != nullptr);

		_input_controller.uninit();

		SFG_ASSERT(!_world.is_playing());

		_gizmo.uninit();
		_component_handles.uninit();
		_blockout_tool.uninit();
		_blockout_controller.uninit();
		_entity_gizmo.uninit();
		_gizmo_callbacks = {};
		_custom_gizmo	 = false;

		_camera->uninit(_world);
		delete _camera;
		_camera = nullptr;
		_edit_context.set_editor_camera_entity(NULL_ENTITY_ID);

		for (editor_world_snapshot_data_t& snapshot : _snapshot_slots)
		{
			for (const editor_world_icon_t& icon : snapshot.icons)
				render_resources_t::get().release_texture(icon.texture);

			snapshot = {};
		}

		_world_renderer->uninit();
		delete _world_renderer;
		_world_renderer = nullptr;

		_render_context.uninit();
		_edit_context.uninit();
		_world.unload_all_used_resources();
		_world.uninit();
		_pick_result.store(0, std::memory_order_relaxed);
		_box_pick_result_id.store(0, std::memory_order_relaxed);
		_surface_result_id.store(0, std::memory_order_relaxed);
		_pending_pick_request			 = {};
		_pending_surface_request		 = {};
		_pending_asset_drop				 = {};
		_last_surface_hit				 = {};
		_last_render_pick_request_id	 = 0;
		_next_pick_request_id			 = 0;
		_last_render_surface_request_id	 = 0;
		_next_surface_request_id		 = 0;
		_last_consumed_surface_result_id = 0;
		_surface_probe_is_material		 = false;
		_has_last_fit_bounds			 = false;
		_last_fit_bounds_min			 = vec3f_t::zero;
		_last_fit_bounds_max			 = vec3f_t::zero;
		_preview_environment_entity		 = NULL_ENTITY_ID;
		_preview_ground_entity			 = NULL_ENTITY_ID;
		_preview_spotlight_y			 = 5.0f;
		_preview_environment			 = editor_world_preview_environment_e::dark;
		_view_rotation					 = quat_t::identity;
		_tick_callback					 = nullptr;
		_tick_callback_user_data		 = nullptr;

		for (u32 i = 0; i < world_renderer_t::SNAPSHOT_SLOT_COUNT; ++i)
		{
			_box_pick_results[i].resize(0);
			_surface_results[i] = {};
		}

		_box_pick_seen_bits.resize(0);

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_object_id_readback_valid[i] = false;
			_readback_inv_view_proj[i]	 = mat4x4_t::identity;
			_readback_view_pos[i]		 = vec3f_t::zero;
		}

		_render_resolution = vec2u16_t::zero;
	}

	void editor_world_t::resize(vec2u16_t render_resolution)
	{
		cancel_gizmo_action();
		cancel_component_handle_action();

		_render_resolution = render_resolution;
		_world_renderer->resize(render_resolution);
		_render_context.resize(render_resolution);
		_world.get_screen().set_render_size(render_resolution);
		update_screen_camera();
		_pick_result.store(0, std::memory_order_relaxed);
		_box_pick_result_id.store(0, std::memory_order_relaxed);
		_surface_result_id.store(0, std::memory_order_relaxed);
		_last_render_pick_request_id	 = 0;
		_last_render_surface_request_id	 = 0;
		_last_consumed_surface_result_id = 0;
		_last_surface_hit				 = {};

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_object_id_readback_valid[i] = false;
			_readback_inv_view_proj[i]	 = mat4x4_t::identity;
			_readback_view_pos[i]		 = vec3f_t::zero;
		}
	}

	void editor_world_t::recreate_camera_entity()
	{
		SFG_ASSERT(_camera != nullptr);

		_camera->init(_world);
		_edit_context.set_editor_camera_entity(_camera->get_entity());
		_world.get_component_table<component_camera_t>().get_as<component_camera_t>(_camera->get_entity()).automatic = false;
		update_camera_control();
	}

	void editor_world_t::update_camera_control()
	{
		SFG_ASSERT(_camera != nullptr);

		_requested_camera_axis = editor_world_camera_axis_e::invalid;
		_camera->pass_input(_world, {.reset = true});

		ecs_component_table_t& disabled = _world.get_component_table<component_disabled_t>();
		const entity_id_t	   camera	= _camera->get_entity();

		if (is_editor_control_enabled())
			disabled.remove(camera);
		else
			disabled.add_or_get_as<component_disabled_t>(camera);
	}

	bool editor_world_t::is_editor_control_enabled() const
	{
		SFG_ASSERT(_camera != nullptr);

		const editor_play_session_t& session = editor_world_controller_t::get().get_play_session();

		return session.get_world() != _edit_context.get_world() || session.get_state() != editor_play_state_e::playing_game_controlled;
	}

	void editor_world_t::serialize_camera(nlohmann::json& out_json) const
	{
		SFG_ASSERT(_camera != nullptr);
		_camera->serialize(_world, out_json);
	}

	void editor_world_t::deserialize_camera(const nlohmann::json& in_json)
	{
		SFG_ASSERT(_camera != nullptr);
		_camera->deserialize(_world, in_json);
	}

	void editor_world_t::pass_camera_input(const editor_world_camera_input_t& input)
	{
		if (is_editor_control_enabled())
			_camera->pass_input(_world, input);
	}

	void editor_world_t::reset_camera_input()
	{
		pass_camera_input({.reset = true});
	}

	void editor_world_t::tick_camera(f32 dt_seconds)
	{
		consume_camera_axis_request();

		if (is_editor_control_enabled())
			_camera->tick(_world, dt_seconds);
	}

	void editor_world_t::consume_camera_axis_request()
	{
		const editor_world_camera_axis_e axis = std::exchange(_requested_camera_axis, editor_world_camera_axis_e::invalid);
		if (axis == editor_world_camera_axis_e::invalid)
			return;
		if (!is_editor_control_enabled())
			return;

		_input_controller.deactivate();
		_world.update_world_transforms();

		const vec3f_t					axes[]	  = {vec3f_t::right, vec3f_t::up, vec3f_t::forward, -vec3f_t::right, -vec3f_t::up, -vec3f_t::forward};
		const vec3f_t					direction = axes[static_cast<u8>(axis)];
		const vec3f_t					up		  = direction.y != 0.0f ? vec3f_t::forward * direction.y : vec3f_t::up;
		const quat_t					rotation  = quat_t::look_at(direction, vec3f_t::zero, up);
		const span_t<const entity_id_t> selected  = _edit_context.get_selected_entities();
		vec3f_t							point	  = _world.get_entity_pos_local(_camera->get_entity());
		f32								distance  = EDITOR_WORLD_CAMERA_AXIS_DEFAULT_DISTANCE;

		if (selected.size != 0)
		{
			const aabb_t			  bounds	  = editor_world_util_t::get_focus_bounds(_world, selected);
			const component_camera_t& camera	  = _world.get_component_table<component_camera_t>().get_as_const<component_camera_t>(_camera->get_entity());
			const vec3f_t			  extent	  = bounds.bounds_half_extent;
			const f32				  half_width  = vec3f_t::dot(vec3f_t::abs(rotation.get_right()), extent);
			const f32				  half_height = vec3f_t::dot(vec3f_t::abs(rotation.get_up()), extent);
			const f32				  half_depth  = vec3f_t::dot(vec3f_t::abs(direction), extent);
			const f32				  tangent	  = math::tan(camera.fov_degrees * DEG_2_RAD * 0.5f);
			const f32				  aspect	  = static_cast<f32>(_render_resolution.x) / static_cast<f32>(_render_resolution.y);

			point	 = (bounds.bounds_min + bounds.bounds_max) * 0.5f;
			distance = half_depth + math::max(half_height / tangent, half_width / (tangent * aspect)) * EDITOR_WORLD_CAMERA_AXIS_FOCUS_PADDING;
			distance = math::max(distance, half_depth + camera.near_plane + 0.1f);
		}

		_camera->focus_on(_world, point, rotation, distance);
	}

	void editor_world_t::align_camera_to_selection()
	{
		const entity_id_t anchor = _edit_context.get_entity_anchor();

		if (anchor == NULL_ENTITY_ID)
			return;

		_input_controller.deactivate();
		_world.update_world_transforms();
		_camera->set_transform(_world, _world.get_entity_pos_last_abs(anchor), _world.get_entity_rot_last_abs(anchor));
	}

	void editor_world_t::fit_camera_to_bounds(const aabb_t& bounds, bool immediate)
	{
		_last_fit_bounds_min = bounds.bounds_min;
		_last_fit_bounds_max = bounds.bounds_max;
		_has_last_fit_bounds = true;

		if (is_editor_control_enabled())
		{
			const f32 aspect = _render_resolution.y != 0 ? static_cast<f32>(_render_resolution.x) / static_cast<f32>(_render_resolution.y) : 1.0f;
			_camera->fit_to_bounds(_world, bounds, aspect, immediate);
		}
	}

	void editor_world_t::reset_camera(bool immediate)
	{
		if (!is_editor_control_enabled())
			return;

		_input_controller.deactivate();
		_requested_camera_axis = editor_world_camera_axis_e::invalid;

		const aabb_t bounds = _has_last_fit_bounds ? aabb_t(_last_fit_bounds_min, _last_fit_bounds_max) : aabb_t({-0.5f, 0.0f, -0.5f}, {0.5f, 1.0f, 0.5f});
		const f32	 aspect = _render_resolution.y != 0 ? static_cast<f32>(_render_resolution.x) / static_cast<f32>(_render_resolution.y) : 1.0f;

		_camera->reset_to_bounds(_world, bounds, aspect, immediate);
	}

	void editor_world_t::set_preview_environment(editor_world_preview_environment_e environment)
	{
		_preview_environment = environment;
		_edit_context.set_world_view(environment == editor_world_preview_environment_e::unlit ? editor_world_view_e::unlit : editor_world_view_e::lit);

		editor_preview_scene_t scene{
			.environment = _preview_environment_entity,
			.ground		 = _preview_ground_entity,
		};

		editor_world_util_t::apply_preview_environment(_world, scene, environment, _preview_spotlight_y);

		_preview_environment_entity = scene.environment;
		_preview_ground_entity		= scene.ground;
	}

	void editor_world_t::set_preview_spotlight_height(f32 spotlight_y)
	{
		_preview_spotlight_y = spotlight_y;

		const editor_preview_scene_t scene{
			.environment = _preview_environment_entity,
			.ground		 = _preview_ground_entity,
		};

		editor_world_util_t::update_preview_spotlight_height(_world, scene, spotlight_y);
	}

	void editor_world_t::set_gizmo_callbacks(const editor_gizmo_callbacks_t& callbacks)
	{
		cancel_gizmo_action();
		clear_gizmo_hover();
		cancel_component_handle_action();
		clear_component_handle_hover();

		_custom_gizmo	 = callbacks.get_target != nullptr;
		_gizmo_callbacks = _custom_gizmo ? callbacks : _entity_gizmo.get_callbacks();

		if (!_gizmo_callbacks.allow_scale && _edit_context.get_transform_control_type() == editor_transform_control_type_e::scale)
			_edit_context.set_transform_control_type(editor_transform_control_type_e::move);
	}

	bool editor_world_t::get_gizmo_input(editor_gizmo_input_t& input) const
	{
		if (is_placing() || !is_gizmo_editing_supported() || !is_editor_control_enabled() || _edit_context.is_game_view_enabled())
			return false;

		input.control_type = _edit_context.get_transform_control_type();
		input.locality	   = _edit_context.get_transform_locality();
		input.resolution   = _render_resolution;

		if (input.control_type == editor_transform_control_type_e::invalid || (input.control_type == editor_transform_control_type_e::scale && !_gizmo_callbacks.allow_scale))
			return false;

		const bool ctrl_pressed		= process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
		const bool snapping_default = _edit_context.get_transform_snapping() == editor_transform_snapping_e::default_;
		const bool snapping_active	= ctrl_pressed ? !snapping_default : snapping_default;

		if (snapping_active)
		{
			const editor_world_view_settings_t& settings = editor_settings_t::get().configurable.world_view_settings;
			input.snap_translate						 = settings.snap_translate;
			input.snap_rotate							 = settings.snap_rotate;
			input.snap_scale							 = settings.snap_scale * 0.01f;
		}

		return _gizmo_callbacks.get_target(_gizmo_callbacks.user_data, input.target);
	}

	void editor_world_t::build_camera_view(world_renderer_view_t& out_view) const
	{
		camera_override_t		request = {};
		world_renderer_camera_t pilot	= {};

		if (_sequence_controller.get_pilot_camera(request) && _world.get_camera_controller().resolve_view(request, pilot))
		{
			_world_renderer->build_render_view(pilot, _render_resolution, 1.0f, out_view);
			return;
		}

		const entity_id_t		camera_entity = _camera->get_entity();
		world_renderer_camera_t camera_view	  = {};
		vec3f_t					scale		  = vec3f_t::one;
		mat4x3_t				matrix		  = mat4x3_t::identity;

		_world.calculate_entity_abs_transform(camera_entity, camera_view.pos, camera_view.rot, scale, matrix);

		const component_camera_t& camera = _world.get_component_table(type_id_t<component_camera_t>::value).get_as_const<component_camera_t>(camera_entity);

		camera_view.prev_pos	= camera_view.pos;
		camera_view.prev_rot	= camera_view.rot;
		camera_view.near_plane	= camera.near_plane;
		camera_view.far_plane	= camera.far_plane;
		camera_view.fov_degrees = camera.fov_degrees;

		_world_renderer->build_render_view(camera_view, _render_resolution, 1.0f, out_view);
	}

	void editor_world_t::update_gizmo_hover(vec2f_t relative_position)
	{
		world_renderer_view_t view	= {};
		editor_gizmo_input_t  input = {.view = &view};

		if (get_gizmo_input(input))
		{
			build_camera_view(view);
			_gizmo.update_hover(input, relative_position);
		}
		else
			_gizmo.clear_hover();
	}

	void editor_world_t::clear_gizmo_hover()
	{
		_gizmo.clear_hover();
	}

	bool editor_world_t::begin_gizmo_action(vec2f_t relative_position)
	{
		world_renderer_view_t view	= {};
		editor_gizmo_input_t  input = {.view = &view};

		if (!get_gizmo_input(input))
			return false;

		build_camera_view(view);

		return _gizmo.begin_action(input, _gizmo_callbacks, relative_position);
	}

	void editor_world_t::update_gizmo_action(vec2f_t relative_position)
	{
		world_renderer_view_t view	= {};
		editor_gizmo_input_t  input = {.view = &view};

		if (!get_gizmo_input(input))
		{
			_gizmo.cancel_action();
			return;
		}

		build_camera_view(view);
		_gizmo.update_action(input, relative_position);
	}

	void editor_world_t::end_gizmo_action()
	{
		editor_gizmo_input_t input = {};

		if (get_gizmo_input(input))
			_gizmo.end_action(input);
		else
			_gizmo.cancel_action();
	}

	void editor_world_t::cancel_gizmo_action()
	{
		_gizmo.cancel_action();
	}

	void editor_world_t::update_component_handle_hover(vec2f_t relative_position)
	{
		if (_custom_gizmo || !is_editor_control_enabled() || _edit_context.is_game_view_enabled() || _edit_context.get_edit_type() != editor_world_edit_type_e::full_control || _render_resolution.x == 0 || _render_resolution.y == 0)
		{
			_component_handles.clear_hover();
			return;
		}

		world_renderer_view_t view = {};

		build_camera_view(view);
		_component_handles.update_hover(view, _render_resolution, relative_position);
	}

	void editor_world_t::clear_component_handle_hover()
	{
		_component_handles.clear_hover();
	}

	bool editor_world_t::begin_component_handle_action(vec2f_t relative_position)
	{
		if (_custom_gizmo || !is_editor_control_enabled() || _edit_context.is_game_view_enabled() || _edit_context.get_edit_type() != editor_world_edit_type_e::full_control || _render_resolution.x == 0 || _render_resolution.y == 0)
			return false;

		world_renderer_view_t view = {};

		build_camera_view(view);
		return _component_handles.begin_action(view, _render_resolution, relative_position);
	}

	void editor_world_t::update_component_handle_action(vec2f_t relative_position)
	{
		if (_custom_gizmo || !is_editor_control_enabled() || _edit_context.is_game_view_enabled() || _edit_context.get_edit_type() != editor_world_edit_type_e::full_control || _render_resolution.x == 0 || _render_resolution.y == 0)
		{
			_component_handles.cancel_action();
			return;
		}

		world_renderer_view_t view = {};

		build_camera_view(view);
		_component_handles.update_action(view, _render_resolution, relative_position);
	}

	void editor_world_t::end_component_handle_action()
	{
		_component_handles.end_action();
	}

	void editor_world_t::cancel_component_handle_action()
	{
		_component_handles.cancel_action();
	}

	void editor_world_t::request_entity_pick(vec2f_t relative_position, bool incremental_selection)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_edit_context.get_edit_type() != editor_world_edit_type_e::full_control || !is_editor_control_enabled())
			return;

		++_next_pick_request_id;

		if (_next_pick_request_id == 0)
			++_next_pick_request_id;

		_pending_pick_request = {
			.relative_position	   = relative_position,
			.box_end_position	   = relative_position,
			.id					   = _next_pick_request_id,
			.incremental_selection = incremental_selection,
			.is_box				   = false,
		};
	}

	void editor_world_t::request_box_pick(vec2f_t start_relative, vec2f_t end_relative, bool incremental_selection)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_edit_context.get_edit_type() != editor_world_edit_type_e::full_control || !is_editor_control_enabled())
			return;

		++_next_pick_request_id;

		if (_next_pick_request_id == 0)
			++_next_pick_request_id;

		const vec2f_t clamped_start = {math::clamp(start_relative.x, 0.0f, 1.0f), math::clamp(start_relative.y, 0.0f, 1.0f)};
		const vec2f_t clamped_end	= {math::clamp(end_relative.x, 0.0f, 1.0f), math::clamp(end_relative.y, 0.0f, 1.0f)};

		_pending_pick_request = {
			.relative_position	   = {math::min(clamped_start.x, clamped_end.x), math::min(clamped_start.y, clamped_end.y)},
			.box_end_position	   = {math::max(clamped_start.x, clamped_end.x), math::max(clamped_start.y, clamped_end.y)},
			.id					   = _next_pick_request_id,
			.incremental_selection = incremental_selection,
			.is_box				   = true,
		};
	}

	void editor_world_t::set_surface_probe(vec2f_t relative_position, bool active, bool is_material_payload)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (!active || _edit_context.get_edit_type() != editor_world_edit_type_e::full_control || !is_editor_control_enabled())
		{
			clear_surface_probe();
			return;
		}

		if (_pending_asset_drop.active)
			return;

		++_next_surface_request_id;

		if (_next_surface_request_id == 0)
			++_next_surface_request_id;

		_pending_surface_request = {
			.relative_position = {math::clamp(relative_position.x, 0.0f, 1.0f), math::clamp(relative_position.y, 0.0f, 1.0f)},
			.id				   = _next_surface_request_id,
			.active			   = true,
		};
		_surface_probe_is_material = is_material_payload;
	}

	void editor_world_t::clear_surface_probe()
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (!_pending_asset_drop.active)
			_pending_surface_request.active = false;

		_last_surface_hit		   = {};
		_surface_probe_is_material = false;
	}

	bool editor_world_t::resolve_placement(vec2f_t relative_position, editor_placement_t& placement) const
	{
		const editor_world_surface_hit_t hit = _last_surface_hit.valid ? _last_surface_hit : resolve_fallback_surface_hit(relative_position);

		if (!hit.valid)
			return false;

		placement = _placement.resolve(hit, _placement.settings(_edit_context));
		return true;
	}

	void editor_world_t::end_asset_placement()
	{
		_pending_asset_drop.repeat = false;
		_placement.preview_asset(NULL_SID);

		if (!_pending_asset_drop.active)
			_pending_asset_drop.asset_guids.resize(0);

		clear_surface_probe();
	}

	bool editor_world_t::request_asset_drop(const editor_payload_t& payload, vec2f_t relative_position)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (payload.user_ptr == nullptr || (payload.type != editor_payload_type_e::asset && payload.type != editor_payload_type_e::asset_multi))
			return false;

		if (_pending_asset_drop.active || _edit_context.get_edit_type() != editor_world_edit_type_e::full_control || !is_editor_control_enabled())
			return false;

		_pending_asset_drop.asset_guids.resize(0);

		if (payload.type == editor_payload_type_e::asset)
			_pending_asset_drop.asset_guids.push_back(*static_cast<const sid_t*>(payload.user_ptr));
		else
		{
			const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(payload.user_ptr);
			_pending_asset_drop.asset_guids.reserve(guids.size());

			for (const sid_t guid : guids)
				_pending_asset_drop.asset_guids.push_back(guid);
		}

		if (_pending_asset_drop.asset_guids.empty())
			return false;

		const bool material = editor_asset_spawn_t::is_material_payload(payload);

		if (!material)
			_blockout_tool.set_mode(editor_blockout_tool_mode_e::select_edit);

		_pending_asset_drop.repeat = !material;
		_placement.preview_asset(material ? NULL_SID : _pending_asset_drop.asset_guids.front());

		if (!material)
			_input_controller.show_toast("Click to place again  |  R align  |  Alt+wheel rotate  |  Esc exit", 2.5f);

		return repeat_asset_drop(relative_position);
	}

	bool editor_world_t::repeat_asset_drop(vec2f_t relative_position)
	{
		if (_pending_asset_drop.active || _pending_asset_drop.asset_guids.empty())
			return false;

		_pending_asset_drop.settings = _placement.settings(_edit_context);
		++_next_surface_request_id;

		if (_next_surface_request_id == 0)
			++_next_surface_request_id;

		const vec2f_t clamped = {math::clamp(relative_position.x, 0.0f, 1.0f), math::clamp(relative_position.y, 0.0f, 1.0f)};

		_pending_surface_request = {
			.relative_position = clamped,
			.id				   = _next_surface_request_id,
			.active			   = true,
		};

		_pending_asset_drop.relative_position = clamped;
		_pending_asset_drop.request_id		  = _next_surface_request_id;
		_pending_asset_drop.wait_frames		  = 0;
		_pending_asset_drop.active			  = true;
		_surface_probe_is_material			  = !_pending_asset_drop.repeat;
		return true;
	}

	bool editor_world_t::get_camera_ray(vec2f_t relative_position, physics_raycast_t& out_ray) const
	{
		SFG_ASSERT(_camera != nullptr);

		world_renderer_view_t view = {};

		build_camera_view(view);

		world_ray_t ray = {};

		if (!world_screen_t::relative_position_to_world_ray(view.inv_view_proj, relative_position, ray))
			return false;

		out_ray = {.origin = ray.origin, .direction = ray.direction, .distance = view.far_plane};

		return true;
	}

	void editor_world_t::consume_entity_pick_result()
	{
		if (_pending_pick_request.id != 0 && _pending_pick_request.is_box)
		{
			const u32 result_id = _box_pick_result_id.load(std::memory_order_acquire);

			if (result_id != _pending_pick_request.id)
				return;

			const bool					 incremental_selection = _pending_pick_request.incremental_selection;
			const vector_t<entity_id_t>& box_entities		   = _box_pick_results[result_id % world_renderer_t::SNAPSHOT_SLOT_COUNT];
			_pending_pick_request							   = {};

			frame_vector_t<entity_id_t> selection = {};

			if (incremental_selection)
			{
				const span_t<const entity_id_t> selected = _edit_context.get_selected_entities();
				selection.reserve(selected.size + box_entities.size());

				for (size_t i = 0; i < selected.size; ++i)
					selection.push_back(selected.data[i]);

				for (const entity_id_t entity : box_entities)
				{
					if (entity == NULL_ENTITY_ID || !_world.is_alive(entity) || _edit_context.is_entity_locked(_world, entity))
						continue;

					if (std::find(selection.begin(), selection.end(), entity) == selection.end())
						selection.push_back(entity);
				}
			}
			else
			{
				selection.reserve(box_entities.size());

				for (const entity_id_t entity : box_entities)
				{
					if (entity != NULL_ENTITY_ID && _world.is_alive(entity) && !_edit_context.is_entity_locked(_world, entity))
						selection.push_back(entity);
				}
			}

			if (selection.empty())
			{
				_edit_context.clear_entity_selection();
				return;
			}

			_edit_context.issue_entity_selection({.data = selection.data(), .size = selection.size()}, selection.back());
			return;
		}

		const u64 packed_result = _pick_result.exchange(0, std::memory_order_acquire);

		if (packed_result == 0)
			return;

		const u32 request_id = static_cast<u32>(packed_result >> EDITOR_WORLD_PICK_RESULT_REQUEST_SHIFT);

		if (request_id != _pending_pick_request.id)
			return;

		entity_id_t entity = static_cast<entity_id_t>(packed_result);

		if (entity != NULL_ENTITY_ID && (!_world.is_alive(entity) || _edit_context.is_entity_locked(_world, entity)))
			entity = NULL_ENTITY_ID;

		const bool incremental_selection = _pending_pick_request.incremental_selection;
		_pending_pick_request			 = {};

		if (entity == NULL_ENTITY_ID)
		{
			_edit_context.clear_entity_selection();
			return;
		}

		if (!incremental_selection)
		{
			_edit_context.issue_entity_selection({.data = &entity, .size = 1}, entity);
			return;
		}

		const span_t<const entity_id_t> selected  = _edit_context.get_selected_entities();
		frame_vector_t<entity_id_t>		selection = {};
		selection.reserve(selected.size + 1);

		for (size_t i = 0; i < selected.size; ++i)
			selection.push_back(selected.data[i]);

		auto it = std::find(selection.begin(), selection.end(), entity);

		if (it == selection.end())
			selection.push_back(entity);
		else
			selection.erase(it);

		_edit_context.issue_entity_selection({.data = selection.data(), .size = selection.size()}, selection.empty() ? NULL_ENTITY_ID : entity);
	}

	void editor_world_t::consume_surface_result()
	{
		const u32 result_id = _surface_result_id.load(std::memory_order_acquire);

		if (result_id != 0 && result_id != _last_consumed_surface_result_id)
		{
			_last_surface_hit				 = _surface_results[result_id % world_renderer_t::SNAPSHOT_SLOT_COUNT];
			_last_consumed_surface_result_id = result_id;
		}

		if (!_pending_asset_drop.active)
			return;

		if (result_id == _pending_asset_drop.request_id)
		{
			execute_asset_drop(_last_surface_hit);
			return;
		}

		++_pending_asset_drop.wait_frames;

		if (_pending_asset_drop.wait_frames >= EDITOR_WORLD_DROP_MAX_WAIT_FRAMES)
			execute_asset_drop(resolve_fallback_surface_hit(_pending_asset_drop.relative_position));
	}

	void editor_world_t::execute_asset_drop(const editor_world_surface_hit_t& hit)
	{
		const editor_world_surface_hit_t resolved_hit = hit.valid ? hit : resolve_fallback_surface_hit(_pending_asset_drop.relative_position);

		const editor_placement_t placement = _placement.resolve(resolved_hit, _pending_asset_drop.settings);
		_pending_asset_drop.active		   = false;
		_pending_asset_drop.request_id	   = 0;
		_pending_asset_drop.wait_frames	   = 0;
		_pending_surface_request.active	   = false;
		_last_surface_hit				   = resolved_hit;

		if (!resolved_hit.valid)
		{
			end_asset_placement();
			return;
		}

		const span_t<const sid_t> assets = {.data = _pending_asset_drop.asset_guids.data(), .size = _pending_asset_drop.asset_guids.size()};

		const bool placed = editor_asset_spawn_t::spawn_from_assets(assets,
																	{
																		.placement			  = &placement,
																		.world				  = _edit_context.get_world(),
																		.parent				  = NULL_ENTITY_ID,
																		.target_entity		  = resolved_hit.entity_id,
																		.target_material_slot = resolved_hit.material_slot,
																	});

		if (!placed || !_pending_asset_drop.repeat)
			end_asset_placement();
	}

	editor_world_surface_hit_t editor_world_t::resolve_fallback_surface_hit(vec2f_t relative_position) const
	{
		editor_world_surface_hit_t hit = {};
		physics_raycast_t		   ray = {};

		if (!get_camera_ray(relative_position, ray))
			return hit;

		resolve_ray_ground_fallback({.origin = ray.origin, .direction = ray.direction}, hit.world_position, hit.world_normal);
		hit.valid		= true;
		hit.hit_surface = false;
		return hit;
	}

	void editor_world_t::collect_box_pick_entities(u8 frame_index, vec2f_t start_relative, vec2f_t end_relative, vector_t<entity_id_t>& out_entities)
	{
		out_entities.resize(0);

		const vec2u16_t size = _render_context.get_size();

		if (size.x == 0 || size.y == 0 || _box_pick_seen_bits.empty())
			return;

		const u16 min_x = start_relative.x >= 1.0f ? static_cast<u16>(size.x - 1) : static_cast<u16>(start_relative.x * static_cast<f32>(size.x));
		const u16 min_y = start_relative.y >= 1.0f ? static_cast<u16>(size.y - 1) : static_cast<u16>(start_relative.y * static_cast<f32>(size.y));
		const u16 max_x = end_relative.x >= 1.0f ? static_cast<u16>(size.x - 1) : static_cast<u16>(end_relative.x * static_cast<f32>(size.x));
		const u16 max_y = end_relative.y >= 1.0f ? static_cast<u16>(size.y - 1) : static_cast<u16>(end_relative.y * static_cast<f32>(size.y));

		u32 prev_raw = NULL_ENTITY_ID;

		for (u16 y = min_y; y <= max_y; ++y)
		{
			for (u16 x = min_x; x <= max_x; ++x)
			{
				entity_id_t entity = NULL_ENTITY_ID;
				u8			slot   = 0;
				_render_context.get_object_id_and_slot(frame_index, {x, y}, entity, slot);

				if (entity == NULL_ENTITY_ID || entity == prev_raw || entity >= ECS_MAX_ENTITIES)
					continue;

				prev_raw = entity;

				const u32 word_index = entity >> 6u;
				const u64 bit_mask	 = 1ull << (entity & 63u);

				if ((_box_pick_seen_bits[word_index] & bit_mask) != 0)
					continue;

				_box_pick_seen_bits[word_index] |= bit_mask;
				out_entities.push_back(entity);
			}
		}

		for (const entity_id_t entity : out_entities)
			_box_pick_seen_bits[entity >> 6u] = 0ull;
	}

	editor_world_surface_hit_t editor_world_t::sample_surface(u8 frame_index, vec2f_t relative_position) const
	{
		editor_world_surface_hit_t hit	= {};
		const vec2u16_t			   size = _render_context.get_size();

		if (size.x == 0 || size.y == 0)
			return hit;

		const u16 px = relative_position.x >= 1.0f ? static_cast<u16>(size.x - 1) : static_cast<u16>(relative_position.x * static_cast<f32>(size.x));
		const u16 py = relative_position.y >= 1.0f ? static_cast<u16>(size.y - 1) : static_cast<u16>(relative_position.y * static_cast<f32>(size.y));

		_render_context.get_object_id_and_slot(frame_index, {px, py}, hit.entity_id, hit.material_slot);

		const f32		depth  = _render_context.get_depth(frame_index, {px, py});
		const mat4x4_t& inv_vp = _readback_inv_view_proj[frame_index];
		const f32		inv_w  = 1.0f / static_cast<f32>(size.x);
		const f32		inv_h  = 1.0f / static_cast<f32>(size.y);
		const vec2f_t	center = {(static_cast<f32>(px) + 0.5f) * inv_w, (static_cast<f32>(py) + 0.5f) * inv_h};

		if (depth > EDITOR_WORLD_SURFACE_DEPTH_EPSILON && world_screen_t::relative_position_to_world_position(inv_vp, center, depth, hit.world_position))
		{
			hit.valid		 = true;
			hit.hit_surface	 = true;
			hit.world_normal = vec3f_t::up;

			// reconstruct surface normal from nearest depth neighbors to avoid silhouette artifacts
			f32	 best_dx_diff = 1.0e9f;
			f32	 best_dx_val  = 0.0f;
			u16	 best_dx_px	  = px;
			bool has_dx		  = false;
			bool dx_right	  = true;

			if (px + 1 < size.x)
			{
				const f32 d = _render_context.get_depth(frame_index, {static_cast<u16>(px + 1), py});

				if (d > EDITOR_WORLD_SURFACE_DEPTH_EPSILON)
				{
					best_dx_diff = math::abs(d - depth);
					best_dx_val	 = d;
					best_dx_px	 = static_cast<u16>(px + 1);
					has_dx		 = true;
					dx_right	 = true;
				}
			}

			if (px > 0)
			{
				const f32 d	   = _render_context.get_depth(frame_index, {static_cast<u16>(px - 1), py});
				const f32 diff = math::abs(d - depth);

				if (d > EDITOR_WORLD_SURFACE_DEPTH_EPSILON && diff < best_dx_diff)
				{
					best_dx_val = d;
					best_dx_px	= static_cast<u16>(px - 1);
					has_dx		= true;
					dx_right	= false;
				}
			}

			f32	 best_dy_diff = 1.0e9f;
			f32	 best_dy_val  = 0.0f;
			u16	 best_dy_py	  = py;
			bool has_dy		  = false;
			bool dy_down	  = true;

			if (py + 1 < size.y)
			{
				const f32 d = _render_context.get_depth(frame_index, {px, static_cast<u16>(py + 1)});

				if (d > EDITOR_WORLD_SURFACE_DEPTH_EPSILON)
				{
					best_dy_diff = math::abs(d - depth);
					best_dy_val	 = d;
					best_dy_py	 = static_cast<u16>(py + 1);
					has_dy		 = true;
					dy_down		 = true;
				}
			}

			if (py > 0)
			{
				const f32 d	   = _render_context.get_depth(frame_index, {px, static_cast<u16>(py - 1)});
				const f32 diff = math::abs(d - depth);

				if (d > EDITOR_WORLD_SURFACE_DEPTH_EPSILON && diff < best_dy_diff)
				{
					best_dy_val = d;
					best_dy_py	= static_cast<u16>(py - 1);
					has_dy		= true;
					dy_down		= false;
				}
			}

			if (has_dx && has_dy)
			{
				vec3f_t pos_x = vec3f_t::zero;
				vec3f_t pos_y = vec3f_t::zero;

				const bool valid_x = world_screen_t::relative_position_to_world_position(inv_vp, {(static_cast<f32>(best_dx_px) + 0.5f) * inv_w, center.y}, best_dx_val, pos_x);
				const bool valid_y = world_screen_t::relative_position_to_world_position(inv_vp, {center.x, (static_cast<f32>(best_dy_py) + 0.5f) * inv_h}, best_dy_val, pos_y);

				if (valid_x && valid_y)
				{
					const vec3f_t tangent_x = dx_right ? (pos_x - hit.world_position) : (hit.world_position - pos_x);
					const vec3f_t tangent_y = dy_down ? (pos_y - hit.world_position) : (hit.world_position - pos_y);
					vec3f_t		  normal	= vec3f_t::cross(tangent_x, tangent_y);

					if (normal.magnitude_sqr() > MATH_EPS * MATH_EPS)
					{
						normal.normalize();

						if (vec3f_t::dot(normal, _readback_view_pos[frame_index] - hit.world_position) < 0.0f)
							normal = -normal;

						hit.world_normal = normal;
					}
				}
			}

			return hit;
		}

		world_ray_t ray = {};

		if (world_screen_t::relative_position_to_world_ray(inv_vp, relative_position, ray))
		{
			resolve_ray_ground_fallback(ray, hit.world_position, hit.world_normal);
			hit.valid		= true;
			hit.hit_surface = false;
		}

		return hit;
	}

	void editor_world_t::reset_input()
	{
		_input_controller.deactivate();
		clear_gizmo_hover();

		_pending_pick_request	 = {};
		_pending_surface_request = {};
		_pending_asset_drop.asset_guids.resize(0);
		_pending_asset_drop.repeat = false;
		_placement.preview_asset(NULL_SID);
		_pending_asset_drop.active		 = false;
		_pending_asset_drop.request_id	 = 0;
		_pending_asset_drop.wait_frames	 = 0;
		_last_surface_hit				 = {};
		_surface_probe_is_material		 = false;
		_last_render_pick_request_id	 = 0;
		_last_render_surface_request_id	 = 0;
		_last_consumed_surface_result_id = 0;
		_pick_result.store(0, std::memory_order_relaxed);
		_box_pick_result_id.store(0, std::memory_order_relaxed);
		_surface_result_id.store(0, std::memory_order_relaxed);

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_object_id_readback_valid[i] = false;
			_readback_inv_view_proj[i]	 = mat4x4_t::identity;
			_readback_view_pos[i]		 = vec3f_t::zero;
		}
	}

	void editor_world_t::begin_frame()
	{
		consume_entity_pick_result();
		consume_surface_result();
		_world.get_debug_draw().begin_frame();
	}

	void editor_world_t::invoke_tick_callback(f32 delta_time)
	{
		if (_tick_callback != nullptr)
			_tick_callback(_world, delta_time, _tick_callback_user_data);
	}

	void editor_world_t::draw_debug()
	{
		if (_world.get_stats_debug_type() != world_stats_debug_type_e::none)
			_world.draw_stats(TO_SIDC("editor/templates/fonts/IBMPlexMono-Regular.ttf"));

		if (_edit_context.is_game_view_enabled())
			return;

		if (_edit_context.is_physics_debug_enabled() && _world.get_physics().is_init())
			_world.get_physics().draw_debug(_world.get_debug_draw());

		if (_gizmo.is_action_active())
		{
			const vec4f_t& color = editor_theme_t::get().color_accent2;

			_gizmo.draw_action_visualization(_world.get_debug_draw(), {color.x, color.y, color.z, color.w}, color_t::white, editor_theme_t::get().text_small_px_size * 1.5f);
		}

		const span_t<const entity_id_t> selected			 = _edit_context.get_selected_entities();
		const entity_id_t				editor_camera_entity = _edit_context.get_editor_camera_entity();

		if (is_editor_control_enabled() && !is_placing() && selected.size != 0)
		{
			editor_world_util_t::draw_selection_gizmos(_world, selected, _render_resolution);

			if (!_custom_gizmo && _edit_context.get_edit_type() == editor_world_edit_type_e::full_control && selected.size == 1 && _render_resolution.x != 0 && _render_resolution.y != 0)
			{
				world_renderer_view_t view = {};

				build_camera_view(view);
				_component_handles.draw_debug(view, _render_resolution);
			}
		}

		if (_edit_context.is_bounding_boxes_enabled())
			editor_world_util_t::draw_bounding_boxes(_world, editor_camera_entity);

		if (is_editor_control_enabled() && _edit_context.get_edit_type() == editor_world_edit_type_e::full_control)
			_sequence_controller.draw_viewport_debug(selected);

		if (is_editor_control_enabled() && _edit_context.get_edit_type() == editor_world_edit_type_e::full_control && _render_resolution.x != 0 && _render_resolution.y != 0)
		{
			world_renderer_view_t blockout_view = {};

			build_camera_view(blockout_view);
			_blockout_tool.draw_debug(blockout_view, _render_resolution);
		}

		if (is_editor_control_enabled() && _pending_surface_request.active && _last_surface_hit.valid && _placement.has_asset())
			_placement.draw(_world.get_debug_draw(), _placement.resolve(_last_surface_hit, _placement.settings(_edit_context)));

		if (is_editor_control_enabled() && _pending_surface_request.active && _last_surface_hit.valid && _surface_probe_is_material)
		{
			world_debug_draw_t&	  debug_draw = _world.get_debug_draw();
			const editor_theme_t& theme		 = editor_theme_t::get();
			const vec4f_t&		  accent	 = _last_surface_hit.hit_surface ? theme.color_accent2 : theme.color_accent1;
			const color_t		  ring_color = {accent.x, accent.y, accent.z, accent.w};

			debug_draw.draw_circle(_last_surface_hit.world_position, EDITOR_WORLD_SURFACE_PREVIEW_RADIUS, _last_surface_hit.world_normal, ring_color, 2.0f, debug_draw_depth_e::always_visible, 24);

			debug_draw.draw_arrow(_last_surface_hit.world_position, _last_surface_hit.world_position + _last_surface_hit.world_normal * EDITOR_WORLD_SURFACE_PREVIEW_ARROW_LENGTH, ring_color, 0.1f, 0.04f, 2.0f, debug_draw_depth_e::always_visible);

			u8	 resolved_slot = 0;
			bool uses_slot	   = false;

			if (editor_asset_spawn_t::resolve_material_assignment_slot(_edit_context.get_world(), _last_surface_hit.entity_id, _last_surface_hit.material_slot, resolved_slot, uses_slot))
			{
				const char* entity_name = _world.get_entity_name(_last_surface_hit.entity_id);
				char		label[128]	= {};
				char*		cur			= label;
				char*		end			= label + sizeof(label);

				char_util::append(cur, end, "Assign to ");
				char_util::append(cur, end, entity_name != nullptr ? entity_name : "Entity");

				if (uses_slot)
				{
					char_util::append(cur, end, " [Slot ");
					char_util::append_u64(cur, end, resolved_slot);
					char_util::append(cur, end, "]");
				}

				debug_draw.draw_text_3d(_last_surface_hit.world_position, label, color_t::white, theme.text_small_px_size * 1.35f, debug_draw_depth_e::always_visible, debug_draw_text_alignment_e::bottom_center, {0.0f, -10.0f});
			}
		}
	}

	void editor_world_t::update_world_transforms()
	{
		_world.update_world_transforms();
		sync_blockouts();
		update_screen_camera();
	}

	void editor_world_t::sync_blockouts()
	{
		if (is_editor_control_enabled())
			_blockout_controller.sync(_world, _component_handles.is_action_active() || _gizmo.is_action_active(), &_edit_context);
	}

	bool editor_world_t::resolve_camera_view(world_renderer_camera_t& camera)
	{
		if (!is_editor_control_enabled())
			return _world.refresh_main_camera(camera);

		camera_override_t request = {};

		if (_sequence_controller.get_pilot_camera(request) && _world.refresh_main_camera(camera, &request))
			return true;

		request = {.to = _camera->get_entity(), .mode = camera_override_mode_e::cut};

		return _world.refresh_main_camera(camera, &request);
	}

	void editor_world_t::update_screen_camera()
	{
		world_renderer_camera_t camera = {};
		world_screen_t&			screen = _world.get_screen();

		if (!resolve_camera_view(camera))
		{
			screen.clear_camera();
			return;
		}

		world_renderer_view_t view = {};

		_world_renderer->build_render_view(camera, screen.get_render_size(), 1.0f, view);
		screen.update_camera(view);
	}

	void editor_world_t::produce_snapshot(const world_renderer_snapshot_timing_t& timing)
	{
		world_renderer_camera_t camera = {};
		resolve_camera_view(camera);
		const u8 snapshot_slot = _world_renderer->produce_snapshot(_world, engine_runtime_t::get().get_project_settings(), timing, camera);

		editor_world_snapshot_data_t&	data			= _snapshot_slots[snapshot_slot];
		const span_t<const entity_id_t> selected		= is_editor_control_enabled() ? _edit_context.get_selected_entities() : span_t<const entity_id_t>{};
		const ecs_component_table_t&	hierarchy_table = _world.get_component_table(type_id_t<component_hierarchy_t>::value);

		_view_rotation = camera.rot;

		for (const editor_world_icon_t& icon : data.icons)
			render_resources_t::get().release_texture(icon.texture);

		data.icons.resize(0);

		const bool game_view = _edit_context.is_game_view_enabled();

		if (is_editor_control_enabled() && !game_view)
			editor_world_util_t::collect_component_icons(_world, _edit_context.get_editor_camera_entity(), data);

		data.pick_request	 = _pending_pick_request;
		data.surface_request = _pending_surface_request;

		data.grid = {
			.scale	 = editor_settings_t::get().configurable.world_view_settings.grid_scale,
			.enabled = !game_view && _edit_context.is_grid_enabled(),
		};

		data.gizmo		= {};
		data.snap_grid	= {};
		data.world_view = _edit_context.get_world_view();

		editor_gizmo_input_t gizmo_input = {};

		if (!game_view && get_gizmo_input(gizmo_input))
		{
			data.snap_grid = _gizmo.get_snap_grid();

			const editor_gizmo_target_t& target = gizmo_input.target;
			const bool					 local	= gizmo_input.locality == editor_transform_locality_e::local;

			data.gizmo = {
				.prev_rotation = local ? target.prev_rotation : quat_t::identity,
				.rotation	   = local ? target.rotation : quat_t::identity,
				.prev_position = target.prev_position,
				.position	   = target.position,
				.control_type  = gizmo_input.control_type,
				.hovered_axis  = _gizmo.get_hovered_axis(),
				.active_axis   = _gizmo.get_active_axis(),
			};
		}

		data.selected_entities.resize(0);

		if (!game_view)
		{
			data.selected_entities.reserve(selected.size);

			for (size_t i = 0; i < selected.size; ++i)
				data.selected_entities.push_back(selected.data[i]);

			for (size_t i = 0; i < data.selected_entities.size(); ++i)
			{
				const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(data.selected_entities[i]);
				entity_id_t					 child	   = hierarchy.first_child;

				while (child != NULL_ENTITY_ID)
				{
					if (std::find(data.selected_entities.begin(), data.selected_entities.end(), child) == data.selected_entities.end())
						data.selected_entities.push_back(child);

					const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);

					child = child_hierarchy.next_sibling;
				}
			}
		}

		for (const editor_world_icon_t& icon : data.icons)
			render_resources_t::get().retain_texture(icon.texture);

		_world_renderer->publish_snapshot();
	}

	void editor_world_t::render(f32 interpolation_alpha, u8 frame_index, gpu_index_t global_cbv_index, gfx_handle_t global_layout)
	{
		const editor_world_snapshot_data_t& data = _snapshot_slots[_world_renderer->get_render_snapshot_slot()];

		if (_object_id_readback_valid[frame_index] && data.pick_request.id != 0 && data.pick_request.id != _last_render_pick_request_id)
		{
			if (data.pick_request.is_box)
			{
				const u32 slot = data.pick_request.id % world_renderer_t::SNAPSHOT_SLOT_COUNT;
				collect_box_pick_entities(frame_index, data.pick_request.relative_position, data.pick_request.box_end_position, _box_pick_results[slot]);
				_box_pick_result_id.store(data.pick_request.id, std::memory_order_release);
			}
			else
			{
				const vec2u16_t size = _render_context.get_size();

				const vec2u16_t pixel = {
					data.pick_request.relative_position.x >= 1.0f ? static_cast<u16>(size.x - 1) : static_cast<u16>(data.pick_request.relative_position.x * size.x),
					data.pick_request.relative_position.y >= 1.0f ? static_cast<u16>(size.y - 1) : static_cast<u16>(data.pick_request.relative_position.y * size.y),
				};

				const entity_id_t entity		= _render_context.get_object_id(frame_index, pixel);
				const u64		  packed_result = static_cast<u64>(data.pick_request.id) << EDITOR_WORLD_PICK_RESULT_REQUEST_SHIFT | entity;

				_pick_result.store(packed_result, std::memory_order_release);
			}

			_last_render_pick_request_id = data.pick_request.id;
		}

		if (_object_id_readback_valid[frame_index] && data.surface_request.active && data.surface_request.id != 0 && data.surface_request.id != _last_render_surface_request_id)
		{
			const u32 slot		   = data.surface_request.id % world_renderer_t::SNAPSHOT_SLOT_COUNT;
			_surface_results[slot] = sample_surface(frame_index, data.surface_request.relative_position);
			_surface_result_id.store(data.surface_request.id, std::memory_order_release);
			_last_render_surface_request_id = data.surface_request.id;
		}

		_world_renderer->render_scene(interpolation_alpha, frame_index, global_cbv_index, global_layout);
		_world_renderer->render_post_process(frame_index, global_cbv_index, global_layout);
		_world_renderer->render_finalize(frame_index, global_cbv_index, global_layout);
		editor_world_rendering_t::render_world(_render_context, *_world_renderer, data, interpolation_alpha, frame_index, global_cbv_index, global_layout);

		const world_renderer_view_t& rendered_view = _world_renderer->get_render_view(frame_index);
		_readback_inv_view_proj[frame_index]	   = rendered_view.inv_view_proj;
		_readback_view_pos[frame_index]			   = rendered_view.pos;
		_object_id_readback_valid[frame_index]	   = !_world_renderer->get_depth_texture(frame_index).is_null();
	}
}
