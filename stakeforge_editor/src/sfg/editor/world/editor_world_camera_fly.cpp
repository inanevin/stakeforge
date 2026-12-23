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

#include "editor/world/editor_world_camera_fly.hpp"
#include "editor/editor_settings.hpp"
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define EDITOR_WORLD_CAMERA_FLY_MOUSE_SENSITIVITY 0.2f
#define EDITOR_WORLD_CAMERA_FLY_PAN_SENSITIVITY	  0.00075f

	void editor_world_camera_fly_t::init(world_t& world)
	{
		_camera_entity = world.create_entity("editor camera");
		world.set_entity_pos_local(_camera_entity, vec3f_t(0.0f, 0.0f, 2.5f));

		component_camera_t& camera = world.get_component_table(type_id_t<component_camera_t>::value).add_or_get_as<component_camera_t>(_camera_entity);
		camera.priority			   = -1;
		camera.near_plane		   = 0.05f;
		world.get_component_table(type_id_t<component_post_process_t>::value).add_or_get_as<component_post_process_t>(_camera_entity);

		world.get_component_table(type_id_t<component_no_serialize_t>::value).add(_camera_entity);

		const vec3f_t euler	   = quat_t::to_euler(world.get_entity_rot_local(_camera_entity));
		_camera_pitch_degrees  = euler.x;
		_camera_yaw_degrees	   = euler.y;
		_move_speed_multiplier = 1.0f;
	}

	void editor_world_camera_fly_t::uninit(world_t& world)
	{
		cancel_focus();
		world.destroy_entity(_camera_entity);

		_camera_entity		   = NULL_ENTITY_ID;
		_camera_roll_degrees   = 0.0f;
		_direction_input	   = vec3f_t::zero;
		_mouse_delta		   = vec2f_t::zero;
		_pan_delta			   = vec2f_t::zero;
		_wheel_delta		   = 0.0f;
		_camera_yaw_degrees	   = 0.0f;
		_camera_pitch_degrees  = 0.0f;
		_move_speed_multiplier = 1.0f;
	}

	void editor_world_camera_fly_t::pass_input(world_t& world, const editor_world_camera_input_t& input)
	{
		if (is_focus_enabled())
		{
			const vec3f_t angles = get_camera_euler_angles(world.get_entity_rot_local(_camera_entity));

			_camera_pitch_degrees = angles.x;
			_camera_roll_degrees  = angles.z;
			_camera_yaw_degrees	  = angles.y;
		}

		cancel_focus();

		if (input.reset)
		{
			_direction_input	   = vec3f_t::zero;
			_mouse_delta		   = vec2f_t::zero;
			_pan_delta			   = vec2f_t::zero;
			_wheel_delta		   = 0.0f;
			_move_speed_multiplier = 1.0f;

			return;
		}

		_direction_input += input.direction_delta;
		_wheel_delta += input.wheel_delta;
		if (input.pan)
			_pan_delta += input.mouse_delta;
		else
			_mouse_delta += input.mouse_delta;

		if (input.set_move_speed_multiplier)
			_move_speed_multiplier = input.move_speed_multiplier;
	}

	void editor_world_camera_fly_t::tick(world_t& world, f32 dt_seconds)
	{
		if (tick_focus(world, dt_seconds))
			return;

		_camera_yaw_degrees -= _mouse_delta.x * EDITOR_WORLD_CAMERA_FLY_MOUSE_SENSITIVITY;

		if (_mouse_delta.y != 0.0f)
		{
			const f32 min_pitch = math::min(_camera_pitch_degrees, -89.0f);
			const f32 max_pitch = math::max(_camera_pitch_degrees, 89.0f);

			_camera_pitch_degrees = math::clamp(_camera_pitch_degrees - _mouse_delta.y * EDITOR_WORLD_CAMERA_FLY_MOUSE_SENSITIVITY, min_pitch, max_pitch);
		}

		_mouse_delta = vec2f_t::zero;

		const quat_t rotation = quat_t::from_euler(_camera_pitch_degrees, _camera_yaw_degrees, _camera_roll_degrees);

		world.set_entity_rot_local(_camera_entity, rotation);

		vec3f_t move_dir = rotation.get_forward() * _direction_input.z + rotation.get_right() * _direction_input.x + vec3f_t::up * _direction_input.y;

		if (move_dir.is_zero() && _pan_delta.is_zero() && _wheel_delta == 0.0f)
			return;

		if (!move_dir.is_zero())
			move_dir.normalize();

		const editor_world_view_settings_t& settings   = editor_settings_t::get().configurable.world_view_settings;
		const f32							move_speed = settings.camera_speed * _move_speed_multiplier;
		const vec3f_t						pan		   = (rotation.get_up() * _pan_delta.y - rotation.get_right() * _pan_delta.x) * (move_speed * EDITOR_WORLD_CAMERA_FLY_PAN_SENSITIVITY * settings.camera_pan_multiplier);
		const vec3f_t						wheel	   = rotation.get_forward() * (_wheel_delta * settings.camera_wheel_speed);
		const vec3f_t						position   = world.get_entity_pos_local(_camera_entity) + pan + wheel + move_dir * (move_speed * dt_seconds);
		_pan_delta									   = vec2f_t::zero;
		_wheel_delta								   = 0.0f;

		world.set_entity_pos_local(_camera_entity, position);
	}

	void editor_world_camera_fly_t::serialize(const world_t& world, nlohmann::json& out_json) const
	{
		const vec3f_t& position = world.get_entity_pos_local(_camera_entity);
		const quat_t&  rotation = world.get_entity_rot_local(_camera_entity);

		out_json = {
			{"position", {{"x", position.x}, {"y", position.y}, {"z", position.z}}},
			{"rotation", {{"x", rotation.x}, {"y", rotation.y}, {"z", rotation.z}, {"w", rotation.w}}},
			{"yaw_degrees", _camera_yaw_degrees},
			{"pitch_degrees", _camera_pitch_degrees},
			{"roll_degrees", _camera_roll_degrees},
		};
	}

	void editor_world_camera_fly_t::deserialize(world_t& world, const nlohmann::json& in_json)
	{
		cancel_focus();

		vec3f_t position = world.get_entity_pos_local(_camera_entity);
		quat_t	rotation = world.get_entity_rot_local(_camera_entity);

		const nlohmann::json position_json = in_json.value<nlohmann::json>("position", nlohmann::json::object());
		const nlohmann::json rotation_json = in_json.value<nlohmann::json>("rotation", nlohmann::json::object());

		position.x = position_json.value<f32>("x", position.x);
		position.y = position_json.value<f32>("y", position.y);
		position.z = position_json.value<f32>("z", position.z);
		rotation.x = rotation_json.value<f32>("x", rotation.x);
		rotation.y = rotation_json.value<f32>("y", rotation.y);
		rotation.z = rotation_json.value<f32>("z", rotation.z);
		rotation.w = rotation_json.value<f32>("w", rotation.w);

		const vec3f_t euler = get_camera_euler_angles(rotation);
		const f32	  yaw	= in_json.value<f32>("yaw_degrees", euler.y);
		const f32	  pitch = in_json.value<f32>("pitch_degrees", euler.x);
		const f32	  roll	= in_json.value<f32>("roll_degrees", euler.z);

		rotation = quat_t::from_euler(pitch, yaw, roll);

		const vec3f_t angles = get_camera_euler_angles(rotation);

		_camera_yaw_degrees	   = angles.y;
		_camera_pitch_degrees  = angles.x;
		_camera_roll_degrees   = angles.z;
		_move_speed_multiplier = 1.0f;
		_direction_input	   = vec3f_t::zero;
		_mouse_delta		   = vec2f_t::zero;
		_pan_delta			   = vec2f_t::zero;
		_wheel_delta		   = 0.0f;

		world.set_entity_pos_local(_camera_entity, position);
		world.set_entity_rot_local(_camera_entity, rotation);
		world.set_entity_scale_local(_camera_entity, vec3f_t::one);
		world.mark_entity_teleported(_camera_entity);
	}

	void editor_world_camera_fly_t::fit_to_bounds(world_t& world, const aabb_t& bounds, f32 aspect, bool immediate)
	{
		vec3f_t target_position = vec3f_t::zero;
		quat_t	target_rotation = quat_t::identity;

		calculate_focus_target(world, _camera_entity, bounds, aspect, target_position, target_rotation);

		const vec3f_t center = (bounds.bounds_min + bounds.bounds_max) * 0.5f;
		focus_on(world, center, target_rotation, vec3f_t::distance(center, target_position), immediate);
	}

	void editor_world_camera_fly_t::reset_to_bounds(world_t& world, const aabb_t& bounds, f32 aspect, bool immediate)
	{
		const quat_t  target_rotation = quat_t::from_euler(-20.0f, 0.0f, 0.0f);
		const vec3f_t center		  = (bounds.bounds_min + bounds.bounds_max) * 0.5f;
		const f32	  distance		  = calculate_fit_distance(world, _camera_entity, target_rotation, bounds, aspect);

		focus_on(world, center, target_rotation, distance, immediate);
	}

	void editor_world_camera_fly_t::focus_on(world_t& world, const vec3f_t& point, const quat_t& rotation, f32 distance, bool immediate)
	{
		const vec3f_t target_position = point - rotation.get_forward() * distance;

		if (immediate)
		{
			set_transform(world, target_position, rotation);
			return;
		}

		const vec2f_t angles = get_camera_angles(rotation);

		_camera_pitch_degrees = angles.x;
		_camera_roll_degrees  = 0.0f;
		_camera_yaw_degrees	  = angles.y;
		_direction_input	  = vec3f_t::zero;
		_mouse_delta		  = vec2f_t::zero;
		_pan_delta			  = vec2f_t::zero;
		_wheel_delta		  = 0.0f;

		begin_focus(world, target_position, rotation);
	}

	void editor_world_camera_fly_t::set_transform(world_t& world, const vec3f_t& position, const quat_t& rotation)
	{
		cancel_focus();

		const vec3f_t angles = get_camera_euler_angles(rotation);

		_camera_pitch_degrees = angles.x;
		_camera_yaw_degrees	  = angles.y;
		_camera_roll_degrees  = angles.z;
		_mouse_delta		  = vec2f_t::zero;
		_pan_delta			  = vec2f_t::zero;
		_wheel_delta		  = 0.0f;
		_direction_input	  = vec3f_t::zero;

		world.set_entity_pos_local(_camera_entity, position);
		world.set_entity_rot_local(_camera_entity, rotation);
		world.set_entity_scale_local(_camera_entity, vec3f_t::one);
		world.mark_entity_teleported(_camera_entity);
	}
}
