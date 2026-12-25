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

#include "core/data/frame_hash_map.hpp"
#include "core/data/frame_vector.hpp"
#include "core/math/math.hpp"
#include "core/math/random.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/texture.hpp"

#include <tracy/Tracy.hpp>

namespace sfg
{
	void world_util_t::sync_resources(world_t& world, sid_t edited_component)
	{
		ZoneScoped;

		if (edited_component != NULL_SID)
		{
			const auto& tables = world._resource_tables;

			if (std::none_of(tables.begin(), tables.end(), [edited_component](const auto& entry) { return entry.table->get_type_id() == edited_component; }))
				return;
		}

		auto&												 acquired = world._used_resources;
		frame_hash_map_t<resource_handle_t, resource_type_e> required = {};
		required.reserve(acquired.size());
		const reflection_registry_t& registry = reflection_registry_t::get();

		const auto collect = [&](const auto& self, u8* object, u32 start, u32 end) -> void {
			for (u32 i = start; i < end; i = world._resource_fields[i].end)
			{
				const world_t::resource_field_t& field = world._resource_fields[i];
				u8*								 data  = object + field.offset;

				if (field.container == UINT32_MAX)
				{
					const resource_handle_t handle = *reinterpret_cast<const resource_handle_t*>(data);

					if (handle != NULL_RESOURCE_HANDLE)
						required.emplace(handle, field.type);

					continue;
				}

				const reflected_field_container_ops_t& ops	 = registry.get_field(field.container)->container_ops;
				const u32							   count = static_cast<u32>(ops.get_element_size_fn(data));

				for (u32 j = 0; j < count; ++j)
				{
					u8* element = ops.get_element_ptr_fn(data, j);

					if (field.type == resource_type_e::invalid)
					{
						self(self, element, i + 1, field.end);
						continue;
					}

					const resource_handle_t handle = *reinterpret_cast<const resource_handle_t*>(element);

					if (handle != NULL_RESOURCE_HANDLE)
						required.emplace(handle, field.type);
				}
			}
		};

		for (const world_t::resource_table_t& entry : world._resource_tables)
		{
			const ecs_component_table_ref_t ref = entry.table->ref();

			for (const ecs_query_chunk_t& chunk : ecs_t::inner_join_chunks({.data = &ref, .size = 1}))
			{
				const u32 count = static_cast<u32>(std::popcount(chunk.match_mask));
				u8*		  row	= static_cast<u8*>(const_cast<void*>(chunk.table_bases[0]));

				for (u32 i = 0; i < count; ++i, row += chunk.component_strides[0])
					collect(collect, row, entry.start, entry.end);
			}
		}

		resource_manager_t& resources = resource_manager_t::get();
		world._resource_load_pending  = false;

		for (const auto& [handle, type] : required)
		{
			if (acquired.contains(handle))
				continue;

			if (resources.load_resource(handle, type) == resource_state_e::ready)
				acquired.emplace(handle, type);
			else
				world._resource_load_pending = true;
		}

		for (auto it = acquired.begin(); it != acquired.end();)
		{
			if (required.contains(it->first))
			{
				++it;
				continue;
			}

			resources.unload_resource(it->first);
			acquired.erase(it++);
		}
	}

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

		if (!destroy_entities.empty())
			sync_resources(world);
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

		const auto& bindings = world.get_component_table<component_system_skinned_mesh_renderer_t>();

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
			const auto* binding = bindings.find_as_const<component_system_skinned_mesh_renderer_t>(row.id);
			const auto* ragdoll = binding == nullptr || binding->skeleton_entity == NULL_ENTITY_ID ? nullptr : ragdoll_table.find_as_const<component_system_ragdoll_t>(binding->skeleton_entity);

			if (ragdoll != nullptr)
			{
				row.get_mutable<component_system_aabb_t>(1) = {.bounds = ragdoll->world_bounds, .is_world_space = true};
				continue;
			}

			const component_skinned_mesh_renderer_t& renderer = row.get<component_skinned_mesh_renderer_t>(2);
			const mesh_internals_t*					 mesh	  = resources.find_internals<mesh_internals_t>(renderer.mesh);

			if (mesh == nullptr)
				continue;

			row.get_mutable<component_system_aabb_t>(1) = {.bounds = mesh->local_bounds};
		}
	}
}
