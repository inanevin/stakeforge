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

#include "stock_world_renderer_gi_state.hpp"
#include "stock_world_renderer_context.hpp"
#include "stock_world_renderer_draw_common.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "core/data/frame_vector.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/io/log.hpp"
#include "core/runtime/render/render_resources.hpp"
#include <tracy/Tracy.hpp>

namespace sfg
{
#define GI_ENVIRONMENT_SIZE 128

	bool stock_world_renderer_gi_state_t::init(vec2u16_t resolution, u32 mesh_capacity, u32 entity_capacity, u32 bone_capacity, const brixelizer_gi_settings_t& config, bool record_timings)
	{
		ZoneScoped;

		size = resolution;
		instances.reserve(mesh_capacity);
		instance_indices.reserve(mesh_capacity);
		entity_history.reserve(entity_capacity * 2);
		bone_history.reserve(bone_capacity);

		gi_initialized = gi.init(resolution, config);

		if (!gi_initialized)
			return false;

		// the renderer owns the frame inputs, outputs and history
		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			semaphores[i] = backend.create_semaphore();
			commands[i]	  = backend.create_command_buffer({.type = command_type::compute, .debug_name = "brixelizer_gi", .record_timings = record_timings});

			if (commands[i].is_null())
			{
				SFG_ERR("Failed to create GI command buffer");
				return false;
			}

			history_commands[i] = backend.create_command_buffer({.type = command_type::graphics, .debug_name = "gi_history", .record_timings = record_timings});

			if (history_commands[i].is_null())
			{
				SFG_ERR("Failed to create GI history command buffer");
				return false;
			}

			constants[i] = backend.create_resource({.size = sizeof(prepare_data_t), .flags = rf_constant_buffer | rf_cpu_visible, .debug_name = "brixelizer_constants"});

			if (constants[i].is_null())
			{
				SFG_ERR("Failed to create GI constants buffer");
				return false;
			}

			backend.map_resource(constants[i], mapped_constants[i]);

			const resource_desc_t entity_desc{
				.size			 = static_cast<u32>(sizeof(stock_world_renderer_gpu_entity_previous_t)) * entity_capacity,
				.structure_size	 = sizeof(stock_world_renderer_gpu_entity_previous_t),
				.structure_count = entity_capacity,
				.flags			 = rf_storage_buffer | rf_gpu_only,
				.debug_name		 = "gi_previous_entities",
			};

			previous_entities[i] = backend.create_resource(entity_desc);

			if (previous_entities[i].is_null())
			{
				SFG_ERR("Failed to create GI previous entity buffer");
				return false;
			}

			const resource_desc_t bone_desc{
				.size			 = static_cast<u32>(sizeof(stock_world_renderer_gpu_bone_previous_t)) * bone_capacity,
				.structure_size	 = sizeof(stock_world_renderer_gpu_bone_previous_t),
				.structure_count = bone_capacity,
				.flags			 = rf_storage_buffer | rf_gpu_only,
				.debug_name		 = "gi_previous_bones",
			};

			previous_bones[i] = backend.create_resource(bone_desc);

			if (previous_bones[i].is_null())
			{
				SFG_ERR("Failed to create GI previous bone buffer");
				return false;
			}

			previous_entities_staging[i] = backend.create_resource({
				.size		= entity_desc.size,
				.flags		= rf_cpu_visible,
				.debug_name = "gi_previous_entities_staging",
			});

			previous_bones_staging[i] = backend.create_resource({
				.size		= bone_desc.size,
				.flags		= rf_cpu_visible,
				.debug_name = "gi_previous_bones_staging",
			});

			backend.map_resource(previous_entities_staging[i], mapped_previous_entities[i]);
			backend.map_resource(previous_bones_staging[i], mapped_previous_bones[i]);
		}

		normals			= create_texture(format_e::r16g16b16a16_sfloat, "gi_normals");
		history_depth	= create_texture(format_e::r32_sfloat, "gi_history_depth");
		history_normals = create_texture(format_e::r16g16b16a16_sfloat, "gi_history_normals");
		diffuse			= create_texture(format_e::r16g16b16a16_sfloat, "gi_diffuse");
		specular		= create_texture(format_e::r16g16b16a16_sfloat, "gi_specular");

		texture_desc_t motion_desc{
			.texture_format = format_e::r16g16_sfloat,
			.initial_states = resource_state_non_ps_resource,
			.size			= size,
			.flags			= tf_is_2d | tf_sampled | tf_render_target,
			.views			= {{.type = view_type::sampled}, {.type = view_type::render_target}},
			.view_count		= 2,
		};

		motion_desc.set_name("gi_motion");
		motion = backend.create_texture(motion_desc);

