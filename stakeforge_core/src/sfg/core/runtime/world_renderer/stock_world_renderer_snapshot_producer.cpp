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

#include "stock_world_renderer_snapshot_producer.hpp"
#include "stock_world_renderer_draw_common.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "core/runtime/world/world.hpp"
#include "core/runtime/world/world_debug_draw.hpp"
#include "core/runtime/world/world_util.hpp"
#include "core/io/assert.hpp"
#include "core/data/frame_hash_map.hpp"
#include "core/math/math.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/cubemap.hpp"
#include "core/runtime/resources/curve.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/material.hpp"
#include "core/runtime/resources/material_def.hpp"
#include "core/runtime/resources/sprite.hpp"
#include "core/runtime/resources/texture_sampler.hpp"
#include "core/runtime/resources/texture.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/system_components.hpp"

namespace sfg
{
	static_assert(component_line_renderer_t::MAX_POINTS == std::size(stock_world_renderer_line_t{}.points));
	static_assert(component_line_renderer_t::MITER_LIMIT == stock_world_renderer_line_t::MITER_LIMIT);

	namespace
	{
		u32 push_material_from_guid(frame_hash_map_t<resource_handle_t, u32>& material_guid_to_index, stock_world_renderer_snapshot_t& snapshot, resource_handle_t mat_handle)
		{
			const resource_manager_t&  rm	  = resource_manager_t::get();
			const chunk_allocator32_t& rm_aux = rm.get_memory();

			auto it = material_guid_to_index.find(mat_handle);

			if (it != material_guid_to_index.end())
			{
				return it->second;
			}
			else
			{
				if (snapshot.materials.full())
					return UINT32_MAX;

				const resource_entry_t* mat_entry = rm.find_entry(mat_handle);

				if (mat_entry == nullptr || mat_entry->type != resource_type_e::material)
					return UINT32_MAX;

				material_runtime_t*	  mat_runtime	= rm_aux.get<material_runtime_t>(mat_entry->runtime);
				material_internals_t* mat_internals = rm_aux.get<material_internals_t>(mat_entry->internals);

				const shader_internals_t* shader = rm.find_internals<shader_internals_t>(mat_runtime->shader_guid);

				if (shader == nullptr)
					return UINT32_MAX;

				for (u32 i = 0; i < mat_runtime->texture_count; ++i)
				{
					if (mat_runtime->texture_types[i] == shader_texture_type_e::texture_cube)
					{
						const resource_entry_t* cubemap_entry = rm.find_entry(mat_runtime->texture_guids[i]);

						if (cubemap_entry == nullptr || cubemap_entry->type != resource_type_e::cubemap || cubemap_entry->internals.size == 0)
							return UINT32_MAX;
					}
				}

				const u32 idx					   = static_cast<u32>(snapshot.materials.size());
				material_guid_to_index[mat_handle] = idx;

				snapshot.materials.push_back({});
				stock_world_renderer_material_t& render_mat = snapshot.materials.back();
				render_mat.pass_mask						= stock_world_renderer_pass_flags_id;
				render_mat.double_sided						= mat_runtime->double_sided;
				render_mat.use_alpha_cutoff					= mat_runtime->use_alpha_cutoff;
				render_mat.texture_count					= mat_runtime->texture_count;
				render_mat.pso_count						= shader->pso_count;

				switch (static_cast<material_blend_mode_e>(mat_runtime->blend_mode))
				{
				case material_blend_mode_e::opaque:
				case material_blend_mode_e::alpha:
					render_mat.particle_variant_flags = shader_variant_flags_particle_alpha;
					break;
				case material_blend_mode_e::premultiplied_alpha:
					render_mat.particle_variant_flags = shader_variant_flags_particle_premultiplied_alpha;
					break;
				case material_blend_mode_e::additive:
					render_mat.particle_variant_flags = shader_variant_flags_particle_additive;
					break;
				}

				const bool is_opaque = static_cast<material_blend_mode_e>(mat_runtime->blend_mode) == material_blend_mode_e::opaque;
				render_mat.pass_mask |= is_opaque ? stock_world_renderer_pass_flags_gbuffer : stock_world_renderer_pass_flags_forward;

				if (is_opaque)
					render_mat.pass_mask |= stock_world_renderer_pass_flags_depth;

				if (mat_runtime->write_shadows != 0)
					render_mat.pass_mask |= stock_world_renderer_pass_flags_shadow;

				if (mat_runtime->write_reflections != 0)
					render_mat.pass_mask |= stock_world_renderer_pass_flags_reflections;

				for (u8 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
					render_mat.material_buffers[frame_index] = mat_internals->parameter_buffers[frame_index];

				for (u32 i = 0; i < shader->pso_count; i++)
				{
					render_mat.psos[i]		= shader->psos[i];
					render_mat.pso_flags[i] = shader->pso_flags[i].value();
				}

				for (u32 j = 0; j < mat_runtime->texture_count; j++)
				{
					switch (mat_runtime->texture_types[j])
					{
					case shader_texture_type_e::texture_cube: {
						const resource_entry_t*	   cubemap_entry	 = rm.find_entry(mat_runtime->texture_guids[j]);
						const cubemap_internals_t* cubemap_internals = rm_aux.get<cubemap_internals_t>(cubemap_entry->internals);
						render_mat.material_textures[j]				 = cubemap_internals->texture;
						break;
					}
					case shader_texture_type_e::sprite: {
						const sprite_internals_t* sprite_internals = rm.find_internals<sprite_internals_t>(mat_runtime->texture_guids[j]);
						render_mat.material_textures[j]			   = sprite_internals != nullptr ? sprite_internals->texture : render_resources_t::get().get_invalid_texture();
						break;
					}
					default: {
						const texture_internals_t* texture_internals = rm.find_internals<texture_internals_t>(mat_runtime->texture_guids[j]);
						render_mat.material_textures[j]				 = texture_internals != nullptr ? texture_internals->texture : render_resources_t::get().get_invalid_texture();
						break;
					}
					}

					render_mat.material_samplers[j] = render_resources_t::get().get_default_linear_sampler();

					if (mat_runtime->sampler_count != 0)
					{
						const u32						   sampler_index	 = j < mat_runtime->sampler_count ? j : mat_runtime->sampler_count - 1;
						const texture_sampler_internals_t* sampler_internals = rm.find_internals<texture_sampler_internals_t>(mat_runtime->sampler_guids[sampler_index]);
						render_mat.material_samplers[j]						 = sampler_internals ? sampler_internals->sampler : render_resources_t::get().get_default_linear_sampler();
					}
				}

				return idx;
			}
		}

		u32 push_render_object(frame_hash_map_t<entity_id_t, u32>& entity_to_render_id, stock_world_renderer_snapshot_t& snapshot, entity_id_t id, const ecs_component_table_t& transform_table, const world_t& world)
		{
			auto it = entity_to_render_id.find(id);

			if (it != entity_to_render_id.end())
				return it->second;

			if (snapshot.entities.full())
				return UINT32_MAX;

			const u32 emplaced_id	= static_cast<u32>(snapshot.entities.size());
			entity_to_render_id[id] = emplaced_id;

			const component_system_transform_t& transform = transform_table.get_as_const<component_system_transform_t>(id);

			stock_world_renderer_entity_t& entity = snapshot.entities.emplace_back();
			entity.guid							  = world.get_entity_guid(id);
			entity.entity_id					  = id;
			entity.prev_transform				  = transform.prev_abs_mat;
			entity.transform					  = transform.abs_mat;
			entity.prev_rot						  = transform.prev_abs_rot;
			entity.rot							  = transform.abs_rot;
			entity.prev_pos						  = transform.prev_abs_pos;
			entity.prev_scale					  = transform.prev_abs_scale;
			entity.pos							  = transform.abs_pos;
			entity.scale						  = transform.abs_scale;

			return emplaced_id;
		}

	}

