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

#include "editor/world/editor_world_camera.hpp"

#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/easing.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
#define EDITOR_WORLD_CAMERA_FOCUS_MIN_DURATION		0.18f
#define EDITOR_WORLD_CAMERA_FOCUS_MAX_DURATION		0.65f
#define EDITOR_WORLD_CAMERA_FOCUS_DURATION_PER_UNIT 0.015f
#define EDITOR_WORLD_CAMERA_FOCUS_PADDING			1.25f

	f32 editor_world_camera_t::calculate_fit_distance(const world_t& world, entity_id_t camera_entity, const quat_t& target_rotation, const aabb_t& bounds, f32 aspect)
	{
		const component_camera_t& camera	  = world.get_component_table<component_camera_t>().get_as_const<component_camera_t>(camera_entity);
		const vec3f_t			  extent	  = vec3f_t::max((bounds.bounds_max - bounds.bounds_min) * 0.5f, vec3f_t::zero);
		const f32				  half_width  = vec3f_t::dot(vec3f_t::abs(target_rotation.get_right()), extent);
		const f32				  half_height = vec3f_t::dot(vec3f_t::abs(target_rotation.get_up()), extent);
		const f32				  half_depth  = vec3f_t::dot(vec3f_t::abs(target_rotation.get_forward()), extent);
		const f32				  tangent	  = math::tan(camera.fov_degrees * DEG_2_RAD * 0.5f);
		const f32				  safe_aspect = aspect > MATH_EPS ? aspect : 1.0f;
		const f32				  fit_extent  = tangent > MATH_EPS ? math::max(half_height / tangent, half_width / (tangent * safe_aspect)) : 0.0f;
		const f32				  distance	  = half_depth + fit_extent * EDITOR_WORLD_CAMERA_FOCUS_PADDING;

		return math::max(distance, half_depth + camera.near_plane + 0.25f);
	}

	void editor_world_camera_t::calculate_focus_target(const world_t& world, entity_id_t camera_entity, const aabb_t& bounds, f32 aspect, vec3f_t& target_position, quat_t& target_rotation)
	{
		const vec3f_t camera_position = world.get_entity_pos_local(camera_entity);
		const quat_t  camera_rotation = world.get_entity_rot_local(camera_entity);
		const vec3f_t center		  = (bounds.bounds_min + bounds.bounds_max) * 0.5f;
		vec3f_t		  forward		  = center - camera_position;
		vec2f_t		  angles		  = get_camera_angles(camera_rotation);

		if (forward.is_zero())
			forward = camera_rotation.get_forward();
		else
			forward.normalize();

		angles.x = math::radians_to_degrees(std::asin(math::clamp(forward.y, -1.0f, 1.0f)));

		if (forward.x * forward.x + forward.z * forward.z > MATH_EPS * MATH_EPS)
			angles.y = math::radians_to_degrees(std::atan2(-forward.x, -forward.z));

		target_rotation	   = quat_t::from_euler(angles.x, angles.y, 0.0f);
		const f32 distance = calculate_fit_distance(world, camera_entity, target_rotation, bounds, aspect);
		target_position	   = center - target_rotation.get_forward() * distance;
	}

	vec2f_t editor_world_camera_t::get_camera_angles(const quat_t& rotation)
	{
		const vec3f_t forward = rotation.get_forward();
		const vec3f_t right	  = rotation.get_right();
		const f32	  pitch	  = math::radians_to_degrees(std::asin(math::clamp(forward.y, -1.0f, 1.0f)));
		const f32	  yaw	  = math::radians_to_degrees(forward.x * forward.x + forward.z * forward.z > MATH_EPS * MATH_EPS ? std::atan2(-forward.x, -forward.z) : std::atan2(-right.z, right.x));

		return {pitch, yaw};
	}

	vec3f_t editor_world_camera_t::get_camera_euler_angles(const quat_t& rotation)
	{
		vec3f_t angles = quat_t::to_euler(rotation);

		if (angles.x > 90.0f)
			angles.x -= 180.0f;
		else if (angles.x < -90.0f)
			angles.x += 180.0f;
		else
			return angles;

		angles.y = 180.0f - angles.y;
		angles.z += 180.0f;

		if (angles.y > 180.0f)
			angles.y -= 360.0f;

		if (angles.z > 180.0f)
			angles.z -= 360.0f;

		return angles;
	}

	void editor_world_camera_t::begin_focus(world_t& world, const vec3f_t& target_position, const quat_t& target_rotation)
	{
		_focus_start_rotation  = world.get_entity_rot_local(get_entity());
		_focus_target_rotation = target_rotation;
		_focus_start_position  = world.get_entity_pos_local(get_entity());
		_focus_target_position = target_position;

		const f32 distance = vec3f_t::distance(_focus_start_position, _focus_target_position);

		_focus_elapsed	= 0.0f;
		_focus_duration = math::clamp(EDITOR_WORLD_CAMERA_FOCUS_MIN_DURATION + distance * EDITOR_WORLD_CAMERA_FOCUS_DURATION_PER_UNIT, EDITOR_WORLD_CAMERA_FOCUS_MIN_DURATION, EDITOR_WORLD_CAMERA_FOCUS_MAX_DURATION);
		_focus_enabled	= true;
	}

	void editor_world_camera_t::cancel_focus()
	{
		_focus_start_rotation  = quat_t::identity;
		_focus_target_rotation = quat_t::identity;
		_focus_start_position  = vec3f_t::zero;
		_focus_target_position = vec3f_t::zero;
		_focus_elapsed		   = 0.0f;
		_focus_duration		   = 0.0f;
		_focus_enabled		   = false;
	}

	bool editor_world_camera_t::tick_focus(world_t& world, f32 dt_seconds)
	{
		if (!_focus_enabled)
			return false;

		_focus_elapsed = math::min(_focus_elapsed + dt_seconds, _focus_duration);

		const f32	  alpha		  = _focus_elapsed / _focus_duration;
		const f32	  eased_alpha = easing_t::ease_in_out(0.0f, 1.0f, alpha);
		const vec3f_t position	  = vec3f_t::lerp(_focus_start_position, _focus_target_position, eased_alpha);
		const quat_t  rotation	  = quat_t::slerp(_focus_start_rotation, _focus_target_rotation, eased_alpha);

		world.set_entity_pos_local(get_entity(), position);
		world.set_entity_rot_local(get_entity(), rotation);

		if (_focus_elapsed >= _focus_duration)
			_focus_enabled = false;

		return true;
	}
}
