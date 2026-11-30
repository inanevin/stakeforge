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

#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/util/render_util.hpp"
#include "core/io/assert.hpp"
#include "core/runtime/engine/engine_threads.hpp"

#include <algorithm>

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

	void stock_world_renderer_v2_core_context_t::init(const world_render_context_config_t& config)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());
		SFG_ASSERT(config.entity_max > 0);
		SFG_ASSERT(config.bone_max > 0);
		SFG_ASSERT(config.shadow_view_max <= STOCK_WORLD_RENDERER_V2_SHADOW_VIEW_CAPACITY);

		_config		   = config;
		_material_max  = std::max(config.material_max, 1u);
		_mesh_draw_max = std::max(config.mesh_draw_max, 1u);
		_view_max	   = std::max(16u, 1u + static_cast<u32>(config.shadow_view_max) + (config.reflection_probe_max > 0 ? 6u : 0u));

		const u64 instance_max = static_cast<u64>(_mesh_draw_max) * (2ull + static_cast<u64>(config.shadow_view_max));
		SFG_ASSERT(instance_max <= UINT32_MAX / sizeof(stock_world_renderer_v2_gpu_mesh_instance_t));
		_mesh_instance_max = static_cast<u32>(instance_max);

		render_util_t::ensure_world_resolution(_config.size);

		gfx_backend& backend = gfx_backend::get();

		resource_desc_t scene_cbv_desc = {};
		scene_cbv_desc.size			   = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_scene_t));
		scene_cbv_desc.flags		   = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible;
		scene_cbv_desc.set_name("world_v2_scene_cbv");

		const bitmask_t<u16> srv_gpu_flags = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only;

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			SFG_ASSERT(frame.cmd_prepare.is_null());
			SFG_ASSERT(frame.cmd_depth.is_null());
			SFG_ASSERT(frame.cmd_gbuffer.is_null());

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

			frame.scene_cbv.create(scene_cbv_desc);

			create_staged_structured_buffer(frame.views, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_view_t)), _view_max, srv_gpu_flags, "world_v2_views_staging", "world_v2_views");
			create_staged_structured_buffer(frame.entities, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_entity_t)), _config.entity_max, srv_gpu_flags, "world_v2_entities_staging", "world_v2_entities");
			create_staged_structured_buffer(frame.previous_entities, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_entity_previous_t)), _config.entity_max, srv_gpu_flags, "world_v2_previous_entities_staging", "world_v2_previous_entities");
			create_staged_structured_buffer(frame.bones, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_bone_t)), _config.bone_max, srv_gpu_flags, "world_v2_bones_staging", "world_v2_bones");
			create_staged_structured_buffer(frame.previous_bones, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_bone_previous_t)), _config.bone_max, srv_gpu_flags, "world_v2_previous_bones_staging", "world_v2_previous_bones");
			create_staged_structured_buffer(frame.materials, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_material_t)), _material_max, srv_gpu_flags, "world_v2_materials_staging", "world_v2_materials");
			create_staged_structured_buffer(frame.mesh_instances, static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_mesh_instance_t)), _mesh_instance_max, srv_gpu_flags, "world_v2_mesh_instances_staging", "world_v2_mesh_instances");
		}

		create_textures(_config.size);
		_shadow_context.init({
			.view_max		= _config.shadow_view_max,
			.record_timings = _config.record_timings,
		});
	}

	void stock_world_renderer_v2_core_context_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		_shadow_context.uninit();
		destroy_textures();

		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			backend.destroy_command_buffer(frame.cmd_prepare);
			backend.destroy_command_buffer(frame.cmd_depth);
			backend.destroy_command_buffer(frame.cmd_gbuffer);

			frame.scene_cbv.destroy();
			frame.views.destroy();
			frame.entities.destroy();
			frame.previous_entities.destroy();
			frame.bones.destroy();
			frame.previous_bones.destroy();
			frame.materials.destroy();
			frame.mesh_instances.destroy();

			frame = {};
		}

		_config			   = {};
		_material_max	   = 0;
		_mesh_draw_max	   = 0;
		_mesh_instance_max = 0;
		_view_max		   = 0;
	}

	void stock_world_renderer_v2_core_context_t::resize(vec2u16_t size)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		render_util_t::ensure_world_resolution(size);

		if (size == _config.size)
			return;

		destroy_textures();
		create_textures(size);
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

		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			SFG_ASSERT(frame.depth_texture.is_null());
			SFG_ASSERT(frame.gbuffer_albedo.is_null());
			SFG_ASSERT(frame.gbuffer_normal.is_null());
			SFG_ASSERT(frame.gbuffer_orm.is_null());
			SFG_ASSERT(frame.gbuffer_emissive.is_null());

			frame.depth_texture	   = backend.create_texture(depth_desc);
			frame.gbuffer_albedo   = backend.create_texture(gbuffer_albedo_desc);
			frame.gbuffer_normal   = backend.create_texture(gbuffer_normal_desc);
			frame.gbuffer_orm	   = backend.create_texture(gbuffer_orm_desc);
			frame.gbuffer_emissive = backend.create_texture(gbuffer_emissive_desc);

			frame.depth_texture_index	 = backend.get_texture_gpu_index(frame.depth_texture, 2);
			frame.gbuffer_albedo_index	 = backend.get_texture_gpu_index(frame.gbuffer_albedo, 1);
			frame.gbuffer_normal_index	 = backend.get_texture_gpu_index(frame.gbuffer_normal, 1);
			frame.gbuffer_orm_index		 = backend.get_texture_gpu_index(frame.gbuffer_orm, 1);
			frame.gbuffer_emissive_index = backend.get_texture_gpu_index(frame.gbuffer_emissive, 1);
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
			SFG_ASSERT(!frame.gbuffer_albedo.is_null());
			SFG_ASSERT(!frame.gbuffer_normal.is_null());
			SFG_ASSERT(!frame.gbuffer_orm.is_null());
			SFG_ASSERT(!frame.gbuffer_emissive.is_null());

			backend.destroy_texture(frame.depth_texture);
			backend.destroy_texture(frame.gbuffer_albedo);
			backend.destroy_texture(frame.gbuffer_normal);
			backend.destroy_texture(frame.gbuffer_orm);
			backend.destroy_texture(frame.gbuffer_emissive);

			frame.depth_texture			 = {};
			frame.gbuffer_albedo		 = {};
			frame.gbuffer_normal		 = {};
			frame.gbuffer_orm			 = {};
			frame.gbuffer_emissive		 = {};
			frame.depth_texture_index	 = NULL_GPU_INDEX;
			frame.gbuffer_albedo_index	 = NULL_GPU_INDEX;
			frame.gbuffer_normal_index	 = NULL_GPU_INDEX;
			frame.gbuffer_orm_index		 = NULL_GPU_INDEX;
			frame.gbuffer_emissive_index = NULL_GPU_INDEX;
		}

		_config.size = vec2u16_t::zero;
	}
}