	void stock_world_renderer_snapshot_producer_t::produce(world_t& world, stock_world_renderer_snapshot_t& snapshot, const project_settings_t& project_settings)
	{
		snapshot.shadows	   = project_settings.shadows;
		snapshot.quality_level = project_settings.quality_level;

		snapshot.materials.resize(0);
		snapshot.entities.resize(0);
		snapshot.bones.resize(0);
		snapshot.skins.resize(0);
		snapshot.lights.resize(0);
		snapshot.reflection_probes.resize(0);
		snapshot.renderables.resize(0);
		snapshot.mesh_draws.resize(0);
		snapshot.sprite_draws.resize(0);
		snapshot.particle_draws.resize(0);
		snapshot.particles.resize(0);
		snapshot.lines.resize(0);
		snapshot.environment  = {};
		snapshot.fog		  = {};
		snapshot.post_process = {};

		world.get_debug_draw().write_render_snapshot(snapshot.debug_draw);
		world.get_canvas_controller().write_render_snapshot(snapshot.canvas);

		const ecs_component_table_t& transform_table					= world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_t& aabb_table							= world.get_component_table(type_id_t<component_system_aabb_t>::value);
		const ecs_component_table_t& alive_table						= world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t& camera_table						= world.get_component_table(type_id_t<component_camera_t>::value);
		const ecs_component_table_t& post_process_table					= world.get_component_table(type_id_t<component_post_process_t>::value);
		const ecs_component_table_t& environment_table					= world.get_component_table(type_id_t<component_environment_t>::value);
		const ecs_component_table_t& fog_table							= world.get_component_table(type_id_t<component_fog_t>::value);
		const ecs_component_table_t& light_table						= world.get_component_table(type_id_t<component_light_t>::value);
		const ecs_component_table_t& reflection_probe_table				= world.get_component_table(type_id_t<component_reflection_probe_t>::value);
		const ecs_component_table_t& disabled_table						= world.get_component_table(type_id_t<component_disabled_t>::value);
		const ecs_component_table_t& mesh_renderer_table				= world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		const ecs_component_table_t& sprite_renderer_table				= world.get_component_table(type_id_t<component_sprite_renderer_t>::value);
		const ecs_component_table_t& system_sprite_renderer_table		= world.get_component_table(type_id_t<component_system_sprite_renderer_t>::value);
		const ecs_component_table_t& particle_emitter_table				= world.get_component_table(type_id_t<component_particle_emitter_t>::value);
		const ecs_component_table_t& system_particle_emitter_table		= world.get_component_table(type_id_t<component_system_particle_emitter_t>::value);
		const ecs_component_table_t& skinned_mesh_renderer_table		= world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& system_skinned_mesh_renderer_table = world.get_component_table(type_id_t<component_system_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& view_model_table					= world.get_component_table(type_id_t<component_view_model_t>::value);

		resource_manager_t&		   rm	  = resource_manager_t::get();
		const chunk_allocator32_t& rm_aux = rm.get_memory();

		frame_hash_map_t<entity_id_t, u32>		 entity_to_render_id	= {};
		frame_hash_map_t<resource_handle_t, u32> material_guid_to_index = {};

		world_canvas_draw_snapshot_t* canvas_stages[] = {&snapshot.canvas.before_post_process, &snapshot.canvas.after_post_process};

		for (world_canvas_draw_snapshot_t* stage : canvas_stages)
		{
			for (u32 i = 0; i < stage->canvas_data.size(); ++i)
			{
				const u32 entity_index = push_render_object(entity_to_render_id, snapshot, stage->owners[i], transform_table, world);

				SFG_ASSERT(entity_index != UINT32_MAX);

				stage->canvas_data[i].entity_index = entity_index;
			}
		}

		// extract main camera
		{
			const entity_id_t camera_entity = world_util_t::get_active_camera(world);

			if (camera_entity != NULL_ENTITY_ID)
			{
				const component_camera_t&			cam	  = camera_table.get_as_const<component_camera_t>(camera_entity);
				const component_system_transform_t& trans = transform_table.get_as_const<component_system_transform_t>(camera_entity);

				snapshot.main_view = {.pos = trans.abs_pos, .rot = trans.abs_rot, .prev_pos = trans.prev_abs_pos, .prev_rot = trans.prev_abs_rot, .near_plane = cam.near_plane, .far_plane = cam.far_plane, .fov_degrees = cam.fov_degrees};

				entity_id_t post_process_entity = camera_entity;

				if (cam.priority == -1)
				{
					post_process_entity = NULL_ENTITY_ID;

					const ecs_component_table_ref_t table_refs[] = {alive_table.ref(), transform_table.ref(), camera_table.ref(), !disabled_table.ref()};
					i8								min_priority = 0;

					for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
					{
						const component_camera_t& candidate = row.get<component_camera_t>(2);

						if (candidate.priority != -1 && (post_process_entity == NULL_ENTITY_ID || candidate.priority < min_priority))
						{
							min_priority		= candidate.priority;
							post_process_entity = row.id;
						}
					}
				}

				const component_post_process_t* post_process = post_process_entity == NULL_ENTITY_ID ? nullptr : post_process_table.find_as_const<component_post_process_t>(post_process_entity);

				if (post_process != nullptr)
				{
					snapshot.post_process = {
						.camera_id	   = camera_entity,
						.auto_exposure = post_process->auto_exposure,
						.lpm		   = post_process->lpm,
						.lut_strength  = post_process->lut_strength,
						.ssao =
							{
								.radius_world			  = post_process->ssao.radius_world,
								.bias					  = post_process->ssao.bias,
								.intensity				  = post_process->ssao.intensity,
								.power					  = post_process->ssao.power,
								.random_rotation_strength = post_process->ssao.random_rotation_strength,
								.blur_sharpness			  = post_process->ssao.blur_sharpness,
								.small_scale			  = post_process->ssao.small_scale,
								.large_scale			  = post_process->ssao.large_scale,
								.direction_count		  = post_process->ssao.direction_count,
								.step_count				  = post_process->ssao.step_count,
								.enabled				  = post_process->ssao.enabled,
							},
						.smaa =
							{
								.threshold = post_process->smaa.threshold,
								.enabled   = post_process->smaa.enabled,
							},
						.bloom =
							{
								.strength	   = post_process->bloom.strength,
								.filter_radius = post_process->bloom.filter_radius,
								.enabled	   = post_process->bloom.enabled,
							},
						.exposure_ev		  = post_process->exposure_ev,
						.saturation			  = post_process->saturation,
						.temperature		  = post_process->temperature,
						.tint				  = post_process->tint,
						.reinhard_white_point = post_process->reinhard_white_point,
						.exposure_mode		  = post_process->exposure_mode,
						.tonemap_mode		  = post_process->tonemap_mode,
					};

					const resource_entry_t* lut_entry = rm.find_entry(post_process->lut_texture);

					if (lut_entry != nullptr && lut_entry->type == resource_type_e::texture)
					{
						const texture_runtime_t& lut		   = *rm.get_memory().get<texture_runtime_t>(lut_entry->runtime);
						const u32				 edge		   = lut.header.size.y;
						const bool				 valid_layout  = edge >= 2 && edge <= 128 && lut.header.size.x == edge * edge;
						const bool				 valid_storage = !lut.header.is_linear && lut.header.mip_count == 1 && !lut.header.use_streaming && lut.header.compression != texture_compression_e::block;

						if (valid_layout && valid_storage && lut.residency == texture_residency_e::resident)
							snapshot.post_process.lut_texture = rm.get_memory().get<texture_internals_t>(lut_entry->internals)->texture;
					}
				}
			}
		}

		// extract environment
		{
			const ecs_component_table_ref_t table_refs[] = {
				alive_table.ref(),
				environment_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_environment_t& environment = row.get<component_environment_t>(1);

				snapshot.environment.intensity	   = environment.intensity;
				snapshot.environment.ambient_color = environment.ambient_color.to_vector();
				snapshot.environment.debug_view	   = environment.debug_view;
				snapshot.environment.gi			   = environment.gi;

				const resource_entry_t* material_entry = rm.find_entry(environment.skybox_material);

				if (material_entry == nullptr || material_entry->type != resource_type_e::material)
					break;

				const material_runtime_t* material_runtime = rm.get_memory().get<material_runtime_t>(material_entry->runtime);
				const resource_entry_t*	  shader_entry	   = rm.find_entry(material_runtime->shader_guid);

				if (shader_entry == nullptr || shader_entry->type != resource_type_e::shader)
					break;

				const shader_runtime_t* shader_runtime = rm.get_memory().get<shader_runtime_t>(shader_entry->runtime);

				if (shader_runtime->type != shader_type_e::skybox_shader)
					break;

				const u32 material_index = push_material_from_guid(material_guid_to_index, snapshot, environment.skybox_material);

				if (material_index == UINT32_MAX)
					break;

				snapshot.environment.material_index = material_index;
				break;
			}
		}

		// extract fog
		{
			const ecs_component_table_ref_t table_refs[] = {
				alive_table.ref(),
				fog_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_fog_t& fog = row.get<component_fog_t>(1);

				snapshot.fog = {
					.color			= fog.color.to_vector(),
					.intensity		= fog.intensity,
					.density		= fog.density,
					.start_distance = fog.start_distance,
					.end_distance	= fog.end_distance,
					.height			= fog.height,
					.height_falloff = fog.height_falloff,
					.max_opacity	= fog.max_opacity,
					.type			= static_cast<stock_world_renderer_fog_type_e>(fog.type),
				};
				break;
			}
		}

		// lights.
		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				light_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				if (snapshot.lights.full())
					break;

				const component_system_transform_t& transform = row.get<component_system_transform_t>(0);
				const component_light_t&			light	  = row.get<component_light_t>(2);

				render_resource_handle_t cookie_texture = {};

				if (light.type != light_type_e::directional && light.cookie_texture != NULL_RESOURCE_HANDLE)
				{
					const texture_internals_t* cookie = rm.find_internals<texture_internals_t>(light.cookie_texture);

					if (cookie != nullptr)
						cookie_texture = cookie->texture;
				}

				snapshot.lights.push_back({
					.prev_rot				 = transform.prev_abs_rot,
					.rot					 = transform.abs_rot,
					.cookie_texture			 = cookie_texture,
					.prev_pos				 = transform.prev_abs_pos,
					.intensity				 = light.intensity,
					.pos					 = transform.abs_pos,
					.range					 = light.range,
					.color					 = {light.color.x, light.color.y, light.color.z},
					.inner_cone_degrees		 = light.inner_cone_degrees,
					.outer_cone_degrees		 = light.outer_cone_degrees,
					.area_width				 = light.area_size.x,
					.area_height			 = light.area_size.y,
					.area_shadow_fov_degrees = light.area_shadow_fov_degrees,
					.directional_shadows	 = light.directional_shadows,
					.shadow_near_plane		 = light.shadow_near_plane,
					.shadow_bias			 = light.shadow_bias,
					.shadow_normal_bias		 = light.shadow_normal_bias,
					.stable_id				 = row.id,
					.shadow_resolution		 = light.shadow_resolution,
					.type					 = static_cast<u8>(light.type),
					.flags					 = light.two_sided != 0 ? static_cast<u8>(1) : static_cast<u8>(0),
					.cast_shadows			 = light.cast_shadows,
				});
			}
		}

