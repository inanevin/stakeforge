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

#include "world_camera_controller.hpp"
#include "ecs.hpp"
#include "engine_components.hpp"
#include "system_components.hpp"
#include "world.hpp"
#include "core/math/math.hpp"
#include "core/runtime/world_renderer/world_renderer_camera.hpp"

namespace sfg
{
	void world_camera_controller_t::init(world_t& world)
	{
		_world = &world;
		_overrides.reserve(16);
	}

	void world_camera_controller_t::uninit()
	{
		_overrides.clear();
		_world = nullptr;
	}

	void world_camera_controller_t::clear()
	{
		_overrides.resize_zero();
	}

	void world_camera_controller_t::destroy_entity(entity_id_t entity)
	{
		if (_overrides.empty())
			return;

		for (camera_override_t& request : _overrides)
		{
			if (request.mode == camera_override_mode_e::blend)
			{
				if (request.from != entity && request.to != entity)
					continue;

				const entity_id_t other = request.from == entity ? request.to : request.from;
				request.to				= other == entity ? NULL_ENTITY_ID : other;
				request.from			= NULL_ENTITY_ID;
				request.mode			= request.to == NULL_ENTITY_ID ? camera_override_mode_e::none : camera_override_mode_e::cut;
			}
			else if (request.to == entity)
				request = {};
		}
	}

	camera_override_handle_t world_camera_controller_t::create_override()
	{
		return _overrides.add();
	}

	void world_camera_controller_t::destroy_override(camera_override_handle_t handle)
	{
		_overrides.remove(handle);
	}

	void world_camera_controller_t::set_override(camera_override_handle_t handle, const camera_override_t& value)
	{
		_overrides.get(handle) = value;
	}

	entity_id_t world_camera_controller_t::get_default_camera() const
	{
		const ecs_component_table_ref_t refs[] = {
			_world->get_component_table<component_alive_t>().ref(),
			_world->get_component_table<component_camera_t>().ref(),
			_world->get_component_table<component_system_transform_t>().ref(),
			!_world->get_component_table<component_disabled_t>().ref(),
		};

		entity_id_t selected = NULL_ENTITY_ID;
		i8			priority = 0;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const component_camera_t& camera = row.get<component_camera_t>(1);

			if (!camera.automatic)
				continue;

			if (selected == NULL_ENTITY_ID || camera.priority > priority)
			{
				selected = row.id;
				priority = camera.priority;
			}
		}

		return selected;
	}

	bool world_camera_controller_t::is_valid_camera(entity_id_t entity) const
	{
		if (entity == NULL_ENTITY_ID || !_world->is_alive(entity) || !_world->is_entity_enabled(entity))
			return false;

		return _world->get_component_table<component_camera_t>().has(entity) && _world->get_component_table<component_system_transform_t>().has(entity);
	}

	camera_override_t world_camera_controller_t::select_camera(const camera_override_t* request) const
	{
		camera_override_t selected = {};

		const auto consider = [&](const camera_override_t& candidate) {
			if (candidate.mode == camera_override_mode_e::none)
				return;

			if (selected.mode != camera_override_mode_e::none && candidate.priority <= selected.priority)
				return;

			if (candidate.mode == camera_override_mode_e::cut)
			{
				if (is_valid_camera(candidate.to))
					selected = candidate;

				return;
			}

			camera_override_t blend = candidate;

			if (blend.from == NULL_ENTITY_ID || blend.to == NULL_ENTITY_ID)
			{
				const entity_id_t fallback = get_default_camera();

				if (blend.from == NULL_ENTITY_ID)
					blend.from = fallback;

				if (blend.to == NULL_ENTITY_ID)
					blend.to = fallback;
			}

			const bool from_valid = is_valid_camera(blend.from);
			const bool to_valid	  = is_valid_camera(blend.to);

			if (!from_valid && !to_valid)
				return;

			if (!from_valid || !to_valid || blend.from == blend.to)
			{
				blend.to   = to_valid ? blend.to : blend.from;
				blend.mode = camera_override_mode_e::cut;
			}

			selected = blend;
		};

		if (request != nullptr)
			consider(*request);
		else if (!_overrides.empty())
		{
			for (const camera_override_t& candidate : _overrides)
				consider(candidate);
		}

		if (selected.mode == camera_override_mode_e::none)
			return {.to = get_default_camera(), .mode = camera_override_mode_e::cut};

		return selected;
	}

	entity_id_t world_camera_controller_t::get_active_camera() const
	{
		const camera_override_t selected = select_camera(nullptr);
		return selected.mode == camera_override_mode_e::blend && selected.alpha < 0.5f ? selected.from : selected.to;
	}

	bool world_camera_controller_t::resolve_view(world_renderer_camera_t& out_view) const
	{
		return build_view(select_camera(nullptr), out_view);
	}

	bool world_camera_controller_t::resolve_view(const camera_override_t& request, world_renderer_camera_t& out_view) const
	{
		return build_view(select_camera(&request), out_view);
	}

	bool world_camera_controller_t::build_view(const camera_override_t& selected, world_renderer_camera_t& out_view) const
	{
		if (selected.to == NULL_ENTITY_ID)
		{
			out_view = {};
			return false;
		}

		const ecs_component_table_t&		cameras	   = _world->get_component_table<component_camera_t>();
		const ecs_component_table_t&		transforms = _world->get_component_table<component_system_transform_t>();
		const component_camera_t&			to_cam	   = cameras.get_as_const<component_camera_t>(selected.to);
		const component_system_transform_t& to_trans   = transforms.get_as_const<component_system_transform_t>(selected.to);

		if (selected.mode == camera_override_mode_e::cut)
		{
			out_view = {
				.pos		 = to_trans.abs_pos,
				.rot		 = to_trans.abs_rot,
				.prev_pos	 = to_trans.prev_abs_pos,
				.prev_rot	 = to_trans.prev_abs_rot,
				.near_plane	 = to_cam.near_plane,
				.far_plane	 = to_cam.far_plane,
				.fov_degrees = to_cam.fov_degrees,
				.entity		 = selected.to,
			};

			return true;
		}

		const component_camera_t&			from_cam   = cameras.get_as_const<component_camera_t>(selected.from);
		const component_system_transform_t& from_trans = transforms.get_as_const<component_system_transform_t>(selected.from);

		out_view = {
			.pos		 = vec3f_t::lerp(from_trans.abs_pos, to_trans.abs_pos, selected.alpha),
			.rot		 = quat_t::slerp(from_trans.abs_rot, to_trans.abs_rot, selected.alpha),
			.prev_pos	 = vec3f_t::lerp(from_trans.prev_abs_pos, to_trans.prev_abs_pos, selected.prev_alpha),
			.prev_rot	 = quat_t::slerp(from_trans.prev_abs_rot, to_trans.prev_abs_rot, selected.prev_alpha),
			.near_plane	 = math::lerp(from_cam.near_plane, to_cam.near_plane, selected.alpha),
			.far_plane	 = math::lerp(from_cam.far_plane, to_cam.far_plane, selected.alpha),
			.fov_degrees = math::lerp(from_cam.fov_degrees, to_cam.fov_degrees, selected.alpha),
			.entity		 = selected.alpha < 0.5f ? selected.from : selected.to,
			.blending	 = true,
		};

		return true;
	}
}
