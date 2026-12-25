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

#include "stock_world_renderer_snapshot.hpp"

#include "core/data/frame_hash_map.hpp"
#include "core/io/assert.hpp"
#include "core/math/math.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/cubemap.hpp"
#include "core/runtime/resources/curve.hpp"
#include "core/runtime/resources/material.hpp"
#include "core/runtime/resources/material_def.hpp"
#include "core/runtime/resources/mesh.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/runtime/resources/texture.hpp"
#include "core/runtime/resources/texture_sampler.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/system_components.hpp"
#include "core/runtime/world/world.hpp"
#include "core/runtime/world/world_debug_draw.hpp"
#include "core/runtime/world/world_debug_draw_config.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"

#include <algorithm>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		template <bool retain> void update_snapshot_resources(const stock_world_renderer_snapshot_t& snapshot)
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

			for (const stock_world_renderer_shader_t& shader : snapshot.shaders)
			{
				for (u32 i = 0; i < shader.pso_count; ++i)
					(resources.*shader_op)(shader.psos[i]);
			}

			for (const stock_world_renderer_material_t& material : snapshot.materials)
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

			for (const stock_world_renderer_mesh_draw_t& draw : snapshot.mesh_draws)
				(resources.*mesh_op)(draw.mesh_handle);

			for (const stock_world_renderer_sprite_draw_t& draw : snapshot.sprite_draws)
				(resources.*texture_op)(draw.texture);

			for (const stock_world_renderer_particle_draw_t& draw : snapshot.particle_draws)
				(resources.*texture_op)(draw.texture);

			for (const stock_world_renderer_decal_t& decal : snapshot.decals)
				(resources.*texture_op)(decal.texture);

			for (const stock_world_renderer_light_t& light : snapshot.lights)
			{
				if (!light.cookie_texture.is_null())
					(resources.*texture_op)(light.cookie_texture);
			}

			for (const world_debug_texture_t& texture : snapshot.debug_draw.textures)
				(resources.*texture_op)(texture.texture);

			(snapshot.canvas.before_post_process.get_snapshot().*canvas_op)();
			(snapshot.canvas.after_post_process.get_snapshot().*canvas_op)();
		}

		u32 push_shader(frame_hash_map_t<resource_handle_t, u32>& shader_guid_to_index, stock_world_renderer_snapshot_t& snapshot, resource_handle_t shader_guid, const shader_internals_t& shader)
		{
			auto it = shader_guid_to_index.find(shader_guid);

			if (it != shader_guid_to_index.end())
				return it->second;

			if (snapshot.shaders.full())
				return UINT32_MAX;

			const u32 idx					  = static_cast<u32>(snapshot.shaders.size());
			shader_guid_to_index[shader_guid] = idx;

			stock_world_renderer_shader_t& out_shader = snapshot.shaders.emplace_back();
			out_shader.pso_count					  = shader.pso_count;

			for (u32 i = 0; i < shader.pso_count; ++i)
			{
				out_shader.psos[i]		= shader.psos[i];
				out_shader.pso_flags[i] = shader.pso_flags[i].value();
			}

			return idx;
		}

		u32 push_material(frame_hash_map_t<resource_handle_t, u32>& shader_guid_to_index, frame_hash_map_t<resource_handle_t, u32>& material_guid_to_index, stock_world_renderer_snapshot_t& snapshot, resource_handle_t mat_handle)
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

			stock_world_renderer_material_t& render_mat = snapshot.materials.emplace_back();
			render_mat.shader_index						= shader_index;
			render_mat.texture_count					= mat_runtime->texture_count;
			render_mat.double_sided						= mat_runtime->double_sided;
			render_mat.use_alpha_cutoff					= mat_runtime->use_alpha_cutoff;
			render_mat.pass_mask						= static_cast<u8>(stock_world_renderer_pass_flags_e::id);

			switch (mat_runtime->blend_mode)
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

			const bool is_opaque = mat_runtime->blend_mode == material_blend_mode_e::opaque;
			render_mat.pass_mask |= is_opaque ? static_cast<u8>(stock_world_renderer_pass_flags_e::gbuffer) : static_cast<u8>(stock_world_renderer_pass_flags_e::forward);

			if (is_opaque)
				render_mat.pass_mask |= static_cast<u8>(stock_world_renderer_pass_flags_e::depth);

			if (mat_runtime->write_shadows != 0)
				render_mat.pass_mask |= static_cast<u8>(stock_world_renderer_pass_flags_e::shadow);

			if (mat_runtime->write_reflections != 0)
				render_mat.pass_mask |= static_cast<u8>(stock_world_renderer_pass_flags_e::reflections);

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

		u32 push_entity(frame_hash_map_t<entity_id_t, u32>& entity_to_index, stock_world_renderer_snapshot_t& snapshot, entity_id_t id, const ecs_component_table_t& transform_table, const world_t& world)
		{
			auto it = entity_to_index.find(id);

			if (it != entity_to_index.end())
				return it->second;

			if (snapshot.entities.full())
				return UINT32_MAX;

			const u32 emplaced_id = static_cast<u32>(snapshot.entities.size());
			entity_to_index[id]	  = emplaced_id;

			const component_system_transform_t& transform = transform_table.get_as_const<component_system_transform_t>(id);
			stock_world_renderer_entity_t&		entity	  = snapshot.entities.emplace_back();
			entity.guid									  = world.get_entity_guid(id);
			entity.prev_rot								  = transform.prev_abs_rot;
			entity.rot									  = transform.abs_rot;
			entity.prev_pos								  = transform.prev_abs_pos;
			entity.pos									  = transform.abs_pos;
			entity.prev_scale							  = transform.prev_abs_scale;
			entity.scale								  = transform.abs_scale;
			entity.entity_id							  = id;

			entity.skinning_index = UINT32_MAX;
			return emplaced_id;
		}
	}

	void stock_world_renderer_snapshot_t::init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config)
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
		decals.init(std::min(config.decal_max, config.entity_max));
		particle_draws.init(particle_draw_count);
		particles.init(config.particle_max);

		debug_draw.init(debug_draw_config);
		canvas.init(config);
	}

	void stock_world_renderer_snapshot_t::uninit()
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
		decals.uninit();
		particle_draws.uninit();
		particles.uninit();

		debug_draw.uninit();
		canvas.uninit();

		timing		 = {};
		shadows		 = {};
		main_view	 = {};
		environment	 = {};
		fog			 = {};
		screen		 = {};
		post_process = {};
	}

	void stock_world_renderer_snapshot_t::retain_resources()
	{
		SFG_ASSERT(!resources_retained);

		update_snapshot_resources<true>(*this);
		resources_retained = true;
	}

	void stock_world_renderer_snapshot_t::release_resources()
	{
		if (!resources_retained)
			return;

		update_snapshot_resources<false>(*this);
		resources_retained = false;
	}

	void stock_world_renderer_snapshot_t::produce(world_t& world, stock_world_renderer_snapshot_t& snapshot, const project_settings_t& project_settings, const world_renderer_camera_t& camera)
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
		snapshot.decals.resize(0);
		snapshot.particle_draws.resize(0);
		snapshot.particles.resize(0);
		snapshot.environment  = {};
		snapshot.fog		  = {};
		snapshot.screen		  = {};
		snapshot.post_process = {};

		world.get_debug_draw().write_render_snapshot(snapshot.debug_draw);
		world.get_canvas_controller().write_render_snapshot(snapshot.canvas);

		const ecs_component_table_t& transform_table					= world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_t& aabb_table							= world.get_component_table(type_id_t<component_system_aabb_t>::value);
		const ecs_component_table_t& alive_table						= world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t& post_process_table					= world.get_component_table(type_id_t<component_post_process_t>::value);
		const ecs_component_table_t& environment_table					= world.get_component_table(type_id_t<component_environment_t>::value);
		const ecs_component_table_t& fog_table							= world.get_component_table(type_id_t<component_fog_t>::value);
		const ecs_component_table_t& screen_table						= world.get_component_table(type_id_t<component_screen_t>::value);
		const ecs_component_table_t& disabled_table						= world.get_component_table(type_id_t<component_disabled_t>::value);
		const ecs_component_table_t& light_table						= world.get_component_table(type_id_t<component_light_t>::value);
		const ecs_component_table_t& reflection_probe_table				= world.get_component_table(type_id_t<component_reflection_probe_t>::value);
		const ecs_component_table_t& mesh_renderer_table				= world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		const ecs_component_table_t& skinned_mesh_renderer_table		= world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& system_skinned_mesh_renderer_table = world.get_component_table(type_id_t<component_system_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& sprite_renderer_table				= world.get_component_table(type_id_t<component_sprite_renderer_t>::value);
		const ecs_component_table_t& system_sprite_renderer_table		= world.get_component_table(type_id_t<component_system_sprite_renderer_t>::value);
		const ecs_component_table_t& line_renderer_table				= world.get_component_table(type_id_t<component_line_renderer_t>::value);
		const ecs_component_table_t& particle_emitter_table				= world.get_component_table(type_id_t<component_particle_emitter_t>::value);
		const ecs_component_table_t& system_particle_emitter_table		= world.get_component_table(type_id_t<component_system_particle_emitter_t>::value);
		const ecs_component_table_t& view_model_table					= world.get_component_table(type_id_t<component_view_model_t>::value);

		resource_manager_t&		   rm	  = resource_manager_t::get();
		const chunk_allocator32_t& rm_aux = rm.get_memory();

		frame_hash_map_t<entity_id_t, u32>		 entity_to_index		= {};
		frame_hash_map_t<resource_handle_t, u32> shader_guid_to_index	= {};
		frame_hash_map_t<resource_handle_t, u32> material_guid_to_index = {};

		{
			world_canvas_draw_snapshot_t* canvas_stages[2] = {&snapshot.canvas.before_post_process, &snapshot.canvas.after_post_process};

			for (world_canvas_draw_snapshot_t* stage : canvas_stages)
			{
				for (u32 i = 0; i < stage->canvas_data.size(); ++i)
				{
					const u32 entity_index = push_entity(entity_to_index, snapshot, stage->owners[i], transform_table, world);
					SFG_ASSERT(entity_index != UINT32_MAX);
					stage->canvas_data[i].entity_index = entity_index;
				}
			}
		}

		snapshot.main_view = camera;

		const ecs_component_table_ref_t volume_tables[] = {
			alive_table.ref(),
			post_process_table.ref(),
			!disabled_table.ref(),
		};

		const component_post_process_t* post_process = nullptr;
		entity_id_t						volume_id	 = NULL_ENTITY_ID;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = volume_tables, .size = std::size(volume_tables)}))
		{
			const component_post_process_t& volume = row.get<component_post_process_t>(1);

			if (!volume.is_global)
			{
				if (post_process != nullptr || camera.entity == NULL_ENTITY_ID)
					continue;

				const component_system_transform_t& transform = transform_table.get_as_const<component_system_transform_t>(row.id);
				const vec3f_t						offset	  = vec3f_t::abs(transform.abs_rot.conjugate() * (camera.pos - transform.abs_pos));
				const vec3f_t						extents	  = vec3f_t::abs(volume.extents * transform.abs_scale);

				if (offset.x > extents.x || offset.y > extents.y || offset.z > extents.z)
					continue;
			}

			post_process = &volume;
			volume_id	 = row.id;

			if (volume.is_global)
				break;
		}

		if (post_process != nullptr)
		{
			snapshot.post_process = {
				.volume_id	   = volume_id,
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
				const texture_runtime_t& lut		   = *rm_aux.get<texture_runtime_t>(lut_entry->runtime);
				const u32				 edge		   = lut.header.size.y;
				const bool				 valid_layout  = edge >= 2 && edge <= 128 && lut.header.size.x == edge * edge;
				const bool				 valid_storage = !lut.header.is_linear && lut.header.mip_count == 1 && !lut.header.use_streaming && lut.header.compression != texture_compression_e::block;

				if (valid_layout && valid_storage && lut.residency == texture_residency_e::resident)
					snapshot.post_process.lut_texture = rm_aux.get<texture_internals_t>(lut_entry->internals)->texture;
			}
		}

		snapshot.environment.debug_view = world.get_debug_view();
		snapshot.environment.wireframe	= world.is_wireframe();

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
				snapshot.environment.gi			   = environment.gi;

				const resource_entry_t* material_entry = rm.find_entry(environment.skybox_material);

				if (material_entry == nullptr || material_entry->type != resource_type_e::material)
					break;

				const material_runtime_t* material_runtime = rm_aux.get<material_runtime_t>(material_entry->runtime);
				const resource_entry_t*	  shader_entry	   = rm.find_entry(material_runtime->shader_guid);

				if (shader_entry == nullptr || shader_entry->type != resource_type_e::shader)
					break;

				const shader_runtime_t* shader_runtime = rm_aux.get<shader_runtime_t>(shader_entry->runtime);

				if (shader_runtime->type != shader_type_e::skybox_shader)
					break;

				const u32 material_index = push_material(shader_guid_to_index, material_guid_to_index, snapshot, environment.skybox_material);

				if (material_index != UINT32_MAX)
					snapshot.environment.material_index = material_index;

				break;
			}
		}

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

		{
			const ecs_component_table_ref_t table_refs[] = {
				alive_table.ref(),
				screen_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				const component_screen_t& screen		   = row.get<component_screen_t>(1);
				f32						  letterbox_aspect = screen.letterbox_aspect;

				switch (screen.letterbox_type)
				{
				case screen_letterbox_type_e::aspect_2_39_1:
					letterbox_aspect = 2.39f;
					break;
				case screen_letterbox_type_e::aspect_2_35_1:
					letterbox_aspect = 2.35f;
					break;
				case screen_letterbox_type_e::aspect_21_9:
					letterbox_aspect = 21.0f / 9.0f;
					break;
				case screen_letterbox_type_e::aspect_1_85_1:
					letterbox_aspect = 1.85f;
					break;
				case screen_letterbox_type_e::aspect_16_9:
					letterbox_aspect = 16.0f / 9.0f;
					break;
				case screen_letterbox_type_e::aspect_4_3:
					letterbox_aspect = 4.0f / 3.0f;
					break;
				case screen_letterbox_type_e::custom:
					break;
				}

				snapshot.screen = {
					.fade_color		   = {screen.fade_color.x, screen.fade_color.y, screen.fade_color.z},
					.fade_opacity	   = screen.fade_opacity,
					.letterbox_color   = {screen.letterbox_color.x, screen.letterbox_color.y, screen.letterbox_color.z},
					.letterbox_opacity = screen.letterbox_opacity,
					.letterbox_amount  = screen.letterbox_amount,
					.letterbox_aspect  = letterbox_aspect,
				};

				break;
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
					.type					 = static_cast<stock_world_renderer_light_type_e>(light.type),
					.stable_id				 = row.id,
					.shadow_resolution		 = light.shadow_resolution,
					.flags					 = light.two_sided ? static_cast<u8>(1) : static_cast<u8>(0),
					.cast_shadows			 = light.cast_shadows ? static_cast<u8>(1) : static_cast<u8>(0),
				});
			}

			if (snapshot.lights.size() > 1)
				std::sort(snapshot.lights.begin(), snapshot.lights.end(), [](const stock_world_renderer_light_t& l0, const stock_world_renderer_light_t& l1) -> bool { return l0.type < l1.type; });
		}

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
					.extents				= reflection_probe.extents,
					.max_distance			= reflection_probe.max_distance,
					.near_plane				= reflection_probe.near_plane,
					.far_plane				= reflection_probe.far_plane,
					.stable_id				= row.id,
					.generation				= reflection_probe.generation,
					.realtime_tick_interval = reflection_probe.realtime_tick_interval,
					.resolution				= static_cast<u16>(math::round(reflection_probe.resolution)),
					.capture_type			= static_cast<stock_world_renderer_reflection_probe_capture_type_e>(reflection_probe.capture_type),
					.capture_mode			= static_cast<stock_world_renderer_reflection_probe_capture_mode_e>(reflection_probe.capture_mode),
					.is_global				= reflection_probe.is_global ? static_cast<u8>(1) : static_cast<u8>(0),
					.disabled				= disabled_table.has(row.id) ? static_cast<u8>(1) : static_cast<u8>(0),
				});
			}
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

				if (mesh_internals->mesh_handle.is_null() || mesh_internals->is_skinned != 0)
					continue;

				const mesh_primitive_runtime_t* primitives	= rm_aux.get<mesh_primitive_runtime_t>(mesh_runtime->primitives);
				const component_system_aabb_t&	system_aabb = aabb_table.get_as_const<component_system_aabb_t>(row.id);

				const u8 renderable_flags = (system_aabb.is_world_space ? static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb) : static_cast<u8>(stock_world_renderer_renderable_flags_e::none)) |
											(view_model_table.has(row.id) ? static_cast<u8>(stock_world_renderer_renderable_flags_e::view_model) : static_cast<u8>(stock_world_renderer_renderable_flags_e::none)) |
											(mesh_renderer.dynamic_gi ? static_cast<u8>(stock_world_renderer_renderable_flags_e::dynamic_gi) : static_cast<u8>(stock_world_renderer_renderable_flags_e::none));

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

					const stock_world_renderer_material_t& mat		 = snapshot.materials[draw_material_index];
					const u8							   pass_mask = mesh_renderer.cast_shadows ? mat.pass_mask : static_cast<u8>(mat.pass_mask & ~static_cast<u8>(stock_world_renderer_pass_flags_e::shadow));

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
						.pass_mask		= pass_mask,
						.flags			= renderable_flags,
						.material_slot	= static_cast<u8>(prim.material_index),
					});
				}
			}
		}

		{
			const auto& poses = world.get_component_table<component_system_skeleton_t>();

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

				const entity_id_t owner = system_skinned_mesh_renderer.skeleton_entity;

				if (skinned_mesh_renderer.mesh == NULL_RESOURCE_HANDLE || owner == NULL_ENTITY_ID || disabled_table.has(owner))
					continue;

				const resource_entry_t* entry = rm.find_entry(skinned_mesh_renderer.mesh);

				if (entry == nullptr)
					continue;

				const mesh_runtime_t*	mesh_runtime   = rm_aux.get<mesh_runtime_t>(entry->runtime);
				const mesh_internals_t* mesh_internals = rm_aux.get<mesh_internals_t>(entry->internals);

				if (mesh_internals->mesh_handle.is_null() || mesh_internals->is_skinned == 0)
					continue;

				const auto* pose = poses.find_as_const<component_system_skeleton_t>(owner);

				if (pose == nullptr || mesh_runtime->required_joint_count > pose->joint_count)
					continue;

				const u32 owner_index = push_entity(entity_to_index, snapshot, owner, transform_table, world);

				if (owner_index == UINT32_MAX)
					continue;

				const mesh_primitive_runtime_t* primitives	= rm_aux.get<mesh_primitive_runtime_t>(mesh_runtime->primitives);
				const component_system_aabb_t&	system_aabb = aabb_table.get_as_const<component_system_aabb_t>(row.id);

				const u8 renderable_flags = (system_aabb.is_world_space ? static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb) : static_cast<u8>(stock_world_renderer_renderable_flags_e::none)) |
											(view_model_table.has(row.id) ? static_cast<u8>(stock_world_renderer_renderable_flags_e::view_model) : static_cast<u8>(stock_world_renderer_renderable_flags_e::none));

				u32& skinning_index = snapshot.entities[owner_index].skinning_index;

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
						if (snapshot.skins.full() || pose->joint_count > snapshot.bones.capacity() - snapshot.bones.size())
							break;

						const auto bones = world.get_animation_processor().get_skinning_matrices(pose->skinning_matrices);
						skinning_index	 = static_cast<u32>(snapshot.bones.size());

						snapshot.skins.push_back({
							.skeleton	  = pose->skeleton,
							.entity_index = owner_index,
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

					const stock_world_renderer_material_t& mat		 = snapshot.materials[draw_material_index];
					const u8							   pass_mask = skinned_mesh_renderer.cast_shadows ? mat.pass_mask : static_cast<u8>(mat.pass_mask & ~static_cast<u8>(stock_world_renderer_pass_flags_e::shadow));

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
						.pass_mask		= pass_mask,
						.flags			= renderable_flags,
						.material_slot	= static_cast<u8>(prim.material_index),
					});
				}
			}
		}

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

				const u32 material_index = push_material(shader_guid_to_index, material_guid_to_index, snapshot, sprite.material);

				if (material_index == UINT32_MAX)
					continue;

				const u32 entity_index = push_entity(entity_to_index, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				const f32							   frame_width	= math::abs(system_sprite.uv_size.x) * static_cast<f32>(system_sprite.texture_size.x);
				const f32							   frame_height = math::abs(system_sprite.uv_size.y) * static_cast<f32>(system_sprite.texture_size.y);
				const f32							   aspect		= frame_height > 0.0f ? (frame_width / frame_height) : 1.0f;
				const stock_world_renderer_material_t& mat			= snapshot.materials[material_index];
				const u8							   pass_mask	= sprite.cast_shadows ? mat.pass_mask : static_cast<u8>(mat.pass_mask & ~static_cast<u8>(stock_world_renderer_pass_flags_e::shadow));
				const component_system_aabb_t&		   system_aabb	= aabb_table.get_as_const<component_system_aabb_t>(row.id);

				snapshot.sprite_draws.push_back({
					.aabb			  = system_aabb.bounds,
					.texture		  = system_sprite.texture,
					.uv_start		  = system_sprite.uv_start,
					.uv_size		  = system_sprite.uv_size,
					.size			  = {aspect, 1.0f},
					.entity_index	  = entity_index,
					.material_index	  = material_index,
					.shader_index	  = mat.shader_index,
					.pass_mask		  = pass_mask,
					.flags			  = system_aabb.is_world_space ? static_cast<u8>(static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb)) : static_cast<u8>(static_cast<u8>(stock_world_renderer_renderable_flags_e::none)),
					.is_linear_sample = static_cast<u8>(sprite.is_linear_sample),
				});
			}
		}

		{
			const ecs_component_table_t&	decal_table	 = world.get_component_table<component_decal_renderer_t>();
			const ecs_component_table_ref_t table_refs[] = {transform_table.ref(), alive_table.ref(), decal_table.ref(), !disabled_table.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				if (snapshot.decals.full())
					break;

				const component_decal_renderer_t& decal	   = row.get<component_decal_renderer_t>(2);
				const material_runtime_t*		  material = rm.find_runtime<material_runtime_t>(decal.material);

				if (material == nullptr)
					continue;

				const shader_runtime_t* shader = rm.find_runtime<shader_runtime_t>(material->shader_guid);

				if (shader == nullptr || shader->type != shader_type_e::decal_shader)
					continue;

				const resource_entry_t* texture_entry = rm.find_entry(decal.texture);

				if (texture_entry == nullptr || texture_entry->type != resource_type_e::texture || texture_entry->state != resource_state_e::ready)
					continue;

				const texture_internals_t* texture		  = rm.find_internals<texture_internals_t>(decal.texture);
				const u32				   material_index = push_material(shader_guid_to_index, material_guid_to_index, snapshot, decal.material);

				if (material_index == UINT32_MAX)
					continue;

				const u32 entity_index = push_entity(entity_to_index, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				snapshot.decals.push_back({
					.tint			= decal.tint.to_vector(),
					.uv_rect		= decal.uv_rect,
					.half_extents	= decal.half_extents,
					.texture		= texture->texture,
					.opacity		= decal.opacity,
					.angle_fade_cos = math::cos(math::degrees_to_radians(decal.angle_fade_degrees)),
					.sort_order		= decal.sort_order,
					.entity_index	= entity_index,
					.material_index = material_index,
				});
			}
		}

		{
			const ecs_component_table_ref_t table_refs[] = {
				transform_table.ref(),
				alive_table.ref(),
				line_renderer_table.ref(),
				!disabled_table.ref(),
			};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			{
				if (snapshot.lines.full() || snapshot.line_draws.full())
					break;

				const component_line_renderer_t& line = row.get<component_line_renderer_t>(2);

				if (line.positions.size() < 2)
					continue;

				const material_runtime_t* material_runtime = rm.find_runtime<material_runtime_t>(line.material);

				if (material_runtime == nullptr)
					continue;

				const shader_runtime_t* shader_runtime = rm.find_runtime<shader_runtime_t>(material_runtime->shader_guid);

				if (shader_runtime == nullptr || shader_runtime->type != shader_type_e::line_shader)
					continue;

				const u32 material_index = push_material(shader_guid_to_index, material_guid_to_index, snapshot, line.material);

				if (material_index == UINT32_MAX)
					continue;

				const u32 entity_index = push_entity(entity_to_index, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				stock_world_renderer_gpu_line_t& gpu_line = snapshot.lines.emplace_back();
				gpu_line.start_color					  = line.start_color.to_vector();
				gpu_line.end_color						  = line.end_color.to_vector();
				gpu_line.start_width					  = math::max(line.start_width, 0.0f);
				gpu_line.end_width						  = math::max(line.end_width, 0.0f);
				gpu_line.texture_tiling					  = line.texture_tiling;
				gpu_line.closed							  = line.closed;
				gpu_line.entity_id						  = row.id;
				gpu_line.entity_index					  = line.world_space ? UINT32_MAX : entity_index;

				for (const vec3f_t& point : line.positions)
				{
					if (gpu_line.point_count != 0)
					{
						const vec4f_t& previous = gpu_line.points[gpu_line.point_count - 1];

						if ((point - vec3f_t{previous.x, previous.y, previous.z}).magnitude_sqr() < 0.00000001f)
							continue;
					}

					gpu_line.points[gpu_line.point_count++] = {point.x, point.y, point.z, 0.0f};
				}

				if (gpu_line.closed != 0 && gpu_line.point_count > 1)
				{
					const vec4f_t& first = gpu_line.points[0];
					const vec4f_t& last	 = gpu_line.points[gpu_line.point_count - 1];

					if ((vec3f_t{first.x, first.y, first.z} - vec3f_t{last.x, last.y, last.z}).magnitude_sqr() < 0.00000001f)
						--gpu_line.point_count;
				}

				if (gpu_line.point_count < 2)
				{
					snapshot.lines.pop_back();
					continue;
				}

				const stock_world_renderer_material_t& mat = snapshot.materials[material_index];

				snapshot.line_draws.push_back({
					.aabb			= aabb_table.get_as_const<component_system_aabb_t>(row.id).bounds,
					.entity_index	= entity_index,
					.material_index = material_index,
					.shader_index	= mat.shader_index,
					.pass_mask		= static_cast<u8>(mat.pass_mask & ~static_cast<u8>(stock_world_renderer_pass_flags_e::shadow)),
					.flags			= static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb),
				});
			}
		}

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
				if (snapshot.particles.full() || snapshot.particle_draws.full())
					break;

				const component_system_transform_t&		   transform	  = row.get<component_system_transform_t>(0);
				const component_particle_emitter_t&		   emitter		  = row.get<component_particle_emitter_t>(2);
				const component_system_particle_emitter_t& system_emitter = row.get<component_system_particle_emitter_t>(3);

				if (system_emitter.particle_count == 0)
					continue;

				const material_runtime_t* material_runtime = rm.find_runtime<material_runtime_t>(emitter.material);

				if (material_runtime == nullptr)
					continue;

				const shader_runtime_t* shader_runtime = rm.find_runtime<shader_runtime_t>(material_runtime->shader_guid);

				if (shader_runtime == nullptr || shader_runtime->type != shader_type_e::particle_shader)
					continue;

				const resource_entry_t* texture_entry = rm.find_entry(emitter.texture);

				if (texture_entry == nullptr || texture_entry->type != resource_type_e::texture || texture_entry->state != resource_state_e::ready)
					continue;

				const texture_runtime_t*   texture_runtime	 = rm.find_runtime<texture_runtime_t>(emitter.texture);
				const texture_internals_t* texture_internals = rm.find_internals<texture_internals_t>(emitter.texture);
				const u32				   material_index	 = push_material(shader_guid_to_index, material_guid_to_index, snapshot, emitter.material);

				if (material_index == UINT32_MAX)
					continue;

				const u32 entity_index = push_entity(entity_to_index, snapshot, row.id, transform_table, world);

				if (entity_index == UINT32_MAX)
					continue;

				const u32				particle_count = std::min(system_emitter.particle_count, static_cast<u32>(snapshot.particles.capacity() - snapshot.particles.size()));
				const curve_runtime_t*	size_curve	   = emitter.size_over_lifetime != NULL_RESOURCE_HANDLE ? rm.find_runtime<curve_runtime_t>(emitter.size_over_lifetime) : nullptr;
				const curve_runtime_t*	opacity_curve  = emitter.opacity_over_lifetime != NULL_RESOURCE_HANDLE ? rm.find_runtime<curve_runtime_t>(emitter.opacity_over_lifetime) : nullptr;
				const curve_runtime_t*	color_curve	   = emitter.color_over_lifetime != NULL_RESOURCE_HANDLE ? rm.find_runtime<curve_runtime_t>(emitter.color_over_lifetime) : nullptr;
				const u32				particle_start = static_cast<u32>(snapshot.particles.size());
				const particle_state_t* particles	   = particle_memory.get<particle_state_t>(system_emitter.particles);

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

				const f32							   frame_width	= math::abs(emitter.uv_rect.z) * static_cast<f32>(texture_runtime->header.size.x);
				const f32							   frame_height = math::abs(emitter.uv_rect.w) * static_cast<f32>(texture_runtime->header.size.y);
				const stock_world_renderer_material_t& mat			= snapshot.materials[material_index];
				u8									   pass_mask	= static_cast<u8>(stock_world_renderer_pass_flags_e::forward) | static_cast<u8>(stock_world_renderer_pass_flags_e::id);

				if ((mat.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::reflections)) != 0)
					pass_mask |= static_cast<u8>(stock_world_renderer_pass_flags_e::reflections);

				snapshot.particle_draws.push_back({
					.aabb			  = aabb_table.get_as_const<component_system_aabb_t>(row.id).bounds,
					.texture		  = texture_internals->texture,
					.uv_start		  = {emitter.uv_rect.x, emitter.uv_rect.y},
					.uv_size		  = {emitter.uv_rect.z, emitter.uv_rect.w},
					.entity_index	  = entity_index,
					.material_index	  = material_index,
					.shader_index	  = mat.shader_index,
					.particle_start	  = particle_start,
					.particle_count	  = particle_count,
					.aspect			  = frame_height > 0.0f ? (frame_width / frame_height) : 1.0f,
					.velocity_stretch = math::max(emitter.velocity_stretch, 0.0f),
					.pass_mask		  = pass_mask,
					.flags			  = static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb),
					.alignment		  = static_cast<u8>(emitter.alignment),
					.is_linear_sample = static_cast<u8>(emitter.is_linear_sample),
				});
			}
		}
	}
}