		// reflection probes.
		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				reflection_probe_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				if (snapshot.reflection_probes.full())
					break;

				const component_system_transform_t& transform		 = row.get<component_system_transform_t>(0);
				const component_reflection_probe_t& reflection_probe = row.get<component_reflection_probe_t>(2);

				if (snapshot.environment.gi.environment_probe != NULL_ENTITY_GUID)
				{
					if (world.get_entity_guid(row.id) == snapshot.environment.gi.environment_probe)
						snapshot.environment.gi_environment_probe_id = row.id;
				}

				snapshot.reflection_probes.push_back({
					.prev_rot				= transform.prev_abs_rot,
					.rot					= transform.abs_rot,
					.prev_pos				= transform.prev_abs_pos,
					.diffuse_intensity		= reflection_probe.diffuse_intensity,
					.pos					= transform.abs_pos,
					.specular_intensity		= reflection_probe.specular_intensity,
					.prev_scale				= transform.prev_abs_scale,
					.scale					= transform.abs_scale,
					.resolution				= reflection_probe.resolution,
					.extents				= reflection_probe.extents,
					.max_distance			= reflection_probe.max_distance,
					.near_plane				= reflection_probe.near_plane,
					.far_plane				= reflection_probe.far_plane,
					.stable_id				= row.id,
					.generation				= reflection_probe.generation,
					.realtime_tick_interval = reflection_probe.realtime_tick_interval,
					.capture_type			= static_cast<stock_world_renderer_reflection_probe_capture_type_e>(reflection_probe.capture_type),
					.capture_mode			= static_cast<stock_world_renderer_reflection_probe_capture_mode_e>(reflection_probe.capture_mode),
					.is_global				= reflection_probe.is_global ? static_cast<u8>(1) : static_cast<u8>(0),
					.disabled				= disabled_table.has(row.id) ? static_cast<u8>(1) : static_cast<u8>(0),
				});
			}
		}

		// extract mesh renderers
		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				mesh_renderer_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_system_transform_t& transform	  = row.get<component_system_transform_t>(0);
				const component_mesh_renderer_t&	mesh_renderer = row.get<component_mesh_renderer_t>(2);

				if (mesh_renderer.mesh == NULL_RESOURCE_HANDLE)
					continue;

				const resource_entry_t* entry = rm.find_entry(mesh_renderer.mesh);

				if (entry == nullptr)
					continue;

				const mesh_runtime_t*			mesh_runtime   = rm_aux.get<mesh_runtime_t>(entry->runtime);
				const mesh_internals_t*			mesh_internals = rm_aux.get<mesh_internals_t>(entry->internals);
				const mesh_primitive_runtime_t* primitives	   = rm_aux.get<mesh_primitive_runtime_t>(mesh_runtime->primitives);

				const render_resource_handle_t vtx				= mesh_internals->vertex_buffer;
				const render_resource_handle_t idx				= mesh_internals->index_buffer;
				const component_system_aabb_t& system_aabb		= aabb_table.get_as_const<component_system_aabb_t>(row.id);
				const u8					   renderable_flags = (system_aabb.is_world_space ? stock_world_renderer_renderable_flag_world_space_aabb : stock_world_renderer_renderable_flag_none) |
																  (view_model_table.has(row.id) ? stock_world_renderer_renderable_flag_view_model : stock_world_renderer_renderable_flag_none) |
																  (mesh_renderer.dynamic_gi ? stock_world_renderer_renderable_flag_dynamic_gi : stock_world_renderer_renderable_flag_none);

				for (u32 i = 0; i < mesh_runtime->primitive_count; i++)
				{
					if (snapshot.mesh_draws.full())
						break;

					const mesh_primitive_runtime_t& prim = primitives[i];

					if (mesh_renderer.materials.size() <= prim.material_index)
						continue;

					const resource_handle_t mat_handle = mesh_renderer.materials[prim.material_index];

					const u32 draw_material_index = push_material_from_guid(material_guid_to_index, snapshot, mat_handle);

					if (draw_material_index == UINT32_MAX)
						continue;

					const u32 entity_index = push_render_object(entity_to_render_id, snapshot, row.id, transform_table, world);

					if (entity_index == UINT32_MAX)
						break;

					// mesh draw
					stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws.emplace_back();

					draw.vertex_buffer		 = vtx;
					const bool alpha_cutoff	 = snapshot.materials[draw_material_index].use_alpha_cutoff != 0;
					draw.depth_vertex_buffer = alpha_cutoff ? mesh_internals->depth_alpha_vertex_buffer : mesh_internals->depth_vertex_buffer;
					draw.depth_vertex_stride = alpha_cutoff ? mesh_internals->depth_alpha_vertex_stride : mesh_internals->depth_vertex_stride;
					draw.index_buffer		 = idx;
					draw.draw_flags			 = 0;
					draw.skinning_index		 = UINT32_MAX;
					draw.index_count		 = prim.index_count;
					draw.vertex_count		 = UINT32_MAX;
					draw.start_index		 = prim.start_index;
					draw.start_vertex		 = prim.start_vertex;
					draw.start_instance		 = 0;
					draw.vertex_stride		 = mesh_runtime->vertex_stride;
					draw.index_stride		 = mesh_runtime->index_stride;

					// renderable instance
					snapshot.renderables.push_back({
						.sort_key		= mat_handle,
						.aabb			= system_aabb.bounds,
						.payload_index	= static_cast<u32>(snapshot.mesh_draws.size() - 1),
						.material_index = draw_material_index,
						.entity_index	= entity_index,
						.pass_mask		= snapshot.materials[draw_material_index].pass_mask,
						.type			= stock_world_renderer_renderable_type_e::mesh,
						.flags			= renderable_flags,
					});
				}
			}
		}

		// extract skinned mesh renderers
		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				skinned_mesh_renderer_table.ref(),
				system_skinned_mesh_renderer_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_system_transform_t&				transform					 = row.get<component_system_transform_t>(0);
				const component_skinned_mesh_renderer_t&		skinned_mesh_renderer		 = row.get<component_skinned_mesh_renderer_t>(2);
				const component_system_skinned_mesh_renderer_t& system_skinned_mesh_renderer = row.get<component_system_skinned_mesh_renderer_t>(3);

				if (skinned_mesh_renderer.mesh == NULL_RESOURCE_HANDLE || skinned_mesh_renderer.skeleton == NULL_RESOURCE_HANDLE)
					continue;

				const resource_entry_t* entry = rm.find_entry(skinned_mesh_renderer.mesh);

				if (entry == nullptr)
					continue;

				const mesh_runtime_t*			mesh_runtime	 = rm_aux.get<mesh_runtime_t>(entry->runtime);
				const mesh_internals_t*			mesh_internals	 = rm_aux.get<mesh_internals_t>(entry->internals);
				const mesh_primitive_runtime_t* primitives		 = rm_aux.get<mesh_primitive_runtime_t>(mesh_runtime->primitives);
				const component_system_aabb_t&	system_aabb		 = aabb_table.get_as_const<component_system_aabb_t>(row.id);
				const u8						renderable_flags = (system_aabb.is_world_space ? stock_world_renderer_renderable_flag_world_space_aabb : stock_world_renderer_renderable_flag_none) |
																   (view_model_table.has(row.id) ? stock_world_renderer_renderable_flag_view_model : stock_world_renderer_renderable_flag_none);

				const render_resource_handle_t vertex_buffer  = mesh_internals->vertex_buffer;
				const render_resource_handle_t index_buffer	  = mesh_internals->index_buffer;
				u32							   skinning_index = UINT32_MAX;
				const span_t<const mat4x3_t>   bones		  = world.get_animation_processor().get_skinning_matrices(system_skinned_mesh_renderer.bone_alloc);

				if (bones.size > snapshot.bones.capacity() - snapshot.bones.size())
					continue;

				for (u32 i = 0; i < mesh_runtime->primitive_count; i++)
				{
					if (snapshot.mesh_draws.full())
						break;

					const mesh_primitive_runtime_t& prim = primitives[i];

					if (skinned_mesh_renderer.materials.size() <= prim.material_index)
						continue;

					const resource_handle_t mat_handle = skinned_mesh_renderer.materials[prim.material_index];

					const u32 draw_material_index = push_material_from_guid(material_guid_to_index, snapshot, mat_handle);

					if (draw_material_index == UINT32_MAX)
						continue;

					const u32 entity_index = push_render_object(entity_to_render_id, snapshot, row.id, transform_table, world);

					if (entity_index == UINT32_MAX)
						break;

					if (skinning_index == UINT32_MAX)
					{
						skinning_index = static_cast<u32>(snapshot.bones.size());

						snapshot.skins.push_back({
							.vertex_buffer = vertex_buffer,
							.skeleton	   = skinned_mesh_renderer.skeleton,
							.entity_index  = entity_index,
							.bone_offset   = skinning_index,
							.bone_count	   = static_cast<u32>(bones.size),
						});

						for (size_t i = 0; i < bones.size; ++i)
						{
							const mat4x3_t& bone = bones.data[i];

							snapshot.bones.push_back({
								.gpu_bone =
									{
										.model = bone.to_matrix4x4(),
									},
							});
						}
					}

					// mesh draw
					stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws.emplace_back();

					draw.vertex_buffer		 = vertex_buffer;
					const bool alpha_cutoff	 = snapshot.materials[draw_material_index].use_alpha_cutoff != 0;
					draw.depth_vertex_buffer = alpha_cutoff ? mesh_internals->depth_alpha_vertex_buffer : mesh_internals->depth_vertex_buffer;
					draw.depth_vertex_stride = alpha_cutoff ? mesh_internals->depth_alpha_vertex_stride : mesh_internals->depth_vertex_stride;
					draw.index_buffer		 = index_buffer;
					draw.draw_flags			 = 0;
					draw.skinning_index		 = skinning_index;
					draw.index_count		 = prim.index_count;
					draw.vertex_count		 = UINT32_MAX;
					draw.start_index		 = prim.start_index;
					draw.start_vertex		 = prim.start_vertex;
					draw.start_instance		 = 0;
					draw.vertex_stride		 = mesh_runtime->vertex_stride;
					draw.index_stride		 = mesh_runtime->index_stride;

					// renderable instance
					snapshot.renderables.push_back({
						.sort_key		= mat_handle,
						.aabb			= system_aabb.bounds,
						.payload_index	= static_cast<u32>(snapshot.mesh_draws.size() - 1),
						.material_index = draw_material_index,
						.entity_index	= entity_index,
						.pass_mask		= snapshot.materials[draw_material_index].pass_mask,
						.type			= stock_world_renderer_renderable_type_e::mesh,
						.flags			= renderable_flags,
					});
				}
			}
		}

		// extract sprite renderers
		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				sprite_renderer_table.ref(),
				system_sprite_renderer_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				if (snapshot.sprite_draws.full())
					break;

				const component_sprite_renderer_t&		  sprite		   = row.get<component_sprite_renderer_t>(2);
				const component_system_sprite_renderer_t& system_sprite	   = row.get<component_system_sprite_renderer_t>(3);
				const material_runtime_t*				  material_runtime = rm.find_runtime<material_runtime_t>(sprite.material);

				if (material_runtime == nullptr)
					continue;

				const shader_runtime_t* shader_runtime = rm.find_runtime<shader_runtime_t>(material_runtime->shader_guid);

				if (shader_runtime == nullptr || (shader_runtime->type != shader_type_e::sprite_lit_shader && shader_runtime->type != shader_type_e::sprite_unlit_shader))
					continue;

				const u32 material_index = push_material_from_guid(material_guid_to_index, snapshot, sprite.material);

				if (material_index == UINT32_MAX)
					continue;

				const f32 frame_width  = system_sprite.uv_size.x * static_cast<f32>(system_sprite.texture_size.x);
				const f32 frame_height = system_sprite.uv_size.y * static_cast<f32>(system_sprite.texture_size.y);
				const f32 aspect	   = frame_width / frame_height;
				const u32 entity_index = push_render_object(entity_to_render_id, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				const u32 sprite_index = static_cast<u32>(snapshot.sprite_draws.size());

				// sprite draw
				snapshot.sprite_draws.push_back({
					.texture		  = system_sprite.texture,
					.uv_start		  = system_sprite.uv_start,
					.uv_size		  = system_sprite.uv_size,
					.size			  = {aspect, 1.0f},
					.is_linear_sample = static_cast<u8>(sprite.is_linear_sample),
				});

				// renderable instance
				snapshot.renderables.push_back({
					.sort_key		= sprite.material,
					.aabb			= aabb_table.get_as_const<component_system_aabb_t>(row.id).bounds,
					.payload_index	= sprite_index,
					.material_index = material_index,
					.entity_index	= entity_index,
					.pass_mask		= snapshot.materials[material_index].pass_mask,
					.type			= stock_world_renderer_renderable_type_e::sprite,
				});
			}
		}

		// collect line paths
		{
			const ecs_component_table_t&	line_table = world.get_component_table<component_line_renderer_t>();
			const ecs_component_table_ref_t refs[]	   = {transform_table.ref(), alive_table.ref(), line_table.ref(), !disabled_table.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				if (snapshot.lines.full() || snapshot.renderables.full())
					break;

				const component_line_renderer_t& line = row.get<component_line_renderer_t>(2);

				if (line.positions.size() < 2)
					continue;

				const material_runtime_t* material = rm.find_runtime<material_runtime_t>(line.material);

				if (material == nullptr)
					continue;

				const shader_runtime_t* shader = rm.find_runtime<shader_runtime_t>(material->shader_guid);

				if (shader == nullptr)
					continue;

				if (shader->type != shader_type_e::line_shader)
					continue;

				const u32 material_index = push_material_from_guid(material_guid_to_index, snapshot, line.material);

				if (material_index == UINT32_MAX)
					continue;

				const u32 entity_index = push_render_object(entity_to_render_id, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				const u32					 line_index = static_cast<u32>(snapshot.lines.size());
				stock_world_renderer_line_t& draw		= snapshot.lines.emplace_back();
				draw.start_color						= line.start_color.to_vector();
				draw.end_color							= line.end_color.to_vector();
				draw.start_width						= math::max(line.start_width, 0.0f);
				draw.end_width							= math::max(line.end_width, 0.0f);
				draw.texture_tiling						= line.texture_tiling;
				draw.closed								= line.closed;
				draw.entity_id							= row.id;
				draw.entity_index						= line.world_space ? UINT32_MAX : entity_index;

				for (const vec3f_t& point : line.positions)
				{
					if (draw.point_count != 0)
					{
						const vec4f_t& previous = draw.points[draw.point_count - 1];

						if ((point - vec3f_t{previous.x, previous.y, previous.z}).magnitude_sqr() < 0.00000001f)
							continue;
					}

					draw.points[draw.point_count++] = {point.x, point.y, point.z, 0.0f};
				}

				if (draw.closed != 0 && draw.point_count > 1)
				{
					const vec4f_t& first = draw.points[0];
					const vec4f_t& last	 = draw.points[draw.point_count - 1];

					if ((vec3f_t{first.x, first.y, first.z} - vec3f_t{last.x, last.y, last.z}).magnitude_sqr() < 0.00000001f)
						--draw.point_count;
				}

				if (draw.point_count < 2)
				{
					snapshot.lines.pop_back();
					continue;
				}

				snapshot.renderables.push_back({
					.sort_key		= line.material,
					.aabb			= aabb_table.get_as_const<component_system_aabb_t>(row.id).bounds,
					.payload_index	= line_index,
					.material_index = material_index,
					.entity_index	= entity_index,
					.pass_mask		= snapshot.materials[material_index].pass_mask & ~stock_world_renderer_pass_flags_shadow,
					.type			= stock_world_renderer_renderable_type_e::line,
					.flags			= stock_world_renderer_renderable_flag_world_space_aabb,
				});
			}
		}

		// extract particle emitters
		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				particle_emitter_table.ref(),
				system_particle_emitter_table.ref(),
				!disabled_table.ref(),
			};

			const chunk_allocator_t& particle_memory = world.get_particle_simulation().get_memory();

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				if (snapshot.particles.full())
					break;

				if (snapshot.particle_draws.full())
					break;

				const component_system_transform_t&		   transform	  = row.get<component_system_transform_t>(0);
				const component_particle_emitter_t&		   emitter		  = row.get<component_particle_emitter_t>(2);
				const component_system_particle_emitter_t& system_emitter = row.get<component_system_particle_emitter_t>(3);

				if (system_emitter.particle_count == 0)
					continue;

				const material_runtime_t* material_runtime = rm.find_runtime<material_runtime_t>(emitter.material);

				if (material_runtime == nullptr || material_runtime->texture_count == 0 || material_runtime->texture_types[0] != shader_texture_type_e::sprite)
					continue;

				const shader_runtime_t* shader_runtime = rm.find_runtime<shader_runtime_t>(material_runtime->shader_guid);

				if (shader_runtime == nullptr || shader_runtime->type != shader_type_e::particle_shader)
					continue;

				const sprite_runtime_t* sprite_runtime = rm.find_runtime<sprite_runtime_t>(material_runtime->texture_guids[0]);

				if (sprite_runtime == nullptr)
					continue;

				const u32 material_index = push_material_from_guid(material_guid_to_index, snapshot, emitter.material);

				if (material_index == UINT32_MAX)
					continue;

				const u32 entity_index = push_render_object(entity_to_render_id, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				const u32 particle_count = std::min(system_emitter.particle_count, static_cast<u32>(snapshot.particles.capacity() - snapshot.particles.size()));

				const curve_runtime_t* size_curve	  = emitter.size_over_lifetime != NULL_RESOURCE_HANDLE ? rm.find_runtime<curve_runtime_t>(emitter.size_over_lifetime) : nullptr;
				const curve_runtime_t* opacity_curve  = emitter.opacity_over_lifetime != NULL_RESOURCE_HANDLE ? rm.find_runtime<curve_runtime_t>(emitter.opacity_over_lifetime) : nullptr;
				const curve_runtime_t* color_curve	  = emitter.color_over_lifetime != NULL_RESOURCE_HANDLE ? rm.find_runtime<curve_runtime_t>(emitter.color_over_lifetime) : nullptr;
				const u32			   particle_start = static_cast<u32>(snapshot.particles.size());

				const particle_state_t* particles = particle_memory.get<particle_state_t>(system_emitter.particles);

				for (u32 particle_index = 0; particle_index < particle_count; ++particle_index)
				{
					const particle_state_t& particle		   = particles[particle_index];
					const f32				normalized_age	   = particle.age / particle.lifetime;
					const f32				size_multiplier	   = math::max((size_curve != nullptr ? size_curve->sample(normalized_age).x : 1.0f) * emitter.size_amplitude, 0.0f);
					const f32				opacity_multiplier = math::max((opacity_curve != nullptr ? opacity_curve->sample(normalized_age).x : 1.0f) * emitter.opacity_amplitude, 0.0f);
					const vec4f_t			color_curve_sample = color_curve != nullptr ? color_curve->sample(normalized_age) : vec4f_t{1.0f, 1.0f, 1.0f, 1.0f};
					const vec4f_t			color_amplitude	   = emitter.color_amplitude.to_vector();
					const vec4f_t			start_color		   = particle.start_color.to_vector();
					const vec3f_t			position		   = emitter.simulation_space == particle_simulation_space_e::world ? particle.position : transform.abs_mat * particle.position;
					const vec3f_t			previous_position  = emitter.simulation_space == particle_simulation_space_e::world ? particle.previous_position : transform.prev_abs_mat * particle.previous_position;
					const vec3f_t			velocity		   = emitter.simulation_space == particle_simulation_space_e::world ? particle.velocity : transform.abs_rot * particle.velocity;

					snapshot.particles.push_back({
						.position		   = position,
						.rotation		   = particle.rotation,
						.previous_position = previous_position,
						.size			   = particle.start_size * size_multiplier,
						.velocity		   = velocity,
						.color =
							{
								start_color.x * color_curve_sample.x * color_amplitude.x,
								start_color.y * color_curve_sample.y * color_amplitude.y,
								start_color.z * color_curve_sample.z * color_amplitude.z,
								start_color.w * color_curve_sample.w * color_amplitude.w * opacity_multiplier,
							},
					});
				}

				const f32 frame_width		  = sprite_runtime->uv_size.x * static_cast<f32>(sprite_runtime->header.size.x);
				const f32 frame_height		  = sprite_runtime->uv_size.y * static_cast<f32>(sprite_runtime->header.size.y);
				const u32 particle_draw_index = static_cast<u32>(snapshot.particle_draws.size());
				u32		  pass_mask			  = stock_world_renderer_pass_flags_forward | stock_world_renderer_pass_flags_id;

				if ((snapshot.materials[material_index].pass_mask & stock_world_renderer_pass_flags_reflections) != 0)
					pass_mask |= stock_world_renderer_pass_flags_reflections;

				snapshot.particle_draws.push_back({
					.uv_start		  = vec2f_t::zero,
					.uv_size		  = sprite_runtime->uv_size,
					.particle_start	  = particle_start,
					.particle_count	  = particle_count,
					.aspect			  = frame_width / frame_height,
					.velocity_stretch = math::max(emitter.velocity_stretch, 0.0f),
					.alignment		  = static_cast<u8>(emitter.alignment),
				});

				snapshot.renderables.push_back({
					.sort_key		= emitter.material,
					.aabb			= aabb_table.get_as_const<component_system_aabb_t>(row.id).bounds,
					.payload_index	= particle_draw_index,
					.material_index = material_index,
					.entity_index	= entity_index,
					.pass_mask		= pass_mask,
					.type			= stock_world_renderer_renderable_type_e::particle,
					.flags			= stock_world_renderer_renderable_flag_world_space_aabb,
				});
			}
		}

		if (snapshot.lights.size() > 1)
			std::sort(snapshot.lights.begin(), snapshot.lights.end(), [](const stock_world_renderer_light_t& l0, const stock_world_renderer_light_t& l1) -> bool { return l0.type < l1.type; });
	}
}
