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

#include "stock_world_renderer_v2_reflection_context.hpp"
#include "stock_world_renderer_v2_gpu_data.hpp"

#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/util/image_util.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/engine/engine_threads.hpp"

#include <algorithm>

namespace sfg
{
	void stock_world_renderer_v2_reflection_context_t::destroy_allocation(stock_world_renderer_v2_reflection_allocation_t& allocation)
	{
		SFG_ASSERT(!allocation.radiance_texture.is_null());
		SFG_ASSERT(!allocation.specular_texture.is_null());
		SFG_ASSERT(!allocation.depth_texture.is_null());

		gfx_backend& backend = gfx_backend::get();
		backend.destroy_texture(allocation.radiance_texture);
		backend.destroy_texture(allocation.specular_texture);
		backend.destroy_texture(allocation.depth_texture);

		allocation = {};
	}

	void stock_world_renderer_v2_reflection_context_t::init(const stock_world_renderer_v2_reflection_context_config_t& config)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());
		SFG_ASSERT(config.allocation_max <= STOCK_WORLD_RENDERER_V2_REFLECTION_ALLOCATION_CAPACITY);

		_config = config;

		const u32 allocation_count = std::max<u32>(config.allocation_max, 1u);
		const u32 probe_byte_size  = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_reflection_probe_t)) * allocation_count;

		resource_desc_t probe_staging_desc = {};
		probe_staging_desc.size			   = probe_byte_size;
		probe_staging_desc.flags		   = resource_flags::rf_cpu_visible;
		probe_staging_desc.set_name("world_v2_reflection_probes_staging");

		resource_desc_t probe_gpu_desc = {};
		probe_gpu_desc.size			   = probe_byte_size;
		probe_gpu_desc.structure_size  = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_reflection_probe_t));
		probe_gpu_desc.structure_count = allocation_count;
		probe_gpu_desc.flags		   = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only;
		probe_gpu_desc.set_name("world_v2_reflection_probes");

		const u32		sh_count = STOCK_WORLD_RENDERER_V2_REFLECTION_SH_COEFFICIENT_COUNT * allocation_count;
		resource_desc_t sh_desc	 = {};
		sh_desc.size			 = static_cast<u32>(sizeof(vec4f_t)) * sh_count;
		sh_desc.structure_size	 = static_cast<u32>(sizeof(vec4f_t));
		sh_desc.structure_count	 = sh_count;
		sh_desc.flags			 = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only | resource_flags::rf_gpu_write;
		sh_desc.set_name("world_v2_reflection_diffuse_sh");

		gfx_backend& backend = gfx_backend::get();

		_diffuse_sh_buffer			 = backend.create_resource(sh_desc);
		_diffuse_sh_buffer_index	 = backend.get_resource_gpu_index(_diffuse_sh_buffer);
		_diffuse_sh_buffer_uav_index = backend.get_resource_gpu_index(_diffuse_sh_buffer, true);

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];
			SFG_ASSERT(frame.cmd_graphics.is_null());
			SFG_ASSERT(frame.cmd_compute.is_null());
			SFG_ASSERT(frame.semaphore.is_null());

			frame.cmd_graphics = backend.create_command_buffer({
				.type			= command_type::graphics,
				.debug_name		= "world_v2_reflection_gfx",
				.record_timings = config.record_timings,
			});

			frame.cmd_compute = backend.create_command_buffer({
				.type			= command_type::compute,
				.debug_name		= "world_v2_reflection_cmp",
				.record_timings = config.record_timings,
			});

			frame.semaphore = backend.create_semaphore();
			frame.probes.create(probe_staging_desc, probe_gpu_desc);
		}
	}

	void stock_world_renderer_v2_reflection_context_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		gfx_backend& backend = gfx_backend::get();

		if (!_diffuse_sh_buffer.is_null())
			backend.destroy_resource(_diffuse_sh_buffer);

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			backend.destroy_command_buffer(frame.cmd_graphics);
			backend.destroy_command_buffer(frame.cmd_compute);
			backend.destroy_semaphore(frame.semaphore);
			frame.probes.destroy();

			frame = {};
		}

		for (stock_world_renderer_v2_reflection_allocation_t& allocation : _allocations)
		{
			if (!allocation.radiance_texture.is_null())
				destroy_allocation(allocation);
		}

		_diffuse_sh_buffer			 = {};
		_diffuse_sh_buffer_index	 = NULL_GPU_INDEX;
		_diffuse_sh_buffer_uav_index = NULL_GPU_INDEX;
		_id_counter					 = 0;
		_config						 = {};
		_next_capture_index			 = 0;
	}

	void stock_world_renderer_v2_reflection_context_t::begin_allocations()
	{
		++_id_counter;

		for (u16 i = 0; i < _config.allocation_max; ++i)
		{
			stock_world_renderer_v2_reflection_allocation_t& allocation = _allocations[i];

			if (!allocation.radiance_texture.is_null() && allocation.retire_id != 0 && _id_counter - allocation.retire_id >= BACK_BUFFER_COUNT)
				destroy_allocation(allocation);
		}
	}

	void stock_world_renderer_v2_reflection_context_t::end_allocations()
	{
		for (u16 i = 0; i < _config.allocation_max; ++i)
		{
			stock_world_renderer_v2_reflection_allocation_t& allocation = _allocations[i];

			if (!allocation.radiance_texture.is_null() && allocation.last_used_id != _id_counter && allocation.retire_id == 0)
				allocation.retire_id = _id_counter;
		}
	}

	stock_world_renderer_v2_reflection_allocation_t* stock_world_renderer_v2_reflection_context_t::get_or_create_allocation(u32 stable_id, u16 resolution, u32 generation)
	{
		for (u16 i = 0; i < _config.allocation_max; ++i)
		{
			stock_world_renderer_v2_reflection_allocation_t& allocation = _allocations[i];

			if (allocation.stable_id == stable_id && allocation.resolution == resolution)
			{
				if (allocation.generation != generation)
				{
					allocation.generation	  = generation;
					allocation.pending_render = 1;
				}

				allocation.last_used_id = _id_counter;
				allocation.retire_id	= 0;
				return &allocation;
			}
		}

		stock_world_renderer_v2_reflection_allocation_t* allocation		  = nullptr;
		u16												 allocation_index = 0;

		for (u16 i = 0; i < _config.allocation_max; ++i)
		{
			stock_world_renderer_v2_reflection_allocation_t& candidate = _allocations[i];

			if (candidate.radiance_texture.is_null())
			{
				allocation		 = &candidate;
				allocation_index = i;
				break;
			}
		}

		if (allocation == nullptr)
			return nullptr;

		const vec2u16_t texture_size	   = {resolution, resolution};
		const u8		specular_mip_count = image_util_t::calculate_mip_levels(resolution, resolution);
		SFG_ASSERT(specular_mip_count + 1 <= TEXTURE_MAX_VIEWS);

		texture_desc_t radiance_desc = {};
		radiance_desc.texture_format = format_e::r16g16b16a16_sfloat;
		radiance_desc.initial_states = resource_state_common;
		radiance_desc.size			 = texture_size;
		radiance_desc.flags			 = texture_flags::tf_render_target | texture_flags::tf_sampled | texture_flags::tf_is_2d | texture_flags::tf_cubemap;
		radiance_desc.view_count	 = static_cast<u8>(STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT + 1);
		radiance_desc.array_length	 = STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT;
		radiance_desc.mip_levels	 = specular_mip_count;

		for (u8 face = 0; face < STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT; ++face)
			radiance_desc.views[face] = {.type = view_type::render_target, .base_arr_level = face, .level_count = 1};

		radiance_desc.views[STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT] = {
			.type			= view_type::sampled,
			.base_arr_level = 0,
			.level_count	= STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT,
			.mip_count		= 0,
			.is_cubemap		= 1,
		};
		radiance_desc.set_name("world_v2_reflection_probe_radiance");

		texture_desc_t specular_desc = {};
		specular_desc.texture_format = format_e::r16g16b16a16_sfloat;
		specular_desc.initial_states = resource_state_common;
		specular_desc.size			 = texture_size;
		specular_desc.flags			 = texture_flags::tf_sampled | texture_flags::tf_gpu_write | texture_flags::tf_is_2d | texture_flags::tf_cubemap;
		specular_desc.view_count	 = static_cast<u8>(specular_mip_count + 1);
		specular_desc.mip_levels	 = specular_mip_count;
		specular_desc.array_length	 = STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT;
		specular_desc.views[0]		 = {
			.type			= view_type::sampled,
			.base_arr_level = 0,
			.level_count	= STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT,
			.mip_count		= 0,
			.is_cubemap		= 1,
		};

		for (u8 mip = 0; mip < specular_mip_count; ++mip)
		{
			specular_desc.views[mip + 1] = {
				.type			= view_type::gpu_write,
				.base_arr_level = 0,
				.level_count	= STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT,
				.base_mip_level = mip,
				.mip_count		= 1,
			};
		}

		specular_desc.set_name("world_v2_reflection_probe_specular");

		texture_desc_t depth_desc		= {};
		depth_desc.texture_format		= format_e::r32_sfloat;
		depth_desc.depth_stencil_format = format_e::d32_sfloat;
		depth_desc.initial_states		= resource_state_depth_read | resource_state_non_ps_resource | resource_state_ps_resource;
		depth_desc.size					= texture_size;
		depth_desc.flags				= texture_flags::tf_depth_texture | texture_flags::tf_typeless | texture_flags::tf_is_2d | texture_flags::tf_sampled;
		depth_desc.view_count			= 3;
		depth_desc.views[0]				= {.type = view_type::depth_stencil};
		depth_desc.views[1]				= {.type = view_type::depth_stencil, .read_only = 1};
		depth_desc.views[2]				= {.type = view_type::sampled};
		depth_desc.clear_values[0]		= 0.0f;
		depth_desc.set_name("world_v2_reflection_probe_depth");

		gfx_backend& backend = gfx_backend::get();

		allocation->radiance_texture = backend.create_texture(radiance_desc);

		if (allocation->radiance_texture.is_null())
		{
			SFG_ERR("failed to create world v2 reflection probe radiance texture");
			*allocation = {};
			return nullptr;
		}

		allocation->specular_texture = backend.create_texture(specular_desc);

		if (allocation->specular_texture.is_null())
		{
			SFG_ERR("failed to create world v2 reflection probe specular texture");
			backend.destroy_texture(allocation->radiance_texture);
			*allocation = {};
			return nullptr;
		}

		allocation->depth_texture = backend.create_texture(depth_desc);

		if (allocation->depth_texture.is_null())
		{
			SFG_ERR("failed to create world v2 reflection probe depth texture");
			backend.destroy_texture(allocation->radiance_texture);
			backend.destroy_texture(allocation->specular_texture);
			*allocation = {};
			return nullptr;
		}

		allocation->radiance_texture_index = backend.get_texture_gpu_index(allocation->radiance_texture, STOCK_WORLD_RENDERER_V2_REFLECTION_FACE_COUNT);
		allocation->specular_texture_index = backend.get_texture_gpu_index(allocation->specular_texture, 0);

		for (u8 mip = 0; mip < specular_mip_count; ++mip)
			allocation->specular_texture_uav_indices[mip] = backend.get_texture_gpu_index(allocation->specular_texture, mip + 1);

		allocation->depth_texture_index			  = backend.get_texture_gpu_index(allocation->depth_texture, 2);
		allocation->diffuse_sh_coefficient_offset = static_cast<u32>(allocation_index) * STOCK_WORLD_RENDERER_V2_REFLECTION_SH_COEFFICIENT_COUNT;
		allocation->last_used_id				  = _id_counter;
		allocation->stable_id					  = stable_id;
		allocation->generation					  = generation;
		allocation->resolution					  = resolution;
		allocation->specular_mip_count			  = specular_mip_count;
		allocation->pending_render				  = 1;

		return allocation;
	}

	const stock_world_renderer_v2_reflection_allocation_t* stock_world_renderer_v2_reflection_context_t::find_allocation(u32 stable_id) const
	{
		for (u16 i = 0; i < _config.allocation_max; ++i)
		{
			const stock_world_renderer_v2_reflection_allocation_t& allocation = _allocations[i];

			if (allocation.stable_id == stable_id && allocation.retire_id == 0)
				return &allocation;
		}

		return nullptr;
	}
}
