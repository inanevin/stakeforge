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

#include "stock_world_renderer_v2_core_context.hpp"
#include "stock_world_renderer_v2_gpu_data.hpp"
#include "stock_world_renderer_v2_snapshot.hpp"

#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/util/render_util.hpp"
#include "core/io/assert.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/resources/vertex.hpp"
#include "core/runtime/ui/ui_renderer.hpp"
#include "core/runtime/world_renderer/stock_world_renderer_gpu_entity.hpp"

#include <algorithm>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		void create_staged_structured_buffer(buffer_t& out_buffer, u32 structure_size, u32 structure_count, bitmask_t<u16> gpu_flags, const char* staging_name, const char* gpu_name)
		{
			const u32 byte_size = structure_size * structure_count;

			resource_desc_t staging_desc = {};
			staging_desc.size			 = byte_size;
			staging_desc.flags			 = resource_flags::rf_cpu_visible;
			staging_desc.set_name(staging_name);

			resource_desc_t gpu_desc = {};
			gpu_desc.size			 = byte_size;
			gpu_desc.structure_size	 = structure_size;
			gpu_desc.structure_count = structure_count;
			gpu_desc.flags			 = gpu_flags;
			gpu_desc.set_name(gpu_name);

			out_buffer.create(staging_desc, gpu_desc);
		}
	}

	void stock_world_renderer_v2_core_context_t::init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());
		SFG_ASSERT(config.entity_max > 0);
		SFG_ASSERT(config.bone_max > 0);
		SFG_ASSERT(config.shadow_view_max <= STOCK_WORLD_RENDERER_V2_SHADOW_VIEW_CAPACITY);
		SFG_ASSERT(config.reflection_probe_max <= STOCK_WORLD_RENDERER_V2_REFLECTION_ALLOCATION_CAPACITY);
		SFG_ASSERT((debug_draw_config.line_vertex_max_count == 0) == (debug_draw_config.line_index_max_count == 0));
		SFG_ASSERT((debug_draw_config.triangle_vertex_max_count == 0) == (debug_draw_config.triangle_index_max_count == 0));
		SFG_ASSERT((debug_draw_config.text_vertex_max_count == 0) == (debug_draw_config.text_index_max_count == 0));

		_config			   = config;
		_debug_draw_config = debug_draw_config;
		_material_max	   = std::max(config.material_max, 1u);
		_light_max		   = std::max(config.light_max, 1u);
		_mesh_draw_max	   = std::max(config.mesh_draw_max, 1u);
		_view_max		   = std::max(16u, 1u + static_cast<u32>(config.shadow_view_max) + (config.reflection_probe_max > 0 ? 6u : 0u));

		const u64 reflection_pass_multiplier = config.reflection_probe_max > 0 ? 12ull : 0ull;
		const u64 mesh_pass_multiplier		 = 4ull + static_cast<u64>(config.shadow_view_max) + reflection_pass_multiplier;
		const u64 mesh_instance_max			 = static_cast<u64>(_mesh_draw_max) * mesh_pass_multiplier;
		SFG_ASSERT(mesh_instance_max <= UINT32_MAX / sizeof(stock_world_renderer_v2_gpu_mesh_instance_t));
		_mesh_instance_max = static_cast<u32>(mesh_instance_max);

		const u32 sprite_max	  = std::max(std::min(config.sprite_max, config.entity_max), 1u);
		const u64 sprite_inst_max = static_cast<u64>(sprite_max) * mesh_pass_multiplier;
		SFG_ASSERT(sprite_inst_max <= UINT32_MAX / sizeof(stock_world_renderer_v2_gpu_sprite_instance_t));
		_sprite_instance_max = static_cast<u32>(sprite_inst_max);

		_line_max				= std::max(std::min(config.line_max, config.entity_max), 1u);
		const u64 line_inst_max = static_cast<u64>(_line_max) * (4ull + reflection_pass_multiplier);
		SFG_ASSERT(line_inst_max <= UINT32_MAX / sizeof(stock_world_renderer_v2_gpu_line_instance_t));
		_line_instance_max = static_cast<u32>(line_inst_max);

		const u64 particle_pass_mult = 2ull + (config.reflection_probe_max > 0 ? 6ull : 0ull);
		const u32 emitter_base		 = std::max(std::min(config.particle_max, config.entity_max), 1u);
		const u64 emitter_max		 = static_cast<u64>(emitter_base) * particle_pass_mult;
		SFG_ASSERT(emitter_max <= UINT32_MAX / sizeof(stock_world_renderer_v2_gpu_particle_emitter_t));
		_particle_emitter_max = static_cast<u32>(emitter_max);

		const u64 particle_inst_max = static_cast<u64>(std::max(config.particle_max, 1u)) * particle_pass_mult;
		SFG_ASSERT(particle_inst_max <= UINT32_MAX / sizeof(stock_world_renderer_v2_gpu_particle_instance_t));
		_particle_instance_max = static_cast<u32>(particle_inst_max);

		render_util_t::ensure_world_resolution(_config.size);

		gfx_backend& backend = gfx_backend::get();

		resource_desc_t scene_cbv_desc = {};
		scene_cbv_desc.size			   = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_scene_t));
		scene_cbv_desc.flags		   = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible;
		scene_cbv_desc.set_name("world_v2_scene_cbv");

		resource_desc_t canvas_view_cbv_desc = {};
		canvas_view_cbv_desc.size			 = static_cast<u32>(sizeof(mat4x4_t));
		canvas_view_cbv_desc.flags			 = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible;
		canvas_view_cbv_desc.set_name("world_v2_canvas_view_cbv");

		resource_desc_t canvas_entities_desc = {};
		canvas_entities_desc.size			 = static_cast<u32>(sizeof(stock_world_renderer_gpu_entity_t)) * STOCK_WORLD_RENDERER_V2_WORLD_CANVAS_ENTITY_MAX;
		canvas_entities_desc.structure_size	 = static_cast<u32>(sizeof(stock_world_renderer_gpu_entity_t));
		canvas_entities_desc.structure_count = STOCK_WORLD_RENDERER_V2_WORLD_CANVAS_ENTITY_MAX;
		canvas_entities_desc.flags			 = resource_flags::rf_storage_buffer | resource_flags::rf_cpu_visible;
		canvas_entities_desc.set_name("world_v2_canvas_entities");

		const bitmask_t<u16> srv_gpu_flags = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only;

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			SFG_ASSERT(frame.cmd_prepare.is_null());
			SFG_ASSERT(frame.cmd_depth.is_null());
			SFG_ASSERT(frame.cmd_gbuffer.is_null());
			SFG_ASSERT(frame.cmd_lighting.is_null());
			SFG_ASSERT(frame.cmd_forward.is_null());
			SFG_ASSERT(frame.cmd_post.is_null());
			SFG_ASSERT(frame.cmd_finalize.is_null());
			SFG_ASSERT(frame.cmd_clustered_lighting.is_null());
			SFG_ASSERT(frame.clustered_lighting_semaphore.is_null());

			frame.cmd_prepare = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_prepare",
				.record_timings = config.record_timings,
			});

			frame.cmd_depth = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_depth",
				.record_timings = config.record_timings,
			});

			frame.cmd_gbuffer = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_gbuffer",
				.record_timings = config.record_timings,
			});

			frame.cmd_lighting = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_lighting",
				.record_timings = config.record_timings,
			});

			frame.cmd_forward = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_forward",
				.record_timings = config.record_timings,
			});

			frame.cmd_post = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_post",
				.record_timings = config.record_timings,
			});

			frame.cmd_finalize = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_finalize",
				.record_timings = config.record_timings,
			});

			frame.cmd_clustered_lighting = backend.create_command_buffer({
				.type			= command_type::compute,
				.debug_name		= "world_v2_clusters",
				.record_timings = config.record_timings,
			});

			frame.clustered_lighting_semaphore = backend.create_semaphore();

			frame.scene_cbv.create(scene_cbv_desc);
			frame.world_canvas_view_cbv.create(canvas_view_cbv_desc);
			frame.world_canvas_entities.create(canvas_entities_desc);

			create_staged_structured_buffer(frame.views, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_view_t)), _view_max, srv_gpu_flags, "world_v2_views_staging", "world_v2_views");
			create_staged_structured_buffer(frame.entities, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_entity_t)), _config.entity_max, srv_gpu_flags, "world_v2_entities_staging", "world_v2_entities");
			create_staged_structured_buffer(frame.previous_entities, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_entity_previous_t)), _config.entity_max, srv_gpu_flags, "world_v2_previous_entities_staging", "world_v2_previous_entities");
			create_staged_structured_buffer(frame.bones, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_bone_t)), _config.bone_max, srv_gpu_flags, "world_v2_bones_staging", "world_v2_bones");
			create_staged_structured_buffer(frame.previous_bones, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_bone_previous_t)), _config.bone_max, srv_gpu_flags, "world_v2_previous_bones_staging", "world_v2_previous_bones");
			create_staged_structured_buffer(frame.materials, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_material_t)), _material_max, srv_gpu_flags, "world_v2_materials_staging", "world_v2_materials");
			create_staged_structured_buffer(frame.mesh_instances, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_mesh_instance_t)), _mesh_instance_max, srv_gpu_flags, "world_v2_mesh_instances_staging", "world_v2_mesh_instances");
			create_staged_structured_buffer(frame.sprite_instances, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_sprite_instance_t)), _sprite_instance_max, srv_gpu_flags, "world_v2_sprite_instances_staging", "world_v2_sprite_instances");
			create_staged_structured_buffer(frame.lines, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_line_t)), _line_max, srv_gpu_flags, "world_v2_lines_staging", "world_v2_lines");
			create_staged_structured_buffer(frame.line_instances, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_line_instance_t)), _line_instance_max, srv_gpu_flags, "world_v2_line_instances_staging", "world_v2_line_instances");
			create_staged_structured_buffer(frame.particle_emitters, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_particle_emitter_t)), _particle_emitter_max, srv_gpu_flags, "world_v2_particle_emitters_staging", "world_v2_particle_emitters");
			create_staged_structured_buffer(frame.particle_instances, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_particle_instance_t)), _particle_instance_max, srv_gpu_flags, "world_v2_particle_instances_staging", "world_v2_particle_instances");
			create_staged_structured_buffer(frame.lights, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_light_t)), _light_max, srv_gpu_flags, "world_v2_lights_staging", "world_v2_lights");

			if (debug_draw_config.texture_max_count > 0)
			{
				resource_desc_t desc = {};
				desc.size			 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_debug_texture_t)) * debug_draw_config.texture_max_count;
				desc.structure_size	 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_debug_texture_t));
				desc.structure_count = debug_draw_config.texture_max_count;
				desc.flags			 = resource_flags::rf_storage_buffer | resource_flags::rf_cpu_visible;
				desc.set_name("world_v2_debug_textures");
				frame.debug_textures.create(desc);
			}

			if (debug_draw_config.line_vertex_max_count > 0)
			{
				resource_desc_t vb_desc = {};
				vb_desc.size			= debug_draw_config.line_vertex_max_count * static_cast<u32>(sizeof(vertex_debug_line_t));
				vb_desc.flags			= resource_flags::rf_vertex_buffer | resource_flags::rf_cpu_visible;
				vb_desc.set_name("world_v2_debug_line_vb");
				frame.debug_line_vb.create(vb_desc);

				resource_desc_t ib_desc = {};
				ib_desc.size			= debug_draw_config.line_index_max_count * static_cast<u32>(sizeof(primitive_index));
				ib_desc.flags			= resource_flags::rf_index_buffer | resource_flags::rf_cpu_visible;
				ib_desc.set_name("world_v2_debug_line_ib");
				frame.debug_line_ib.create(ib_desc);
			}

			if (debug_draw_config.triangle_vertex_max_count > 0)
			{
				resource_desc_t vb_desc = {};
				vb_desc.size			= debug_draw_config.triangle_vertex_max_count * static_cast<u32>(sizeof(vertex_debug_triangle_t));
				vb_desc.flags			= resource_flags::rf_vertex_buffer | resource_flags::rf_cpu_visible;
				vb_desc.set_name("world_v2_debug_triangle_vb");
				frame.debug_triangle_vb.create(vb_desc);

				resource_desc_t ib_desc = {};
				ib_desc.size			= debug_draw_config.triangle_index_max_count * static_cast<u32>(sizeof(primitive_index));
				ib_desc.flags			= resource_flags::rf_index_buffer | resource_flags::rf_cpu_visible;
				ib_desc.set_name("world_v2_debug_triangle_ib");
				frame.debug_triangle_ib.create(ib_desc);
			}

			if (debug_draw_config.text_vertex_max_count > 0)
			{
				resource_desc_t vb_desc = {};
				vb_desc.size			= debug_draw_config.text_vertex_max_count * static_cast<u32>(sizeof(vertex_debug_text_t));
				vb_desc.flags			= resource_flags::rf_vertex_buffer | resource_flags::rf_cpu_visible;
				vb_desc.set_name("world_v2_debug_text_vb");
				frame.debug_text_vb.create(vb_desc);

				resource_desc_t ib_desc = {};
				ib_desc.size			= debug_draw_config.text_index_max_count * static_cast<u32>(sizeof(primitive_index));
				ib_desc.flags			= resource_flags::rf_index_buffer | resource_flags::rf_cpu_visible;
				ib_desc.set_name("world_v2_debug_text_ib");
				frame.debug_text_ib.create(ib_desc);
			}
		}

		create_textures(_config.size);
		_shadow_context.init({
			.view_max		= _config.shadow_view_max,
			.record_timings = _config.record_timings,
		});
		_reflection_context.init({
			.allocation_max = static_cast<u16>(_config.reflection_probe_max),
			.record_timings = _config.record_timings,
		});
		_ssao_context.init(_config.record_timings);
		_gi_context.init(_config);
		_post_context.init(_config.record_timings);

		_canvas_before_renderer = new ui::ui_renderer_t{};
		_canvas_before_renderer->init({
			.vertex_buffer_max_bytes = _config.canvas_vertex_max_bytes,
			.index_buffer_max_bytes	 = _config.canvas_index_max_bytes,
			.world_canvas_max		 = _config.entity_max,
		});

		_canvas_after_renderer = new ui::ui_renderer_t{};
		_canvas_after_renderer->init({
			.vertex_buffer_max_bytes = _config.canvas_vertex_max_bytes,
			.index_buffer_max_bytes	 = _config.canvas_index_max_bytes,
			.world_canvas_max		 = _config.entity_max,
		});

		_retire_semaphore = backend.create_semaphore();
		_retire_value	  = 0;

		for (u64& value : _retire_values)
			value = 0;
	}

	void stock_world_renderer_v2_core_context_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		gfx_backend& backend = gfx_backend::get();

		if (!_retire_semaphore.is_null())
		{
			backend.destroy_semaphore(_retire_semaphore);
			_retire_semaphore = {};
		}

		_retire_value = 0;

		for (u64& value : _retire_values)
			value = 0;

		if (_canvas_before_renderer != nullptr)
		{
			_canvas_before_renderer->uninit();
			delete _canvas_before_renderer;
			_canvas_before_renderer = nullptr;
		}

		if (_canvas_after_renderer != nullptr)
		{
			_canvas_after_renderer->uninit();
			delete _canvas_after_renderer;
			_canvas_after_renderer = nullptr;
		}

		_post_context.uninit();
		_gi_context.uninit();
		_ssao_context.uninit();
		_reflection_context.uninit();
		_shadow_context.uninit();
		destroy_textures();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			backend.destroy_command_buffer(frame.cmd_prepare);
			backend.destroy_command_buffer(frame.cmd_depth);
			backend.destroy_command_buffer(frame.cmd_gbuffer);
			backend.destroy_command_buffer(frame.cmd_lighting);
			backend.destroy_command_buffer(frame.cmd_forward);
			backend.destroy_command_buffer(frame.cmd_post);
			backend.destroy_command_buffer(frame.cmd_finalize);
			backend.destroy_command_buffer(frame.cmd_clustered_lighting);
			backend.destroy_semaphore(frame.clustered_lighting_semaphore);

			frame.scene_cbv.destroy();
			frame.world_canvas_view_cbv.destroy();
			frame.world_canvas_entities.destroy();
			frame.views.destroy();
			frame.entities.destroy();
			frame.previous_entities.destroy();
			frame.bones.destroy();
			frame.previous_bones.destroy();
			frame.materials.destroy();
			frame.mesh_instances.destroy();
			frame.sprite_instances.destroy();
			frame.lines.destroy();
			frame.line_instances.destroy();
			frame.particle_emitters.destroy();
			frame.particle_instances.destroy();
			frame.lights.destroy();

			if (!frame.debug_textures.get_gpu().is_null())
				frame.debug_textures.destroy();

			if (!frame.debug_line_vb.get_gpu().is_null())
				frame.debug_line_vb.destroy();

			if (!frame.debug_line_ib.get_gpu().is_null())
				frame.debug_line_ib.destroy();

			if (!frame.debug_triangle_vb.get_gpu().is_null())
				frame.debug_triangle_vb.destroy();

			if (!frame.debug_triangle_ib.get_gpu().is_null())
				frame.debug_triangle_ib.destroy();

			if (!frame.debug_text_vb.get_gpu().is_null())
				frame.debug_text_vb.destroy();

			if (!frame.debug_text_ib.get_gpu().is_null())
				frame.debug_text_ib.destroy();

			frame = {};
		}

		_config				   = {};
		_debug_draw_config	   = {};
		_material_max		   = 0;
		_light_max			   = 0;
		_mesh_draw_max		   = 0;
		_mesh_instance_max	   = 0;
		_sprite_instance_max   = 0;
		_line_max			   = 0;
		_line_instance_max	   = 0;
		_particle_emitter_max  = 0;
		_particle_instance_max = 0;
		_view_max			   = 0;
	}

	void stock_world_renderer_v2_core_context_t::resize(vec2u16_t size)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		render_util_t::ensure_world_resolution(size);

		if (size == _config.size)
			return;

		destroy_textures();
		create_textures(size);
		_post_context.reset_exposure_history();

		if (_retire_values[0] != 0)
			_post_context.destroy_smaa_resources();
		else
			_post_context.resize_smaa(size);

		if (_retire_values[1] != 0)
			_ssao_context.destroy_resources();
		else
			_ssao_context.resize(size);

		if (_retire_values[2] != 0)
			_post_context.destroy_bloom_resources();
		else
			_post_context.resize_bloom(size);

		if (_retire_values[3] != 0)
			_gi_context.destroy_resources();
		else
			_gi_context.resize(size);

		if (_retire_values[4] != 0)
			_post_context.destroy_exposure_resources();

		for (u64& value : _retire_values)
			value = 0;
	}

	void stock_world_renderer_v2_core_context_t::tick_optional_contexts(const stock_world_renderer_v2_snapshot_t& snapshot)
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		const bool requested[5] = {
			snapshot.post_process.smaa.enabled != 0,
			snapshot.post_process.ssao.enabled != 0,
			snapshot.post_process.bloom.enabled != 0,
			snapshot.environment.gi.enabled,
			snapshot.post_process.exposure_mode == exposure_mode_e::automatic,
		};
		const bool created[5] = {
			_post_context.is_smaa_created(),
			_ssao_context.is_created(),
			_post_context.is_bloom_created(),
			_gi_context.is_created(),
			_post_context.is_exposure_created(),
		};

		gfx_backend& backend	  = gfx_backend::get();
		u8			 release_mask = 0;
		u8			 retire_mask  = 0;

		for (u8 i = 0; i < 5; ++i)
		{
			if (requested[i])
			{
				_retire_values[i] = 0;
			}
			else if (created[i])
			{
				if (_retire_values[i] == 0)
					retire_mask |= static_cast<u8>(1u << i);
				else if (backend.get_completed_semaphore_value(_retire_semaphore) >= _retire_values[i])
				{
					release_mask |= static_cast<u8>(1u << i);
					_retire_values[i] = 0;
				}
			}
		}

		if (retire_mask != 0)
		{
			++_retire_value;
			backend.queue_signal(backend.get_queue_gfx(), &_retire_semaphore, &_retire_value, 1);

			for (u8 i = 0; i < 5; ++i)
			{
				if ((retire_mask & (1u << i)) != 0)
					_retire_values[i] = _retire_value;
			}
		}

		if ((release_mask & 1u) != 0)
			_post_context.destroy_smaa_resources();

		if ((release_mask & 2u) != 0)
			_ssao_context.destroy_resources();

		if ((release_mask & 4u) != 0)
			_post_context.destroy_bloom_resources();

		if ((release_mask & 8u) != 0)
			_gi_context.destroy_resources();

		if ((release_mask & 16u) != 0)
			_post_context.destroy_exposure_resources();

		const vec2u16_t size = _config.size;

		if (requested[0] && !created[0])
			_post_context.create_smaa_resources(size);

		if (requested[1] && !created[1])
			_ssao_context.create_resources(size);

		if (requested[2] && !created[2])
			_post_context.create_bloom_resources(size);

		if (requested[3] && !created[3])
			_gi_context.create_resources(size);

		if (requested[4] && !created[4])
			_post_context.create_exposure_resources();
	}

	void stock_world_renderer_v2_core_context_t::ensure_light_cluster_capacity(u8 frame_index, u32 cluster_count)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		frame_data_t& frame = _pfd[frame_index];

		if (frame.light_cluster_capacity >= cluster_count)
			return;

		const u32 grown_capacity = std::max(cluster_count, frame.light_cluster_capacity * 2u);
		destroy_light_cluster_buffers(frame_index);
		create_light_cluster_buffers(frame_index, grown_capacity);
	}

	void stock_world_renderer_v2_core_context_t::create_light_cluster_buffers(u8 frame_index, u32 cluster_count)
	{
		frame_data_t& frame = _pfd[frame_index];
		SFG_ASSERT(frame.light_cluster_buffer.is_null());
		SFG_ASSERT(frame.light_cluster_indices_buffer.is_null());

		const u32 safe_count = std::max(cluster_count, 1u);

		resource_desc_t cluster_desc = {};
		cluster_desc.size			 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_light_cluster_t)) * safe_count;
		cluster_desc.structure_size	 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_light_cluster_t));
		cluster_desc.structure_count = safe_count;
		cluster_desc.flags			 = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only | resource_flags::rf_gpu_write;
		cluster_desc.set_name("world_v2_light_clusters");

		const u32		index_count	 = safe_count * STOCK_WORLD_RENDERER_V2_CLUSTER_LIGHT_CAPACITY;
		resource_desc_t indices_desc = {};
		indices_desc.size			 = static_cast<u32>(sizeof(u32)) * index_count;
		indices_desc.structure_size	 = static_cast<u32>(sizeof(u32));
		indices_desc.structure_count = index_count;
		indices_desc.flags			 = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only | resource_flags::rf_gpu_write;
		indices_desc.set_name("world_v2_light_cluster_indices");

		gfx_backend& backend = gfx_backend::get();

		frame.light_cluster_buffer					 = backend.create_resource(cluster_desc);
		frame.light_cluster_indices_buffer			 = backend.create_resource(indices_desc);
		frame.light_cluster_buffer_index			 = backend.get_resource_gpu_index(frame.light_cluster_buffer);
		frame.light_cluster_buffer_uav_index		 = backend.get_resource_gpu_index(frame.light_cluster_buffer, true);
		frame.light_cluster_indices_buffer_index	 = backend.get_resource_gpu_index(frame.light_cluster_indices_buffer);
		frame.light_cluster_indices_buffer_uav_index = backend.get_resource_gpu_index(frame.light_cluster_indices_buffer, true);
		frame.light_cluster_capacity				 = safe_count;
	}

	void stock_world_renderer_v2_core_context_t::destroy_light_cluster_buffers(u8 frame_index)
	{
		frame_data_t& frame = _pfd[frame_index];
		SFG_ASSERT(!frame.light_cluster_buffer.is_null());
		SFG_ASSERT(!frame.light_cluster_indices_buffer.is_null());

		gfx_backend& backend = gfx_backend::get();
		backend.destroy_resource(frame.light_cluster_buffer);
		backend.destroy_resource(frame.light_cluster_indices_buffer);

		frame.light_cluster_buffer					 = {};
		frame.light_cluster_indices_buffer			 = {};
		frame.light_cluster_buffer_index			 = NULL_GPU_INDEX;
		frame.light_cluster_buffer_uav_index		 = NULL_GPU_INDEX;
		frame.light_cluster_indices_buffer_index	 = NULL_GPU_INDEX;
		frame.light_cluster_indices_buffer_uav_index = NULL_GPU_INDEX;
		frame.light_cluster_capacity				 = 0;
	}

	void stock_world_renderer_v2_core_context_t::create_textures(vec2u16_t size)
	{
		texture_desc_t depth_desc		= {};
		depth_desc.texture_format		= format_e::r32_sfloat;
		depth_desc.depth_stencil_format = format_e::d32_sfloat;
		depth_desc.initial_states		= resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource;
		depth_desc.size					= size;
		depth_desc.flags				= texture_flags::tf_depth_texture | texture_flags::tf_typeless | texture_flags::tf_is_2d | texture_flags::tf_sampled;
		depth_desc.view_count			= 3;
		depth_desc.views[0]				= {.type = view_type::depth_stencil};
		depth_desc.views[1]				= {.type = view_type::depth_stencil, .read_only = 1};
		depth_desc.views[2]				= {.type = view_type::sampled};
		depth_desc.clear_values[0]		= 0.0f;
		depth_desc.set_name("world_v2_depth");

		texture_desc_t view_model_depth_desc	   = {};
		view_model_depth_desc.texture_format	   = format_e::d32_sfloat;
		view_model_depth_desc.depth_stencil_format = format_e::d32_sfloat;
		view_model_depth_desc.initial_states	   = resource_state_depth_read;
		view_model_depth_desc.size				   = size;
		view_model_depth_desc.flags				   = texture_flags::tf_depth_texture | texture_flags::tf_is_2d;
		view_model_depth_desc.view_count		   = 2;
		view_model_depth_desc.views[0]			   = {.type = view_type::depth_stencil};
		view_model_depth_desc.views[1]			   = {.type = view_type::depth_stencil, .read_only = 1};
		view_model_depth_desc.clear_values[0]	   = 0.0f;
		view_model_depth_desc.set_name("world_v2_view_model_depth");

		texture_desc_t gbuffer_albedo_desc = {};
		gbuffer_albedo_desc.texture_format = format_e::r8g8b8a8_srgb;
		gbuffer_albedo_desc.initial_states = resource_state_ps_resource;
		gbuffer_albedo_desc.size		   = size;
		gbuffer_albedo_desc.flags		   = texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d;
		gbuffer_albedo_desc.view_count	   = 2;
		gbuffer_albedo_desc.views[0]	   = {.type = view_type::render_target};
		gbuffer_albedo_desc.views[1]	   = {.type = view_type::sampled};
		gbuffer_albedo_desc.set_name("world_v2_gbuffer_albedo");

		texture_desc_t gbuffer_normal_desc = {};
		gbuffer_normal_desc.texture_format = format_e::r10g0b10a2_unorm;
		gbuffer_normal_desc.initial_states = resource_state_non_ps_resource | resource_state_ps_resource;
		gbuffer_normal_desc.size		   = size;
		gbuffer_normal_desc.flags		   = texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d;
		gbuffer_normal_desc.view_count	   = 2;
		gbuffer_normal_desc.views[0]	   = {.type = view_type::render_target};
		gbuffer_normal_desc.views[1]	   = {.type = view_type::sampled};
		gbuffer_normal_desc.set_name("world_v2_gbuffer_normal");

		texture_desc_t gbuffer_orm_desc = {};
		gbuffer_orm_desc.texture_format = format_e::r8g8b8a8_unorm;
		gbuffer_orm_desc.initial_states = resource_state_ps_resource;
		gbuffer_orm_desc.size			= size;
		gbuffer_orm_desc.flags			= texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d;
		gbuffer_orm_desc.view_count		= 2;
		gbuffer_orm_desc.views[0]		= {.type = view_type::render_target};
		gbuffer_orm_desc.views[1]		= {.type = view_type::sampled};
		gbuffer_orm_desc.set_name("world_v2_gbuffer_orm");

		texture_desc_t gbuffer_emissive_desc = {};
		gbuffer_emissive_desc.texture_format = format_e::r11g11b10_sfloat;
		gbuffer_emissive_desc.initial_states = resource_state_ps_resource;
		gbuffer_emissive_desc.size			 = size;
		gbuffer_emissive_desc.flags			 = texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d;
		gbuffer_emissive_desc.view_count	 = 2;
		gbuffer_emissive_desc.views[0]		 = {.type = view_type::render_target};
		gbuffer_emissive_desc.views[1]		 = {.type = view_type::sampled};
		gbuffer_emissive_desc.set_name("world_v2_gbuffer_emissive");

		texture_desc_t lighting_desc = {};
		lighting_desc.texture_format = format_e::r16g16b16a16_sfloat;
		lighting_desc.initial_states = resource_state_ps_resource;
		lighting_desc.size			 = size;
		lighting_desc.flags			 = texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d;
		lighting_desc.view_count	 = 2;
		lighting_desc.views[0]		 = {.type = view_type::sampled};
		lighting_desc.views[1]		 = {.type = view_type::render_target};
		lighting_desc.set_name("world_v2_lighting");

		texture_desc_t world_desc = {};
		world_desc.texture_format = format_e::r8g8b8a8_srgb;
		world_desc.initial_states = resource_state_ps_resource;
		world_desc.size			  = size;
		world_desc.flags		  = texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d;
		world_desc.view_count	  = 2;
		world_desc.views[0]		  = {.type = view_type::sampled};
		world_desc.views[1]		  = {.type = view_type::render_target};
		world_desc.set_name("world_v2_final");

		const u32 cluster_count_x = (static_cast<u32>(size.x) + STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE;
		const u32 cluster_count_y = (static_cast<u32>(size.y) + STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_V2_CLUSTER_TILE_SIZE;
		const u32 cluster_count	  = cluster_count_x * cluster_count_y * STOCK_WORLD_RENDERER_V2_CLUSTER_DEPTH_SLICE_COUNT;

		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			SFG_ASSERT(frame.depth_texture.is_null());
			SFG_ASSERT(frame.view_model_depth_texture.is_null());
			SFG_ASSERT(frame.gbuffer_albedo.is_null());
			SFG_ASSERT(frame.gbuffer_normal.is_null());
			SFG_ASSERT(frame.gbuffer_orm.is_null());
			SFG_ASSERT(frame.gbuffer_emissive.is_null());
			SFG_ASSERT(frame.lighting_texture.is_null());
			SFG_ASSERT(frame.world_texture.is_null());

			frame.depth_texture			   = backend.create_texture(depth_desc);
			frame.view_model_depth_texture = backend.create_texture(view_model_depth_desc);
			frame.gbuffer_albedo		   = backend.create_texture(gbuffer_albedo_desc);
			frame.gbuffer_normal		   = backend.create_texture(gbuffer_normal_desc);
			frame.gbuffer_orm			   = backend.create_texture(gbuffer_orm_desc);
			frame.gbuffer_emissive		   = backend.create_texture(gbuffer_emissive_desc);
			frame.lighting_texture		   = backend.create_texture(lighting_desc);
			frame.world_texture			   = backend.create_texture(world_desc);

			frame.depth_texture_index	 = backend.get_texture_gpu_index(frame.depth_texture, 2);
			frame.gbuffer_albedo_index	 = backend.get_texture_gpu_index(frame.gbuffer_albedo, 1);
			frame.gbuffer_normal_index	 = backend.get_texture_gpu_index(frame.gbuffer_normal, 1);
			frame.gbuffer_orm_index		 = backend.get_texture_gpu_index(frame.gbuffer_orm, 1);
			frame.gbuffer_emissive_index = backend.get_texture_gpu_index(frame.gbuffer_emissive, 1);
			frame.lighting_texture_index = backend.get_texture_gpu_index(frame.lighting_texture, 0);
			frame.world_texture_index	 = backend.get_texture_gpu_index(frame.world_texture, 0);

			create_light_cluster_buffers(static_cast<u8>(i), cluster_count);
		}

		_config.size = size;
	}

	void stock_world_renderer_v2_core_context_t::destroy_textures()
	{
		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			SFG_ASSERT(!frame.depth_texture.is_null());
			SFG_ASSERT(!frame.view_model_depth_texture.is_null());
			SFG_ASSERT(!frame.gbuffer_albedo.is_null());
			SFG_ASSERT(!frame.gbuffer_normal.is_null());
			SFG_ASSERT(!frame.gbuffer_orm.is_null());
			SFG_ASSERT(!frame.gbuffer_emissive.is_null());
			SFG_ASSERT(!frame.lighting_texture.is_null());
			SFG_ASSERT(!frame.world_texture.is_null());

			destroy_light_cluster_buffers(static_cast<u8>(i));

			backend.destroy_texture(frame.depth_texture);
			backend.destroy_texture(frame.view_model_depth_texture);
			backend.destroy_texture(frame.gbuffer_albedo);
			backend.destroy_texture(frame.gbuffer_normal);
			backend.destroy_texture(frame.gbuffer_orm);
			backend.destroy_texture(frame.gbuffer_emissive);
			backend.destroy_texture(frame.lighting_texture);
			backend.destroy_texture(frame.world_texture);

			frame.depth_texture			   = {};
			frame.view_model_depth_texture = {};
			frame.gbuffer_albedo		   = {};
			frame.gbuffer_normal		   = {};
			frame.gbuffer_orm			   = {};
			frame.gbuffer_emissive		   = {};
			frame.lighting_texture		   = {};
			frame.world_texture			   = {};
			frame.depth_texture_index	   = NULL_GPU_INDEX;
			frame.gbuffer_albedo_index	   = NULL_GPU_INDEX;
			frame.gbuffer_normal_index	   = NULL_GPU_INDEX;
			frame.gbuffer_orm_index		   = NULL_GPU_INDEX;
			frame.gbuffer_emissive_index   = NULL_GPU_INDEX;
			frame.lighting_texture_index   = NULL_GPU_INDEX;
			frame.world_texture_index	   = NULL_GPU_INDEX;
		}

		_config.size = vec2u16_t::zero;
	}
}