		if (motion.is_null())
		{
			SFG_ERR("Failed to create GI motion texture");
			return false;
		}

		texture_desc_t history_light_desc{
			.texture_format = format_e::r16g16b16a16_sfloat,
			.initial_states = resource_state_non_ps_resource,
			.size			= size,
			.flags			= tf_is_2d | tf_sampled | tf_gpu_write | tf_render_target,
			.views			= {{.type = view_type::sampled}, {.type = view_type::gpu_write}, {.type = view_type::render_target}},
			.view_count		= 3,
		};

		history_light_desc.set_name("gi_history_light");
		history_light = backend.create_texture(history_light_desc);

		if (history_light.is_null())
		{
			SFG_ERR("Failed to create GI lighting history texture");
			return false;
		}

		texture_desc_t environment_desc{
			.texture_format = format_e::r16g16b16a16_sfloat,
			.initial_states = resource_state_non_ps_resource,
			.size			= {GI_ENVIRONMENT_SIZE, GI_ENVIRONMENT_SIZE},
			.flags			= tf_is_2d | tf_cubemap | tf_sampled | tf_gpu_write,
			.views =
				{
					{.type = view_type::sampled, .level_count = 6, .is_cubemap = 1},
					{.type = view_type::gpu_write, .level_count = 6},
				},
			.view_count	  = 2,
			.array_length = 6,
		};

		environment_desc.set_name("gi_environment");
		environment = backend.create_texture(environment_desc);

		if (environment.is_null())
		{
			SFG_ERR("Failed to create GI environment texture");
			return false;
		}

		const gfx_handle_t textures[] = {normals, motion, history_depth, history_normals, history_light, diffuse, specular, environment};

		for (gfx_handle_t texture : textures)
			if (texture.is_null())
				return false;

