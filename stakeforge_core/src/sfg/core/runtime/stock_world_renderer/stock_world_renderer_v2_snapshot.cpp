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

#include "stock_world_renderer_v2_snapshot.hpp"

#include "core/data/frame_hash_map.hpp"
#include "core/io/assert.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/cubemap.hpp"
#include "core/runtime/resources/material.hpp"
#include "core/runtime/resources/material_def.hpp"
#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/runtime/resources/sprite.hpp"
#include "core/runtime/resources/texture.hpp"
#include "core/runtime/resources/texture_sampler.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/system_components.hpp"
#include "core/runtime/world/world.hpp"
#include "core/runtime/world/world_debug_draw_config.hpp"
#include "core/runtime/world/world_util.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

#include <algorithm>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		template <bool retain> void update_snapshot_resources(const stock_world_renderer_v2_snapshot_t& snapshot)
		{
			render_resources_t& resources	= render_resources_t::get();
			constexpr auto		resource_op = retain ? &render_resources_t::retain_resource : &render_resources_t::release_resource;
			constexpr auto		texture_op	= retain ? &render_resources_t::retain_texture : &render_resources_t::release_texture;
			constexpr auto		sampler_op	= retain ? &render_resources_t::retain_sampler : &render_resources_t::release_sampler;
			constexpr auto		shader_op	= retain ? &render_resources_t::retain_shader : &render_resources_t::release_shader;
			constexpr auto		mesh_op		= retain ? &render_resources_t::retain_mesh : &render_resources_t::release_mesh;
			constexpr auto		canvas_op	= retain ? &ui::vg_draw_snapshot_t::retain_resources : &ui::vg_draw_snapshot_t::release_resources;

			if (!snapshot.post_process.lut_texture.is_null())
				(resources.*texture_op)(snapshot.post_process.lut_texture);

			for (const stock_world_renderer_v2_shader_t& shader : snapshot.shaders)
			{
				for (u32 i = 0; i < shader.pso_count; ++i)
					(resources.*shader_op)(shader.psos[i]);
			}

			for (const stock_world_renderer_v2_material_t& material : snapshot.materials)
			{
				for (const render_resource_handle_t buffer : material.material_buffers)
				{
					if (!buffer.is_null())
						(resources.*resource_op)(buffer);
				}

				for (u32 i = 0; i < material.texture_count; ++i)
				{
					(resources.*texture_op)(material.material_textures[i]);
					(resources.*sampler_op)(material.material_samplers[i]);
				}
			}

			for (const stock_world_renderer_v2_skin_t& skin : snapshot.skins)
			{
				if (!skin.mesh_handle.is_null())
					(resources.*mesh_op)(skin.mesh_handle);
			}

			for (const stock_world_renderer_v2_mesh_draw_t& draw : snapshot.mesh_draws)
				(resources.*mesh_op)(draw.mesh_handle);

			for (const stock_world_renderer_v2_sprite_draw_t& draw : snapshot.sprite_draws)
				(resources.*texture_op)(draw.texture);

			for (const stock_world_renderer_v2_light_t& light : snapshot.lights)
			{
				if (!light.cookie_texture.is_null())
					(resources.*texture_op)(light.cookie_texture);
			}

			for (const world_debug_texture_t& texture : snapshot.debug_draw.textures)
				(resources.*texture_op)(texture.texture);

			(snapshot.canvas.before_post_process.get_snapshot().*canvas_op)();
			(snapshot.canvas.after_post_process.get_snapshot().*canvas_op)();
		}

		u32 push_shader(frame_hash_map_t<resource_handle_t, u32>& shader_guid_to_index, stock_world_renderer_v2_snapshot_t& snapshot, resource_handle_t shader_guid, const shader_internals_t& shader)
		{
			auto it = shader_guid_to_index.find(shader_guid);

			if (it != shader_guid_to_index.end())
				return it->second;

			if (snapshot.shaders.full())
				return UINT32_MAX;

			const u32 idx					  = static_cast<u32>(snapshot.shaders.size());
			shader_guid_to_index[shader_guid] = idx;

			stock_world_renderer_v2_shader_t& out_shader = snapshot.shaders.emplace_back();
			out_shader.pso_count						 = shader.pso_count;

			for (u32 i = 0; i < shader.pso_count; ++i)
			{
				out_shader.psos[i]		= shader.psos[i];
				out_shader.pso_flags[i] = shader.pso_flags[i].value();
			}

			return idx;
		}

		u32 push_material(frame_hash_map_t<resource_handle_t, u32>& shader_guid_to_index, frame_hash_map_t<resource_handle_t, u32>& material_guid_to_index, stock_world_renderer_v2_snapshot_t& snapshot, resource_handle_t mat_handle)
		{
			auto it = material_guid_to_index.find(mat_handle);

			if (it != material_guid_to_index.end())
				return it->second;

			if (snapshot.materials.full())
				return UINT32_MAX;

			const resource_manager_t&  rm		 = resource_manager_t::get();
			const chunk_allocator32_t& rm_aux	 = rm.get_memory();
			const resource_entry_t*	   mat_entry = rm.find_entry(mat_handle);

			if (mat_entry == nullptr || mat_entry->type != resource_type_e::material)
				return UINT32_MAX;

			const material_runtime_t*	mat_runtime	  = rm_aux.get<material_runtime_t>(mat_entry->runtime);
			const material_internals_t* mat_internals = rm_aux.get<material_internals_t>(mat_entry->internals);
			const shader_internals_t*	shader		  = rm.find_internals<shader_internals_t>(mat_runtime->shader_guid);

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

			const u32 shader_index = push_shader(shader_guid_to_index, snapshot, mat_runtime->shader_guid, *shader);

			if (shader_index == UINT32_MAX)
				return UINT32_MAX;

			const u32 idx					   = static_cast<u32>(snapshot.materials.size());
			material_guid_to_index[mat_handle] = idx;

			stock_world_renderer_v2_material_t& render_mat = snapshot.materials.emplace_back();
			render_mat.shader_index						   = shader_index;
			render_mat.texture_count					   = mat_runtime->texture_count;
			render_mat.double_sided						   = mat_runtime->double_sided;
			render_mat.use_alpha_cutoff					   = mat_runtime->use_alpha_cutoff;
			render_mat.pass_mask						   = stock_world_renderer_v2_pass_flag_id;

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
			render_mat.pass_mask |= is_opaque ? stock_world_renderer_v2_pass_flag_gbuffer : stock_world_renderer_v2_pass_flag_forward;

			if (is_opaque)
				render_mat.pass_mask |= stock_world_renderer_v2_pass_flag_depth;

			if (mat_runtime->write_shadows != 0)
				render_mat.pass_mask |= stock_world_renderer_v2_pass_flag_shadow;

			if (mat_runtime->write_reflections != 0)
				render_mat.pass_mask |= stock_world_renderer_v2_pass_flag_reflections;

			for (u8 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
				render_mat.material_buffers[frame_index] = mat_internals->parameter_buffers[frame_index];

			const render_resources_t& render_resources = render_resources_t::get();

			for (u32 j = 0; j < mat_runtime->texture_count; ++j)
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
					render_mat.material_textures[j]			   = sprite_internals != nullptr ? sprite_internals->texture : render_resources.get_invalid_texture();
					break;
				}
				default: {
					const texture_internals_t* texture_internals = rm.find_internals<texture_internals_t>(mat_runtime->texture_guids[j]);
					render_mat.material_textures[j]				 = texture_internals != nullptr ? texture_internals->texture : render_resources.get_invalid_texture();
					break;
				}
				}

				render_mat.material_samplers[j] = render_resources.get_default_linear_sampler();

				if (mat_runtime->sampler_count != 0)
				{
					const u32						   sampler_index	 = j < mat_runtime->sampler_count ? j : mat_runtime->sampler_count - 1;
					const texture_sampler_internals_t* sampler_internals = rm.find_internals<texture_sampler_internals_t>(mat_runtime->sampler_guids[sampler_index]);
					render_mat.material_samplers[j]						 = sampler_internals != nullptr ? sampler_internals->sampler : render_resources.get_default_linear_sampler();
				}
			}

			return idx;
		}

		u32 push_entity(frame_hash_map_t<entity_id_t, u32>& entity_to_index, stock_world_renderer_v2_snapshot_t& snapshot, entity_id_t id, const ecs_component_table_t& transform_table, const world_t& world)
		{
			auto it = entity_to_index.find(id);

			if (it != entity_to_index.end())
				return it->second;

			if (snapshot.entities.full())
				return UINT32_MAX;

			const u32 emplaced_id = static_cast<u32>(snapshot.entities.size());
			entity_to_index[id]	  = emplaced_id;

			const component_system_transform_t& transform = transform_table.get_as_const<component_system_transform_t>(id);
			stock_world_renderer_v2_entity_t&	entity	  = snapshot.entities.emplace_back();
			entity.guid									  = world.get_entity_guid(id);
			entity.prev_rot								  = transform.prev_abs_rot;
			entity.rot									  = transform.abs_rot;
			entity.prev_pos								  = transform.prev_abs_pos;
			entity.pos									  = transform.abs_pos;
			entity.prev_scale							  = transform.prev_abs_scale;
			entity.scale								  = transform.abs_scale;
			entity.entity_id							  = id;

			return emplaced_id;
		}
	}

	void stock_world_renderer_v2_snapshot_t::init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config)
	{
		const u32 sprite_count		  = std::min(config.sprite_max, config.entity_max);
		const u32 particle_draw_count = std::min(config.particle_max, config.entity_max);
		const u32 line_count		  = std::min(config.line_max, config.entity_max);

		shaders.init(config.material_max);
		materials.init(config.material_max);
		entities.init(config.entity_max);
		bones.init(config.bone_max);
		skins.init(std::min(config.mesh_draw_max, config.entity_max));
		lights.init(config.light_max);
		reflection_probes.init(config.reflection_probe_max);
		mesh_draws.init(config.mesh_draw_max);
		sprite_draws.init(sprite_count);
		line_draws.init(line_count);
		lines.init(line_count);
		particle_draws.init(particle_draw_count);
		particles.init(config.particle_max);

		debug_draw.init(debug_draw_config);
		canvas.init(config);
	}

	void stock_world_renderer_v2_snapshot_t::uninit()
	{
		release_resources();

		shaders.uninit();
		materials.uninit();
		entities.uninit();
		bones.uninit();
		skins.uninit();
		lights.uninit();
		reflection_probes.uninit();
		mesh_draws.uninit();
		sprite_draws.uninit();
		line_draws.uninit();
		lines.uninit();
		particle_draws.uninit();
		particles.uninit();

		debug_draw.uninit();
		canvas.uninit();

		timing		 = {};
		shadows		 = {};
		main_view	 = {};
		environment	 = {};
		fog			 = {};
		post_process = {};
	}

	void stock_world_renderer_v2_snapshot_t::retain_resources()
	{
		SFG_ASSERT(!resources_retained);

		update_snapshot_resources<true>(*this);
		resources_retained = true;
	}

	void stock_world_renderer_v2_snapshot_t::release_resources()
	{
		if (!resources_retained)
			return;

		update_snapshot_resources<false>(*this);
		resources_retained = false;
	}

	void stock_world_renderer_v2_snapshot_t::produce(world_t& world, stock_world_renderer_v2_snapshot_t& snapshot, const project_settings_t& project_settings)
	{
		ZoneScoped;

		snapshot.shadows = project_settings.shadows;

		snapshot.shaders.resize(0);
		snapshot.materials.resize(0);
		snapshot.entities.resize(0);
		snapshot.bones.resize(0);
		snapshot.skins.resize(0);
		snapshot.lights.resize(0);
		snapshot.reflection_probes.resize(0);
		snapshot.mesh_draws.resize(0);
		snapshot.sprite_draws.resize(0);
		snapshot.line_draws.resize(0);
		snapshot.lines.resize(0);
		snapshot.particle_draws.resize(0);
		snapshot.particles.resize(0);
		snapshot.environment  = {};
		snapshot.fog		  = {};
		snapshot.post_process = {};

		const ecs_component_table_t& transform_table					= world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_t& aabb_table							= world.get_component_table(type_id_t<component_system_aabb_t>::value);
		const ecs_component_table_t& alive_table						= world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t& camera_table						= world.get_component_table(type_id_t<component_camera_t>::value);
		const ecs_component_table_t& disabled_table						= world.get_component_table(type_id_t<component_disabled_t>::value);
		const ecs_component_table_t& light_table						= world.get_component_table(type_id_t<component_light_t>::value);
		const ecs_component_table_t& mesh_renderer_table				= world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		const ecs_component_table_t& skinned_mesh_renderer_table		= world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& system_skinned_mesh_renderer_table = world.get_component_table(type_id_t<component_system_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& view_model_table					= world.get_component_table(type_id_t<component_view_model_t>::value);

		const resource_manager_t&  rm	  = resource_manager_t::get();
		const chunk_allocator32_t& rm_aux = rm.get_memory();

		frame_hash_map_t<entity_id_t, u32>		 entity_to_index		= {};
		frame_hash_map_t<resource_handle_t, u32> shader_guid_to_index	= {};
		frame_hash_map_t<resource_handle_t, u32> material_guid_to_index = {};

		{
			const entity_id_t camera_entity = world_util_t::get_active_camera(world);

			if (camera_entity != NULL_ENTITY_ID)
			{
				const component_camera_t&			cam	  = camera_table.get_as_const<component_camera_t>(camera_entity);
				const component_system_transform_t& trans = transform_table.get_as_const<component_system_transform_t>(camera_entity);

				snapshot.main_view = {
					.pos		 = trans.abs_pos,
					.rot		 = trans.abs_rot,
					.prev_pos	 = trans.prev_abs_pos,
					.prev_rot	 = trans.prev_abs_rot,
					.near_plane	 = cam.near_plane,
					.far_plane	 = cam.far_plane,
					.fov_degrees = cam.fov_degrees,
				};
			}
		}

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

			if (snapshot.lights.size() > 1)
				std::sort(snapshot.lights.begin(), snapshot.lights.end(), [](const stock_world_renderer_v2_light_t& l0, const stock_world_renderer_v2_light_t& l1) -> bool { return l0.type < l1.type; });
		}

		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				mesh_renderer_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_mesh_renderer_t& mesh_renderer = row.get<component_mesh_renderer_t>(2);

				if (mesh_renderer.mesh == NULL_RESOURCE_HANDLE)
					continue;

				const resource_entry_t* entry = rm.find_entry(mesh_renderer.mesh);

				if (entry == nullptr)
					continue;

				const mesh_runtime_t*	mesh_runtime   = rm_aux.get<mesh_runtime_t>(entry->runtime);
				const mesh_internals_t* mesh_internals = rm_aux.get<mesh_internals_t>(entry->internals);

				if (mesh_internals->mesh_handle.is_null())
					continue;

				const mesh_primitive_runtime_t* primitives	= rm_aux.get<mesh_primitive_runtime_t>(mesh_runtime->primitives);
				const component_system_aabb_t&	system_aabb = aabb_table.get_as_const<component_system_aabb_t>(row.id);

				const u8 renderable_flags = (system_aabb.is_world_space ? stock_world_renderer_v2_renderable_flag_world_space_aabb : stock_world_renderer_v2_renderable_flag_none) |
											(view_model_table.has(row.id) ? stock_world_renderer_v2_renderable_flag_view_model : stock_world_renderer_v2_renderable_flag_none) |
											(mesh_renderer.dynamic_gi ? stock_world_renderer_v2_renderable_flag_dynamic_gi : stock_world_renderer_v2_renderable_flag_none);

				for (u32 i = 0; i < mesh_runtime->primitive_count; ++i)
				{
					if (snapshot.mesh_draws.full())
						break;

					const mesh_primitive_runtime_t& prim = primitives[i];

					if (mesh_renderer.materials.size() <= prim.material_index)
						continue;

					const resource_handle_t mat_handle			= mesh_renderer.materials[prim.material_index];
					const u32				draw_material_index = push_material(shader_guid_to_index, material_guid_to_index, snapshot, mat_handle);

					if (draw_material_index == UINT32_MAX)
						continue;

					const u32 entity_index = push_entity(entity_to_index, snapshot, row.id, transform_table, world);

					if (entity_index == UINT32_MAX)
						break;

					const stock_world_renderer_v2_material_t& mat = snapshot.materials[draw_material_index];

					snapshot.mesh_draws.push_back({
						.aabb			= system_aabb.bounds,
						.mesh_handle	= mesh_internals->mesh_handle,
						.entity_index	= entity_index,
						.material_index = draw_material_index,
						.shader_index	= mat.shader_index,
						.skinning_index = UINT32_MAX,
						.index_count	= prim.index_count,
						.start_index	= prim.start_index,
						.start_vertex	= prim.start_vertex,
						.pass_mask		= mat.pass_mask,
						.flags			= renderable_flags,
					});
				}
			}
		}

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
				const component_skinned_mesh_renderer_t&		skinned_mesh_renderer		 = row.get<component_skinned_mesh_renderer_t>(2);
				const component_system_skinned_mesh_renderer_t& system_skinned_mesh_renderer = row.get<component_system_skinned_mesh_renderer_t>(3);

				if (skinned_mesh_renderer.mesh == NULL_RESOURCE_HANDLE || skinned_mesh_renderer.skeleton == NULL_RESOURCE_HANDLE)
					continue;

				const resource_entry_t* entry = rm.find_entry(skinned_mesh_renderer.mesh);

				if (entry == nullptr)
					continue;

				const mesh_runtime_t*	mesh_runtime   = rm_aux.get<mesh_runtime_t>(entry->runtime);
				const mesh_internals_t* mesh_internals = rm_aux.get<mesh_internals_t>(entry->internals);

				if (mesh_internals->mesh_handle.is_null())
					continue;

				const span_t<const mat4x3_t> bones = world.get_animation_processor().get_skinning_matrices(system_skinned_mesh_renderer.bone_alloc);

				if (snapshot.skins.full() || bones.size > snapshot.bones.capacity() - snapshot.bones.size())
					continue;

				const mesh_primitive_runtime_t* primitives	= rm_aux.get<mesh_primitive_runtime_t>(mesh_runtime->primitives);
				const component_system_aabb_t&	system_aabb = aabb_table.get_as_const<component_system_aabb_t>(row.id);

				const u8 renderable_flags = (system_aabb.is_world_space ? stock_world_renderer_v2_renderable_flag_world_space_aabb : stock_world_renderer_v2_renderable_flag_none) |
											(view_model_table.has(row.id) ? stock_world_renderer_v2_renderable_flag_view_model : stock_world_renderer_v2_renderable_flag_none);

				u32 skinning_index = UINT32_MAX;

				for (u32 i = 0; i < mesh_runtime->primitive_count; ++i)
				{
					if (snapshot.mesh_draws.full())
						break;

					const mesh_primitive_runtime_t& prim = primitives[i];

					if (skinned_mesh_renderer.materials.size() <= prim.material_index)
						continue;

					const resource_handle_t mat_handle			= skinned_mesh_renderer.materials[prim.material_index];
					const u32				draw_material_index = push_material(shader_guid_to_index, material_guid_to_index, snapshot, mat_handle);

					if (draw_material_index == UINT32_MAX)
						continue;

					const u32 entity_index = push_entity(entity_to_index, snapshot, row.id, transform_table, world);

					if (entity_index == UINT32_MAX)
						break;

					if (skinning_index == UINT32_MAX)
					{
						skinning_index = static_cast<u32>(snapshot.bones.size());

						snapshot.skins.push_back({
							.mesh_handle  = mesh_internals->mesh_handle,
							.skeleton	  = skinned_mesh_renderer.skeleton,
							.entity_index = entity_index,
							.bone_offset  = skinning_index,
							.bone_count	  = static_cast<u32>(bones.size),
						});

						for (size_t bone_index = 0; bone_index < bones.size; ++bone_index)
						{
							snapshot.bones.push_back({
								.gpu_bone =
									{
										.model = bones.data[bone_index],
									},
							});
						}
					}

					const stock_world_renderer_v2_material_t& mat = snapshot.materials[draw_material_index];

					snapshot.mesh_draws.push_back({
						.aabb			= system_aabb.bounds,
						.mesh_handle	= mesh_internals->mesh_handle,
						.entity_index	= entity_index,
						.material_index = draw_material_index,
						.shader_index	= mat.shader_index,
						.skinning_index = skinning_index,
						.index_count	= prim.index_count,
						.start_index	= prim.start_index,
						.start_vertex	= prim.start_vertex,
						.pass_mask		= mat.pass_mask,
						.flags			= renderable_flags,
					});
				}
			}
		}
	}
}
