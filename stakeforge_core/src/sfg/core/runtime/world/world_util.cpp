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

#include "world_util.hpp"
#include "ecs.hpp"
#include "engine_components.hpp"
#include "system_components.hpp"
#include "world.hpp"

#include "core/data/frame_vector.hpp"
#include "core/math/math.hpp"
#include "core/math/random.hpp"
#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/texture.hpp"
#include "core/runtime/world_renderer/world_renderer_camera.hpp"

#include <tracy/Tracy.hpp>

namespace sfg
{
	void world_util_t::sync_destroyers(world_t& world, f32 dt)
	{
		ZoneScoped;

		const ecs_component_table_t& alive_table			= world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t& disabled_table			= world.get_component_table(type_id_t<component_disabled_t>::value);
		const ecs_component_table_t& destroyer_table		= world.get_component_table(type_id_t<component_destroyer_t>::value);
		ecs_component_table_t&		 system_destroyer_table = world.get_component_table(type_id_t<component_system_destroyer_t>::value);

		// sync destroyers
		{
			const ecs_component_table_ref_t create_refs[] = {
				alive_table.ref(),
				!disabled_table.ref(),
				destroyer_table.ref(),
				!system_destroyer_table.ref(),
			};
			frame_vector_t<entity_id_t> create_entities = {};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = create_refs, .size = std::size(create_refs)}))
				create_entities.push_back(row.id);

			for (const entity_id_t entity : create_entities)
			{
				const component_destroyer_t& destroyer = destroyer_table.get_as_const<component_destroyer_t>(entity);
				const f32					 end_time  = destroyer.randomize_duration ? destroyer.min_duration + random::random_01() * (destroyer.max_duration - destroyer.min_duration) : destroyer.destroy_duration;

				component_system_destroyer_t& system_destroyer = system_destroyer_table.add_or_get_as<component_system_destroyer_t>(entity);

				system_destroyer.timer	  = 0.0f;
				system_destroyer.end_time = end_time;
			}
		}

		{
			const ecs_component_table_ref_t disabled_refs[] = {
				alive_table.ref(),
				system_destroyer_table.ref(),
				disabled_table.ref(),
			};
			frame_vector_t<entity_id_t> destroy_entities = {};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = disabled_refs, .size = std::size(disabled_refs)}))
				destroy_entities.push_back(row.id);

			for (const entity_id_t entity : destroy_entities)
				system_destroyer_table.remove(entity);
		}

		{
			const ecs_component_table_ref_t missing_refs[] = {
				alive_table.ref(),
				system_destroyer_table.ref(),
				!destroyer_table.ref(),
			};
			frame_vector_t<entity_id_t> destroy_entities = {};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = missing_refs, .size = std::size(missing_refs)}))
				destroy_entities.push_back(row.id);

			for (const entity_id_t entity : destroy_entities)
				system_destroyer_table.remove(entity);
		}

		// tick destroyers
		const ecs_component_table_ref_t tick_refs[] = {
			alive_table.ref(),
			system_destroyer_table.ref(),
		};
		frame_vector_t<entity_id_t> destroy_entities = {};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = tick_refs, .size = std::size(tick_refs)}))
		{
			component_system_destroyer_t& system_destroyer = row.get_mutable<component_system_destroyer_t>(1);

			system_destroyer.timer += dt;

			if (system_destroyer.timer >= system_destroyer.end_time)
				destroy_entities.push_back(row.id);
		}

		for (const entity_id_t entity : destroy_entities)
			world.destroy_entity(entity);
	}

	void world_util_t::sync_sprite_renderers(world_t& world)
	{
		ZoneScoped;

		struct sprite_create_t
		{
			component_system_sprite_renderer_t renderer = {};
			entity_id_t						   id		= NULL_ENTITY_ID;
		};

		ecs_component_table_t&			sprite_renderer_table		 = world.get_component_table(type_id_t<component_sprite_renderer_t>::value);
		ecs_component_table_t&			system_sprite_renderer_table = world.get_component_table(type_id_t<component_system_sprite_renderer_t>::value);
		const ecs_component_table_t&	alive_table					 = world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t&	disabled_table				 = world.get_component_table(type_id_t<component_disabled_t>::value);
		resource_manager_t&				resource_manager			 = resource_manager_t::get();
		frame_vector_t<entity_id_t>		destroy_sprites				 = {};
		frame_vector_t<sprite_create_t> create_sprites				 = {};

		const ecs_component_table_ref_t existing_refs[] = {
			alive_table.ref(),
			sprite_renderer_table.ref(),
			system_sprite_renderer_table.ref(),
			!disabled_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = existing_refs, .size = std::size(existing_refs)}))
		{
			const component_sprite_renderer_t&	sprite		  = row.get<component_sprite_renderer_t>(1);
			component_system_sprite_renderer_t& system_sprite = row.get_mutable<component_system_sprite_renderer_t>(2);
			const resource_entry_t*				texture_entry = resource_manager.find_entry(sprite.texture);

			if (texture_entry == nullptr || texture_entry->type != resource_type_e::texture || texture_entry->state != resource_state_e::ready)
			{
				destroy_sprites.push_back(row.id);
				continue;
			}

			const texture_runtime_t*   texture_runtime	 = resource_manager.find_runtime<texture_runtime_t>(sprite.texture);
			const texture_internals_t* texture_internals = resource_manager.find_internals<texture_internals_t>(sprite.texture);

			system_sprite = {
				.texture	  = texture_internals->texture,
				.uv_start	  = {sprite.uv_rect.x, sprite.uv_rect.y},
				.uv_size	  = {sprite.uv_rect.z, sprite.uv_rect.w},
				.texture_size = texture_runtime->header.size,
			};
		}

		const ecs_component_table_ref_t create_refs[] = {
			alive_table.ref(),
			sprite_renderer_table.ref(),
			!system_sprite_renderer_table.ref(),
			!disabled_table.ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = create_refs, .size = std::size(create_refs)}))
		{
			const component_sprite_renderer_t& sprite		 = row.get<component_sprite_renderer_t>(1);
			const resource_entry_t*			   texture_entry = resource_manager.find_entry(sprite.texture);

			if (texture_entry == nullptr || texture_entry->type != resource_type_e::texture || texture_entry->state != resource_state_e::ready)
				continue;

			const texture_runtime_t*   texture_runtime	 = resource_manager.find_runtime<texture_runtime_t>(sprite.texture);
			const texture_internals_t* texture_internals = resource_manager.find_internals<texture_internals_t>(sprite.texture);

			create_sprites.push_back({
				.renderer =
					{
						.texture	  = texture_internals->texture,
						.uv_start	  = {sprite.uv_rect.x, sprite.uv_rect.y},
						.uv_size	  = {sprite.uv_rect.z, sprite.uv_rect.w},
						.texture_size = texture_runtime->header.size,
					},
				.id = row.id,
			});
		}

		{
			const ecs_component_table_ref_t destroy_refs[] = {
				alive_table.ref(),
				system_sprite_renderer_table.ref(),
				disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = destroy_refs, .size = std::size(destroy_refs)}))
				destroy_sprites.push_back(row.id);
		}

		{
			const ecs_component_table_ref_t destroy_refs[] = {
				alive_table.ref(),
				system_sprite_renderer_table.ref(),
				!sprite_renderer_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = destroy_refs, .size = std::size(destroy_refs)}))
				destroy_sprites.push_back(row.id);
		}

		for (const entity_id_t entity : destroy_sprites)
			system_sprite_renderer_table.remove(entity);

		for (const sprite_create_t& create : create_sprites)
			system_sprite_renderer_table.add_or_get_as<component_system_sprite_renderer_t>(create.id) = create.renderer;
	}

	void world_util_t::sync_reflection_probes(world_t& world, u64 tick_count)
	{
		ZoneScoped;

		const ecs_component_table_t&	alive_table			   = world.get_component_table(type_id_t<component_alive_t>::value);
		ecs_component_table_t&			reflection_probe_table = world.get_component_table(type_id_t<component_reflection_probe_t>::value);
		const ecs_component_table_ref_t table_refs[]		   = {
			alive_table.ref(),
			reflection_probe_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			component_reflection_probe_t& reflection_probe = row.get_mutable<component_reflection_probe_t>(1);

			if (reflection_probe.capture_mode != reflection_probe_capture_mode_e::realtime)
				continue;

			if (tick_count % reflection_probe.realtime_tick_interval == 0)
				++reflection_probe.generation;
		}
	}

	entity_id_t world_util_t::get_active_camera(const world_t& world)
	{
		ZoneScoped;

		const ecs_component_table_t& alive_table	 = world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t& camera_table	 = world.get_component_table(type_id_t<component_camera_t>::value);
		const ecs_component_table_t& transform_table = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_t& disabled_table	 = world.get_component_table(type_id_t<component_disabled_t>::value);

		const auto is_valid_camera = [&](entity_id_t entity) -> bool { return entity != NULL_ENTITY_ID && alive_table.has(entity) && !disabled_table.has(entity) && camera_table.has(entity) && transform_table.has(entity); };

		const world_sequence_controller_t& seq_ctrl	  = world.get_sequence_controller();
		const entity_id_t				   editor_cam = seq_ctrl.get_editor_camera_override();

		if (is_valid_camera(editor_cam))
			return editor_cam;

		const ecs_component_table_ref_t table_refs[] = {
			alive_table.ref(),
			camera_table.ref(),
			transform_table.ref(),
			!disabled_table.ref(),
		};

		entity_id_t main_camera_entity = NULL_ENTITY_ID;
		i8			min_priority	   = 0;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			const component_camera_t& camera = row.get<component_camera_t>(1);

			if (main_camera_entity == NULL_ENTITY_ID || camera.priority < min_priority)
			{
				min_priority	   = camera.priority;
				main_camera_entity = row.id;
			}
		}

		// sequence camera cut overrides gameplay cameras, while detached editor fly camera (priority == -1) still wins in edit-in-play
		const entity_id_t runtime_cam			  = seq_ctrl.get_runtime_camera_override();
		const bool		  editor_fly_cam_override = main_camera_entity != NULL_ENTITY_ID && min_priority == -1;

		if (!editor_fly_cam_override && is_valid_camera(runtime_cam))
			return runtime_cam;

		return main_camera_entity;
	}

	bool world_util_t::get_active_camera_view(const world_t& world, world_renderer_camera_t& out_view, entity_id_t* out_camera_entity)
	{
		ZoneScoped;

		const ecs_component_table_t& alive_table	 = world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t& camera_table	 = world.get_component_table(type_id_t<component_camera_t>::value);
		const ecs_component_table_t& transform_table = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_t& disabled_table	 = world.get_component_table(type_id_t<component_disabled_t>::value);

		const auto is_valid_camera = [&](entity_id_t entity) -> bool { return entity != NULL_ENTITY_ID && alive_table.has(entity) && !disabled_table.has(entity) && camera_table.has(entity) && transform_table.has(entity); };

		const auto fill_single_view = [&](entity_id_t entity) -> bool {
			if (!is_valid_camera(entity))
				return false;

			const component_camera_t&			cam	  = camera_table.get_as_const<component_camera_t>(entity);
			const component_system_transform_t& trans = transform_table.get_as_const<component_system_transform_t>(entity);

			out_view = {
				.pos		 = trans.abs_pos,
				.rot		 = trans.abs_rot,
				.prev_pos	 = trans.prev_abs_pos,
				.prev_rot	 = trans.prev_abs_rot,
				.near_plane	 = cam.near_plane,
				.far_plane	 = cam.far_plane,
				.fov_degrees = cam.fov_degrees,
			};

			if (out_camera_entity != nullptr)
				*out_camera_entity = entity;

			return true;
		};

		const ecs_component_table_ref_t table_refs[] = {
			alive_table.ref(),
			camera_table.ref(),
			transform_table.ref(),
			!disabled_table.ref(),
		};

		entity_id_t editor_fly_cam		 = NULL_ENTITY_ID;
		entity_id_t default_gameplay_cam = NULL_ENTITY_ID;
		i8			min_gameplay_prio	 = 0;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			const component_camera_t& camera = row.get<component_camera_t>(1);

			if (camera.priority == -1)
			{
				editor_fly_cam = row.id;
				continue;
			}

			if (default_gameplay_cam == NULL_ENTITY_ID || camera.priority < min_gameplay_prio)
			{
				min_gameplay_prio	 = camera.priority;
				default_gameplay_cam = row.id;
			}
		}

		const auto fill_blend_view = [&](const sequence_camera_blend_t& blend) -> bool {
			if (!blend.active)
				return false;

			const entity_id_t from_entity = blend.from_camera != NULL_ENTITY_ID ? blend.from_camera : default_gameplay_cam;
			const entity_id_t to_entity	  = blend.to_camera != NULL_ENTITY_ID ? blend.to_camera : default_gameplay_cam;
			const bool		  from_valid  = is_valid_camera(from_entity);
			const bool		  to_valid	  = is_valid_camera(to_entity);

			if (!from_valid && !to_valid)
				return false;

			if (!from_valid)
				return fill_single_view(to_entity);

			if (!to_valid || from_entity == to_entity)
				return fill_single_view(from_entity);

			const component_camera_t&			from_cam   = camera_table.get_as_const<component_camera_t>(from_entity);
			const component_system_transform_t& from_trans = transform_table.get_as_const<component_system_transform_t>(from_entity);
			const component_camera_t&			to_cam	   = camera_table.get_as_const<component_camera_t>(to_entity);
			const component_system_transform_t& to_trans   = transform_table.get_as_const<component_system_transform_t>(to_entity);

			out_view = {
				.pos		 = vec3f_t::lerp(from_trans.abs_pos, to_trans.abs_pos, blend.alpha),
				.rot		 = quat_t::slerp(from_trans.abs_rot, to_trans.abs_rot, blend.alpha),
				.prev_pos	 = vec3f_t::lerp(from_trans.prev_abs_pos, to_trans.prev_abs_pos, blend.prev_alpha),
				.prev_rot	 = quat_t::slerp(from_trans.prev_abs_rot, to_trans.prev_abs_rot, blend.prev_alpha),
				.near_plane	 = math::lerp(from_cam.near_plane, to_cam.near_plane, blend.alpha),
				.far_plane	 = math::lerp(from_cam.far_plane, to_cam.far_plane, blend.alpha),
				.fov_degrees = math::lerp(from_cam.fov_degrees, to_cam.fov_degrees, blend.alpha),
			};

			if (out_camera_entity != nullptr)
				*out_camera_entity = blend.alpha >= 0.5f ? to_entity : from_entity;

			return true;
		};

		const world_sequence_controller_t& seq_ctrl = world.get_sequence_controller();

		if (fill_blend_view(seq_ctrl.get_editor_camera_blend()))
			return true;

		if (fill_single_view(seq_ctrl.get_editor_camera_override()))
			return true;

		if (editor_fly_cam != NULL_ENTITY_ID)
			return fill_single_view(editor_fly_cam);

		if (fill_blend_view(seq_ctrl.get_runtime_camera_blend()))
			return true;

		if (fill_single_view(seq_ctrl.get_runtime_camera_override()))
			return true;

		if (fill_single_view(default_gameplay_cam))
			return true;

		if (out_camera_entity != nullptr)
			*out_camera_entity = NULL_ENTITY_ID;

		return false;
	}

	void world_util_t::sync_aabbs(world_t& world)
	{
		ZoneScoped;

		const ecs_component_table_t&	alive_table			  = world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t&	aabb_table			  = world.get_component_table(type_id_t<component_system_aabb_t>::value);
		const ecs_component_table_t&	disabled_table		  = world.get_component_table(type_id_t<component_disabled_t>::value);
		const ecs_component_table_t&	particle_table		  = world.get_component_table(type_id_t<component_particle_emitter_t>::value);
		const ecs_component_table_t&	system_particle_table = world.get_component_table(type_id_t<component_system_particle_emitter_t>::value);
		const ecs_component_table_t&	sprite_table		  = world.get_component_table(type_id_t<component_sprite_renderer_t>::value);
		const ecs_component_table_t&	system_sprite_table	  = world.get_component_table(type_id_t<component_system_sprite_renderer_t>::value);
		const ecs_component_table_t&	mesh_table			  = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		const ecs_component_table_t&	skinned_mesh_table	  = world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t&	ragdoll_table		  = world.get_component_table(type_id_t<component_system_ragdoll_t>::value);
		const resource_manager_t&		resources			  = resource_manager_t::get();
		const ecs_component_table_ref_t reset_refs[]		  = {alive_table.ref(), aabb_table.ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = reset_refs, .size = std::size(reset_refs)}))
			row.get_mutable<component_system_aabb_t>(1) = {};

		const ecs_component_table_t&	line_table		= world.get_component_table<component_line_renderer_t>();
		const ecs_component_table_t&	transform_table = world.get_component_table<component_system_transform_t>();
		const ecs_component_table_ref_t line_refs[]		= {alive_table.ref(), aabb_table.ref(), line_table.ref(), transform_table.ref(), !disabled_table.ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = line_refs, .size = std::size(line_refs)}))
		{
			const component_line_renderer_t& line = row.get<component_line_renderer_t>(2);

			if (line.positions.empty())
				continue;

			const component_system_transform_t& transform = row.get<component_system_transform_t>(3);
			vec3f_t								minimum	  = line.world_space ? line.positions[0] : transform.abs_mat * line.positions[0];
			vec3f_t								maximum	  = minimum;

			for (const vec3f_t& point : line.positions)
			{
				const vec3f_t position = line.world_space ? point : transform.abs_mat * point;
				const vec3f_t previous = line.world_space ? point : transform.prev_abs_mat * point;
				minimum				   = vec3f_t::min(minimum, vec3f_t::min(position, previous));
				maximum				   = vec3f_t::max(maximum, vec3f_t::max(position, previous));
			}

			const f32	  radius						= std::max(std::max(line.start_width, line.end_width), 0.0f) * 0.5f * component_line_renderer_t::MITER_LIMIT;
			const vec3f_t extent						= {radius, radius, radius};
			row.get_mutable<component_system_aabb_t>(1) = {.bounds = {minimum - extent, maximum + extent}, .is_world_space = true};
		}

		const ecs_component_table_t& decal_table = world.get_component_table<component_decal_renderer_t>();

		const ecs_component_table_ref_t decal_refs[] = {
			alive_table.ref(),
			aabb_table.ref(),
			decal_table.ref(),
			!disabled_table.ref(),
			!line_table.ref(),
			!mesh_table.ref(),
			!skinned_mesh_table.ref(),
			!sprite_table.ref(),
			!particle_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = decal_refs, .size = std::size(decal_refs)}))
		{
			const component_decal_renderer_t& decal			   = row.get<component_decal_renderer_t>(2);
			row.get_mutable<component_system_aabb_t>(1).bounds = aabb_t(-decal.half_extents, decal.half_extents);
		}

		const ecs_component_table_ref_t particle_refs[] = {
			alive_table.ref(),
			aabb_table.ref(),
			system_particle_table.ref(),
			particle_table.ref(),
			!disabled_table.ref(),
			!line_table.ref(),
			!mesh_table.ref(),
			!skinned_mesh_table.ref(),
			!sprite_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = particle_refs, .size = std::size(particle_refs)}))
		{
			const component_system_particle_emitter_t& particle = row.get<component_system_particle_emitter_t>(2);

			row.get_mutable<component_system_aabb_t>(1) = {.bounds = particle.bounds, .is_world_space = true};
		}

		const ecs_component_table_ref_t sprite_refs[] = {
			alive_table.ref(),
			aabb_table.ref(),
			system_sprite_table.ref(),
			sprite_table.ref(),
			!disabled_table.ref(),
			!line_table.ref(),
			!particle_table.ref(),
			!mesh_table.ref(),
			!skinned_mesh_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = sprite_refs, .size = std::size(sprite_refs)}))
		{
			const component_system_sprite_renderer_t& sprite	   = row.get<component_system_sprite_renderer_t>(2);
			const f32								  frame_width  = math::abs(sprite.uv_size.x) * static_cast<f32>(sprite.texture_size.x);
			const f32								  frame_height = math::abs(sprite.uv_size.y) * static_cast<f32>(sprite.texture_size.y);
			const f32								  aspect	   = frame_height > 0.0f ? (frame_width / frame_height) : 1.0f;

			row.get_mutable<component_system_aabb_t>(1).bounds = aabb_t({-aspect * 0.5f, -0.5f, -0.01f}, {aspect * 0.5f, 0.5f, 0.01f});
		}

		const ecs_component_table_ref_t mesh_refs[] = {
			alive_table.ref(),
			aabb_table.ref(),
			mesh_table.ref(),
			!disabled_table.ref(),
			!line_table.ref(),
			!particle_table.ref(),
			!sprite_table.ref(),
			!skinned_mesh_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = mesh_refs, .size = std::size(mesh_refs)}))
		{
			const component_mesh_renderer_t& renderer = row.get<component_mesh_renderer_t>(2);
			const mesh_internals_t*			 mesh	  = resources.find_internals<mesh_internals_t>(renderer.mesh);

			if (mesh == nullptr)
				continue;

			row.get_mutable<component_system_aabb_t>(1).bounds = mesh->local_bounds;
		}

		const ecs_component_table_ref_t skinned_mesh_refs[] = {
			alive_table.ref(),
			aabb_table.ref(),
			skinned_mesh_table.ref(),
			!disabled_table.ref(),
			!line_table.ref(),
			!particle_table.ref(),
			!sprite_table.ref(),
			!mesh_table.ref(),
		};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = skinned_mesh_refs, .size = std::size(skinned_mesh_refs)}))
		{
			const component_system_ragdoll_t* ragdoll = ragdoll_table.find_as_const<component_system_ragdoll_t>(row.id);

			if (ragdoll != nullptr)
			{
				row.get_mutable<component_system_aabb_t>(1) = {.bounds = ragdoll->world_bounds, .is_world_space = true};
				continue;
			}

			const component_skinned_mesh_renderer_t& renderer = row.get<component_skinned_mesh_renderer_t>(2);
			const mesh_internals_t*					 mesh	  = resources.find_internals<mesh_internals_t>(renderer.mesh);

			if (mesh == nullptr)
				continue;

			row.get_mutable<component_system_aabb_t>(1).bounds = mesh->local_bounds;
		}
	}
}