		return true;
	}

	void stock_world_renderer_gi_state_t::uninit()
	{
		ZoneScoped;

		// also handles resources from an init that failed partway through
		if (gi_initialized)
			gi.uninit();

		gfx_backend&	   backend	  = gfx_backend::get();
		const gfx_handle_t textures[] = {normals, motion, history_depth, history_normals, history_light, diffuse, specular, environment};

		for (gfx_handle_t texture : textures)
			if (!texture.is_null())
				backend.destroy_texture(texture);

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			if (!semaphores[i].is_null())
				backend.destroy_semaphore(semaphores[i]);

			if (!commands[i].is_null())
				backend.destroy_command_buffer(commands[i]);

			if (!history_commands[i].is_null())
				backend.destroy_command_buffer(history_commands[i]);

			if (!constants[i].is_null())
				backend.destroy_resource(constants[i]);

			if (!previous_entities_staging[i].is_null())
				backend.destroy_resource(previous_entities_staging[i]);

			if (!previous_bones_staging[i].is_null())
				backend.destroy_resource(previous_bones_staging[i]);

			if (!previous_entities[i].is_null())
				backend.destroy_resource(previous_entities[i]);

			if (!previous_bones[i].is_null())
				backend.destroy_resource(previous_bones[i]);
		}
	}

	void stock_world_renderer_gi_state_t::prepare_motion(const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, u8 frame_index, gfx_handle_t command)
	{
		ZoneScoped;

		auto* entities = reinterpret_cast<stock_world_renderer_gpu_entity_previous_t*>(mapped_previous_entities[frame_index]);
		auto* bones	   = reinterpret_cast<stock_world_renderer_gpu_bone_previous_t*>(mapped_previous_bones[frame_index]);

		// match the last rendered pose, independently of snapshot ordering
		for (u32 i = 0; i < snapshot.entities.size(); ++i)
		{
			auto [it, inserted]		   = entity_history.try_emplace(snapshot.entities[i].guid);
			entity_history_t& previous = it->second;
			const bool		  valid	   = !inserted && history_valid && previous.seen == frame - 1;
			entities[i].model		   = valid ? previous.gpu.model : prep_data.entities[i].model;
			previous.gpu.model		   = prep_data.entities[i].model;
			previous.seen			   = frame;
		}

		for (const stock_world_renderer_skin_t& skin : snapshot.skins)
		{
			entity_history_t& previous		= entity_history.at(snapshot.entities[skin.entity_index].guid);
			const bool		  same_mesh		= previous.skin.vertex_buffer == skin.vertex_buffer;
			const bool		  same_skeleton = previous.skin.skeleton == skin.skeleton && previous.skin.bone_count == skin.bone_count;
			const bool		  valid			= history_valid && previous.skin_seen == frame - 1 && same_mesh && same_skeleton;

			if (valid)
				SFG_MEMCPY(bones + skin.bone_offset, bone_history.data() + previous.skin.bone_offset, sizeof(stock_world_renderer_gpu_bone_previous_t) * skin.bone_count);
			else
			{
				for (u32 i = skin.bone_offset; i < skin.bone_offset + skin.bone_count; ++i)
					bones[i].model = mat4x3_t::from_matrix4x4(snapshot.bones[i].gpu_bone.model);
			}

			previous.skin	   = skin;
			previous.skin_seen = frame;
		}

		// keep the current pose only after all previous bone ranges have been read
		bone_history.resize(snapshot.bones.size());

		for (u32 i = 0; i < snapshot.bones.size(); ++i)
			bone_history[i].model = mat4x3_t::from_matrix4x4(snapshot.bones[i].gpu_bone.model);

		for (auto it = entity_history.begin(); it != entity_history.end();)
		{
			if (it->second.seen != frame)
				entity_history.erase(it++);
			else
				++it;
		}

		if (!snapshot.entities.empty())
		{
			gfx_backend::get().cmd_copy_resource_region(command,
														{
															.source		 = previous_entities_staging[frame_index],
															.destination = previous_entities[frame_index],
															.size		 = sizeof(stock_world_renderer_gpu_entity_previous_t) * snapshot.entities.size(),
														});
		}

		if (!snapshot.bones.empty())
		{
			gfx_backend::get().cmd_copy_resource_region(command,
														{
															.source		 = previous_bones_staging[frame_index],
															.destination = previous_bones[frame_index],
															.size		 = sizeof(stock_world_renderer_gpu_bone_previous_t) * snapshot.bones.size(),
														});
		}
	}

	gfx_handle_t stock_world_renderer_gi_state_t::prepare_environment(const stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, gfx_handle_t command, gfx_handle_t shader)
	{
		ZoneScoped;

		if (settings.environment_map_intensity == 0.0f)
			return {};
		if (snapshot.environment.gi_environment_probe_id == NULL_ENTITY_ID)
			return {};

		const stock_world_renderer_reflection_context_t&	reflection_context = ctx.get_core_context().get_reflection_context();
		const stock_world_renderer_reflection_allocation_t* source			   = reflection_context.find_allocation(snapshot.environment.gi_environment_probe_id);

		if (source == nullptr)
			return {};
		if (source->ready == 0)
			return {};
		if (environment_source == source->radiance_texture && environment_capture_revision == source->capture_revision)
			return environment;

		// undo the capture rotation and cube handedness only when the source changes
		const mat4x4_t rotation = mat4x4_t::rotation(source->capture_rotation.conjugate());
		struct environment_constants_t
		{
			vec4f_t		rows[3]			  = {vec4f_t::zero, vec4f_t::zero, vec4f_t::zero};
			gpu_index_t source_index	  = NULL_GPU_INDEX;
			gpu_index_t destination_index = NULL_GPU_INDEX;
			u32			size			  = GI_ENVIRONMENT_SIZE;
			f32			source_mip		  = 0.0f;
		};

		gfx_backend&				  backend = gfx_backend::get();
		const environment_constants_t constants{
			.rows =
				{
					{rotation.m[0], rotation.m[4], rotation.m[8], 0.0f},
					{rotation.m[1], rotation.m[5], rotation.m[9], 0.0f},
					{-rotation.m[2], -rotation.m[6], -rotation.m[10], 0.0f},
				},
			.source_index	   = source->radiance_texture_index,
			.destination_index = backend.get_texture_gpu_index(environment, 1),
			.source_mip		   = std::max(0.0f, std::log2(static_cast<f32>(source->resolution) / GI_ENVIRONMENT_SIZE)),
		};
		barrier_t barriers[] = {
			{.from_states = resource_state_common, .to_states = resource_state_non_ps_resource, .texture = source->radiance_texture, .flags = baf_is_texture},
			{.from_states = resource_state_non_ps_resource, .to_states = resource_state_uav, .texture = environment, .flags = baf_is_texture},
		};
		backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = 2});
		backend.cmd_bind_pipeline_compute(command, {.pipeline = shader});
		backend.cmd_bind_constants_compute(command, {.data = &constants, .offset = constant_rp0, .count = 16, .param_index = 0});
		backend.cmd_dispatch(command, {.group_size_x = GI_ENVIRONMENT_SIZE / 8, .group_size_y = GI_ENVIRONMENT_SIZE / 8, .group_size_z = 6});

		for (barrier_t& barrier : barriers)
			std::swap(barrier.from_states, barrier.to_states);
		backend.cmd_barrier(command, {.barriers = barriers, .barrier_count = 2});

		environment_source			 = source->radiance_texture;
		environment_capture_revision = source->capture_revision;
		return environment;
	}

	bool stock_world_renderer_gi_state_t::update_instances(const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data)
	{
		ZoneScoped;

		const bool frame_ready = gi.begin_frame(frame);

		if (!frame_ready)
			return false;

		// only rigid opaque meshes go into the distance field for now
		frame_vector_t<u32> ordinals{};

		{
			ZoneScopedN("gi_prepare_ordinals");

			ordinals.resize(snapshot.entities.size(), 0);
		}

		{
			ZoneScopedN("gi_scan_renderables");

			for (const stock_world_renderer_renderable_t& renderable : snapshot.renderables)
			{
				if (renderable.type != stock_world_renderer_renderable_type_e::mesh)
					continue;

				const u32 ordinal = ordinals[renderable.entity_index]++;

				if ((renderable.pass_mask & stock_world_renderer_pass_flags_gbuffer) == 0)
					continue;

				if ((renderable.flags & stock_world_renderer_renderable_flag_view_model) != 0)
					continue;

				const stock_world_renderer_mesh_draw_t& mesh = snapshot.mesh_draws[renderable.payload_index];

				if (mesh.skinning_index != UINT32_MAX)
					continue;

				const u64 key		= (static_cast<u64>(snapshot.entities[renderable.entity_index].entity_id) << 32) | ordinal;
				auto [it, inserted] = instance_indices.try_emplace(key, static_cast<u32>(instances.size()));

				if (inserted)
					instances.push_back({.key = key});

				instance_t&	   instance	 = instances[it->second];
				const mat4x4_t transform = prep_data.entities[renderable.entity_index].model.to_matrix4x4();
				instance.seen			 = frame;

				const bool same_buffers = instance.mesh.vertex_buffer == mesh.vertex_buffer && instance.mesh.index_buffer == mesh.index_buffer;
				const bool same_range	= instance.mesh.start_index == mesh.start_index && instance.mesh.start_vertex == mesh.start_vertex && instance.mesh.index_count == mesh.index_count;
				const bool same_layout	= instance.mesh.vertex_stride == mesh.vertex_stride && instance.mesh.index_stride == mesh.index_stride;
				const bool unchanged	= same_buffers && same_range && same_layout && instance.transform == transform;
				const bool dynamic		= (renderable.flags & stock_world_renderer_renderable_flag_dynamic_gi) != 0;
				const bool keep_static	= !dynamic && instance.backend_instance.is_valid() && unchanged;

				if (keep_static)
					continue;

				// replace moved or changed meshes; leave the rest alone
				if (instance.backend_instance.is_valid())
				{
					const bool destroyed = gi.destroy_instance(instance.backend_instance);

					if (!destroyed)
						return false;
				}

				instance.mesh								  = mesh;
				instance.transform							  = transform;
				render_resources_t&					resources = render_resources_t::get();
				const brixelizer_gi_instance_desc_t desc{
					.transform	   = transform,
					.bounds		   = renderable.aabb,
					.vertex_buffer = resources.get_resource(mesh.vertex_buffer),
					.index_buffer  = resources.get_resource(mesh.index_buffer),
					.start_vertex  = mesh.start_vertex,
					.start_index   = mesh.start_index,
					.index_count   = mesh.index_count,
					.vertex_stride = mesh.vertex_stride,
					.index_stride  = mesh.index_stride,
					.dynamic	   = dynamic,
				};

				const bool created = gi.create_instance(desc, instance.backend_instance);

				if (!created)
					return false;
			}
		}

		// anything not seen in this snapshot has left the scene
		{
			ZoneScopedN("gi_remove_missing_instances");

			for (u32 i = 0; i < instances.size();)
			{
				instance_t& instance = instances[i];

				if (instance.seen == frame)
				{
					++i;
					continue;
				}

				if (instance.backend_instance.is_valid())
				{
					const bool destroyed = gi.destroy_instance(instance.backend_instance);

					if (!destroyed)
						return false;
				}

				instance_indices.erase(instance.key);

				if (i + 1 != instances.size())
				{
					instances[i]					   = instances.back();
					instance_indices[instances[i].key] = i;
				}

				instances.pop_back();
			}
		}

		return true;
	}

	gfx_handle_t stock_world_renderer_gi_state_t::create_texture(format_e format, const char* name)
	{
		texture_desc_t desc{
			.texture_format = format,
			.initial_states = resource_state_non_ps_resource,
			.size			= size,
			.flags			= tf_is_2d | tf_sampled | tf_gpu_write,
			.views			= {{.type = view_type::sampled}, {.type = view_type::gpu_write}},
			.view_count		= 2,
		};
		desc.set_name(name);
		const gfx_handle_t texture = gfx_backend::get().create_texture(desc);
		if (texture.is_null())
			SFG_ERR("Failed to create GI texture {0}", name);

		return texture;
	}
}
